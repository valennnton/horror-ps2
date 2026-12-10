#!/usr/bin/env python3
"""
unity_to_ps2.py - Convierte una escena de Unity 3.5 (archivo 'levelN') a un header C para PS2:
posiciones/rotaciones/escalas en espacio mundo, mallas y texturas por objeto, colliders, y la configuración
de la lógica de juego (puertas, llaves, pilas, triggers, enemigos, objetivos, eventos) leída de los scripts.

Uso:  python3 unity_to_ps2.py --data RUTA/NombreJuego_Data --level level2 --out salida/
(antes: convert_textures.py, convert_meshes.py y convert_audio.py, con la misma carpeta --out)
Convención: sistema de Unity (Y arriba, mano izquierda, metros).
"""
import argparse, os, sys, json, math, collections

ap = argparse.ArgumentParser()
ap.add_argument('--data', default=os.environ.get('UNITY_DATA_DIR', '.'))
ap.add_argument('--level', default='level2')
ap.add_argument('--out', default='out')
ap.add_argument('--max-char-tris', type=int, default=3500, help='presupuesto de triángulos POR PERSONAJE (todas sus piezas; se reduce con clustering)')
ap.add_argument('--max-meshcol', type=float, default=6.0, help='los MeshCollider con caja mayor a esto (m) NO se aproximan (serían paredes huecas)')
a = ap.parse_args()
os.environ['UNITY_DATA_DIR'] = a.data
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import struct
from level_dump import qrot
from export_level import export

L = a.level.upper()
ENTITY_TYPES = [
    ('PlayerBehaviour', 'ENT_PLAYER_SPAWN'), ('EnemyBehaviour', 'ENT_ENEMY'), ('EnemyStaticBehaviour', 'ENT_ENEMY_STATIC'),
    ('BateryBehaviour', 'ENT_BATTERY'), ('KeyBehaviour', 'ENT_KEY'), ('DoorBehaviour', 'ENT_DOOR'),
    ('TriggerEventBehaviour', 'ENT_TRIGGER_EVENT'), ('InteractObjectBehaviour', 'ENT_INTERACT'),
    ('DragRigidbody', 'ENT_DRAGGABLE'), ('FlashLightBehaviour', 'ENT_FLASHLIGHT'), ('WaterBehaviour', 'ENT_WATER'),
    ('WinGameBehaviour', 'ENT_WIN_LIGHT'),
]
TYPE_ID = {c: i for i, (_, c) in enumerate(ENTITY_TYPES)}
SCRIPT2C = {s: c for s, c in ENTITY_TYPES}
REFS = ['monster1', 'monster2', 'madruga', 'kiko', 'chaves', 'skull1', 'skull2', 'triggerMadruga']
# roles de audio -> id de AudioClip de Unity (leídos de la escena: PlayerBehaviour / EventsBehaviour / EnemyBehaviour)
CLIP_ROLES = dict(CLIP_WALK=672, CLIP_RUN=660, CLIP_LASTWORDS=663, CLIP_FEAR=673, CLIP_SPEAK_OBJECTIVE=659, CLIP_SPEAK_GATE=668,
                  CLIP_SPEAK_NOKEY=667, CLIP_CLOTILDE=657, CLIP_LANTERNA=656, CLIP_SUSTO=669, CLIP_MONSTER_WALK=672,
                  CLIP_MONSTER_RUN=662, CLIP_HEART=666, CLIP_DOOR_SLAM=675, CLIP_DOOR_SLAM2=658)

objs, comp2go, tworld, ttree = export(a.level, include_tree=True)
byid = {o['id']: o for o in objs}
by_tid = {o['tid']: o for o in objs}
children = collections.defaultdict(list)
for o in objs: children[o['parent']].append(o)
def descendants(o):
    yield o
    for c in children.get(o['tid'], []): yield from descendants(c)
def active_in_hierarchy(o):
    while o:
        if not o['active']: return False
        o = by_tid.get(o['parent'])
    return True

meshes_dir = os.path.join(a.out, 'meshes')
mesh_idx = json.load(open(os.path.join(meshes_dir, 'meshes.json')))
tex_json = json.load(open(os.path.join(a.out, 'textures', 'textures.json')))
TEXFILE = {(t['source'], t['unity_id']): t['file'] for t in tex_json}
audio_path = os.path.join(a.out, 'audio', 'audio.json')
clips = json.load(open(audio_path))['clips'] if os.path.exists(audio_path) else []
clips = [c for c in clips if not c['name'].startswith('intro')]      # música de los menús: no se usa en el nivel (ahorra 2,3 MB de RAM)
clip_index = {c['id']: i for i, c in enumerate(clips)}
os.makedirs(a.out, exist_ok=True)
json.dump(objs, open(os.path.join(a.out, a.level + '.json'), 'w'), indent=1)

hud_roots = {o['root'] for o in objs if 'PlayerBehaviour' in o.get('scripts', []) or o.get('camera')}

# ---------------- personajes con huesos: se "hornea" la pose de la escena en los vértices ----------------
import numpy as np
from unity35 import SFile
from unity_mesh import parse_mesh, write_msh, decimate
def _mat(p, q, s):
    x, y, z, w = q
    R = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
    M = np.eye(4); M[:3, :3] = R * np.array(s)[None, :]; M[:3, 3] = p
    return M
_sf, baked, bake_fail, reduced, pending = {}, 0, [], [], []
for o in objs:
    if not (o.get('skinned') and o.get('bones') and o.get('mesh_id')) or o['root'] in hud_roots: continue
    src, pid = o['mesh_id'].rsplit(':', 1)
    if src not in _sf: _sf[src] = SFile(os.path.join(a.data, src))
    name, verts, subs, ok, skin, bind = parse_mesh(_sf[src].data(int(pid)))
    if not skin or not bind or len(bind) != len(o['bones']) or len(skin) != len(verts):
        bake_fail.append(o['name']); continue
    M = np.stack([_mat(*tworld[t]) @ np.array(b).reshape(4, 4) for t, b in zip(o['bones'], bind)])     # hueso_mundo * bindpose
    V = np.array([v[:3] for v in verts]); N = np.array([v[3:6] for v in verts]); UV = [v[6:8] for v in verts]
    W = np.array([s[:4] for s in skin]); I = np.array([s[4:] for s in skin], dtype=int)
    W = W / np.maximum(W.sum(1, keepdims=True), 1e-6)
    Vh = np.concatenate([V, np.ones((len(V), 1))], 1)
    P = np.zeros_like(V); Nn = np.zeros_like(N)
    for k in range(4):
        Mk = M[I[:, k]]
        P += W[:, k:k+1] * np.einsum('nij,nj->ni', Mk, Vh)[:, :3]
        Nn += W[:, k:k+1] * np.einsum('nij,nj->ni', Mk[:, :3, :3], N)
    Nn /= np.maximum(np.linalg.norm(Nn, axis=1, keepdims=True), 1e-6)
    P -= np.array(o['pos'])                                       # relativo al origen del objeto: el juego lo mueve/gira con el enemigo
    pending.append((o, name, [tuple(P[i]) + tuple(Nn[i]) + tuple(UV[i]) for i in range(len(P))], subs))
# presupuesto de triángulos POR PERSONAJE (todas sus piezas juntas), repartido en proporción
by_root = collections.defaultdict(list)
def _top(o):                                   # raíz ÚNICA de la jerarquía (hay dos objetos llamados 'Monster')
    while by_tid.get(o['parent']): o = by_tid[o['parent']]
    return o['tid']
for item in pending: by_root[_top(item[0])].append(item)
for root, items in by_root.items():
    total = sum(sum(len(x) for x in it[3]) // 3 for it in items)
    scale = min(1.0, a.max_char_tris / max(total, 1))
    for o, name, bverts, subs in items:
        before = sum(len(x) for x in subs) // 3
        if scale < 1.0: bverts, subs = decimate(bverts, subs, max(150, int(before * scale)))
        reduced.append((before, sum(len(x) for x in subs) // 3))
        key = f'baked:{o["id"]}'; fname = f'skin_{o["id"]}.msh'
        c, rad, ntri = write_msh(os.path.join(meshes_dir, fname), bverts, subs)
        mesh_idx[key] = dict(name=name, file=fname, verts=len(bverts), tris=ntri, submeshes=len(subs), center=[round(v, 4) for v in c], radius=round(rad, 4))
        o['mesh_id'] = key; o['rot'] = [0.0, 0.0, 0.0, 1.0]; o['scale'] = [1.0, 1.0, 1.0]; baked += 1
print(f'personajes con huesos horneados: {baked} | triángulos {sum(r[0] for r in reduced)} -> {sum(r[1] for r in reduced)}' + (f' | sin hornear: {bake_fail}' if bake_fail else ''))

tex_table, mesh_table = {}, {}
meshinst, colliders, entities = [], [], []
obj_inst, obj_coll = {}, {}
skipped_hud, big_meshcol = 0, []

# ---------------- pasada 1: instancias de malla y colliders ----------------
for o in objs:
    if o['root'] in hud_roots:
        skipped_hud += 'mesh' in o
        continue
    act = active_in_hierarchy(o)
    sx, sy, sz = (abs(v) for v in o['scale'])
    if 'mesh' in o and o['mesh_id'] in mesh_idx:
        mid = o['mesh_id']
        if mid not in mesh_table: mesh_table[mid] = (len(mesh_table), mesh_idx[mid]['file'])
        tex, uvst = [], []
        for ref in (o.get('tex_refs') or [])[:3]:
            uvst.append([ref[2], ref[3], ref[4], 1 - ref[3] - ref[5]] if ref else [1, 1, 0, 0])
            fn = TEXFILE.get((ref[0], ref[1])) if ref else None
            if fn and fn not in tex_table: tex_table[fn] = len(tex_table)
            tex.append(tex_table[fn] if fn else -1)
        tex += [-1] * (3 - len(tex)); uvst += [[1, 1, 0, 0]] * (3 - len(uvst))
        mc, mr = mesh_idx[mid]['center'], mesh_idx[mid]['radius']
        off = qrot(tuple(o['rot']), (mc[0]*o['scale'][0], mc[1]*o['scale'][1], mc[2]*o['scale'][2]))
        center = [o['pos'][i] + off[i] for i in range(3)]
        obj_inst[o['id']] = len(meshinst)
        meshinst.append(dict(mesh=mesh_table[mid][0], tex=tex, pos=o['pos'], rot=o['rot'], scale=o['scale'], center=center,
                             radius=mr * max(sx, sy, sz), tris=mesh_idx[mid]['tris'], flags=0 if act else 1, uv=uvst))
    if not act: continue
    if 'meshcollider' in o and o.get('mesh_id') in mesh_idx:
        mf = os.path.join(meshes_dir, mesh_idx[o['mesh_id']]['file'])
        bb = struct.unpack_from('<6f', open(mf, 'rb').read(56), 32)
        lc = [(bb[i] + bb[i+3]) / 2 for i in range(3)]; ls = [bb[i+3] - bb[i] for i in range(3)]
        if max(ls[0]*sx, ls[2]*sz) > a.max_meshcol:
            big_meshcol.append(o['name'])
        else:
            off = qrot(tuple(o['rot']), (lc[0]*o['scale'][0], lc[1]*o['scale'][1], lc[2]*o['scale'][2]))
            obj_coll.setdefault(o['id'], len(colliders))
            colliders.append((0, [o['pos'][i] + off[i] for i in range(3)], o['rot'], [ls[0]*sx/2, ls[1]*sy/2, ls[2]*sz/2]))
    if 'box' in o:
        c, sz3 = o['box']['center'], o['box']['size']
        off = qrot(tuple(o['rot']), (c[0]*o['scale'][0], c[1]*o['scale'][1], c[2]*o['scale'][2]))
        obj_coll.setdefault(o['id'], len(colliders))
        colliders.append((2 if o['box'].get('trigger') else 0, [o['pos'][i] + off[i] for i in range(3)], o['rot'],
                          [sz3[0]*sx/2, sz3[1]*sy/2, sz3[2]*sz/2]))
    if 'sphere' in o:
        c, r = o['sphere']['center'], o['sphere']['radius']
        off = qrot(tuple(o['rot']), (c[0]*o['scale'][0], c[1]*o['scale'][1], c[2]*o['scale'][2]))
        colliders.append((1, [o['pos'][i] + off[i] for i in range(3)], o['rot'], [r*max(sx, sy, sz), 0.0, 0.0]))

# ---------------- pasada 2: entidades de gameplay ----------------
group_idx = []
def group_of(o):
    idx = [obj_inst[d['id']] for d in descendants(o) if d['id'] in obj_inst]
    s = len(group_idx); group_idx.extend(idx); return s, len(idx)
ent_of_obj = {}
for o in objs:
    if o['root'] in hud_roots and 'PlayerBehaviour' not in o.get('scripts', []): continue
    for sc in o.get('scripts', []):
        if sc not in SCRIPT2C: continue
        pr = o.get('params', {}).get(sc, {})
        p = [0.0] * 8
        if sc == 'DoorBehaviour': p[0] = pr.get('needKey', 0)
        elif sc == 'TriggerEventBehaviour': p[0] = pr.get('eventToActive', 19)
        elif sc == 'BateryBehaviour': p[0] = pr.get('chargeToAdd', 0)
        elif sc == 'InteractObjectBehaviour': p[0] = pr.get('indiceObjective', 0)
        elif sc == 'WinGameBehaviour': p[0] = pr.get('distanceToWin', 0)
        elif sc == 'EnemyBehaviour':
            p = [pr['distanceToKill'], pr['distanceToAttack'], pr['distanceToDetectPlayer'], pr['speedAttackMultiplicator'],
                 pr['speed'], pr['gravity'], pr['timeToWaitAfterAttack'], pr['distanceLanternaOff']]
        gs, gc = group_of(o)
        ci = obj_coll.get(o['id'], -1)
        radius = meshinst[obj_inst[o['id']]]['radius'] if o['id'] in obj_inst else 0.5
        if ci >= 0 and colliders[ci][0] != 1: radius = max(colliders[ci][3])
        clip = clip_index.get(o.get('audio_clip'), -1)
        ent_of_obj[o['id']] = len(entities)
        entities.append(dict(type=TYPE_ID[SCRIPT2C[sc]], name=o['name'], pos=o['pos'], rot=o['rot'], scale=o['scale'], p=p,
                             collider=ci, radius=radius, gs=gs, gc=gc, clip=clip))

# referencias del gestor de eventos (EventsBehaviour) y parámetros globales
ev = next((o['params']['EventsBehaviour'] for o in objs if 'EventsBehaviour' in o.get('params', {})), {})
refs = []
for name in REFS:
    ptr = ev.get(name)
    if name == 'triggerMadruga' and ptr: gid = comp2go.get(ptr[1])
    else: gid = ptr[1] if ptr else None
    o = byid.get(gid)
    if not o: refs.append((-1, 0, 0)); continue
    gs, gc = group_of(o); refs.append((ent_of_obj.get(o['id'], -1), gs, gc))
n_obj = next((len(o['params']['ObjectivesBehaviour']['objectives']) for o in objs if 'ObjectivesBehaviour' in o.get('params', {})), 0)
heart = next((o['params']['HeartHudBehaviour']['timeToHit'] for o in objs if 'HeartHudBehaviour' in o.get('params', {})), 3.0)

names = [None] * len(mesh_table)
for mid, (i, fn) in mesh_table.items(): names[i] = fn
tex_names = sorted(tex_table, key=tex_table.get)

# ---------------- header C ----------------
def fl(v): return ', '.join(f'{x:.4f}f' for x in v)
def esc(s): return s.replace('\\', '\\\\').replace('"', '\\"')
with open(os.path.join(a.out, a.level + '_ps2.h'), 'w') as h:
    h.write(f'// GENERADO por unity_to_ps2.py desde {a.level} - no editar a mano\n')
    h.write('// Espacio Unity: Y arriba, mano izquierda, metros. Rotación = quaternion (x,y,z,w).\n')
    h.write(f'#ifndef {L}_PS2_H\n#define {L}_PS2_H\n\n')
    h.write('enum EntityType {\n' + ''.join(f'    {c} = {i},\n' for i, (_, c) in enumerate(ENTITY_TYPES)) + '};\n\n')
    h.write('''// p[]: DOOR p0=necesita llave | TRIGGER_EVENT p0=evento | BATTERY p0=carga | INTERACT p0=objetivo (1-based) | WIN_LIGHT p0=distancia
//      ENEMY p0..p7 = distanceToKill, distanceToAttack, distanceToDetect, speedAttackMult, speed, gravity, waitAfterAttack, lanternaOffDist
typedef struct { int type; const char* name; float pos[3]; float rot[4]; float scale[3]; float p[8];
                 int collider; float radius; int groupStart, groupCount; int clip; } LevelEntity;
// flags: bit0 = oculta al empezar. tex = indice en _texture_files (-1 ninguna). center/radius = esfera de culling.
typedef struct { int mesh; short tex[3]; float pos[3]; float rot[4]; float scale[3]; float center[3]; float radius;
                 unsigned short tris; unsigned short flags; float uv[3][4]; } LevelMeshInst;
// kind 0 = caja sólida, 1 = esfera (half[0] = radio), 2 = caja trigger (no bloquea)
typedef struct { int kind; float pos[3]; float rot[4]; float half[3]; } LevelCollider;
typedef struct { int entity; int groupStart, groupCount; } LevelRef;   // referencia del gestor de eventos
\n''')
    h.write('enum EventRef { ' + ', '.join('REF_' + ('TRIGGER_MADRUGA' if r == 'triggerMadruga' else r.upper()) for r in REFS) + ', REF_COUNT };\n\n')
    for k, v in (('ENTITY_COUNT', len(entities)), ('MESHINST_COUNT', len(meshinst)), ('COLLIDER_COUNT', len(colliders)),
                 ('MESH_COUNT', len(names)), ('TEXTURE_COUNT', len(tex_names)), ('CLIP_COUNT', len(clips)),
                 ('GROUP_COUNT', len(group_idx)), ('OBJECTIVE_COUNT', n_obj)):
        h.write(f'#define {L}_{k} {v}\n')
    h.write(f'#define {L}_TIME_TO_START {ev.get("TimeToStart", 0):.3f}f\n#define {L}_TIME_TO_BACK {ev.get("timeToback", 2):.3f}f\n')
    h.write(f'#define {L}_HEART_TIME_TO_HIT {heart:.3f}f\n\n')
    for role, uid in CLIP_ROLES.items():
        h.write(f'#define {L}_{role} {clip_index.get(f"sharedassets3.assets:{uid}", -1)}   /* {"OK" if f"sharedassets3.assets:{uid}" in clip_index else "FALTA (esta en un .resS que no se subio)"} */\n')
    h.write(f'\nstatic const char* const {a.level}_clip_files[] = {{\n' + ''.join(f'    "audio/{c["file"]}", /* {c["name"]} */\n' for c in clips) + '};\n\n')
    h.write(f'static const LevelEntity {a.level}_entities[] = {{\n')
    for e in entities:
        h.write(f'    {{ {ENTITY_TYPES[e["type"]][1]}, "{esc(e["name"])}", {{{fl(e["pos"])}}}, {{{fl(e["rot"])}}}, {{{fl(e["scale"])}}}, {{{fl(e["p"])}}}, {e["collider"]}, {e["radius"]:.4f}f, {e["gs"]}, {e["gc"]}, {e["clip"]} }},\n')
    h.write('};\n\n')
    h.write(f'static const short {a.level}_group_idx[] = {{ ' + ', '.join(map(str, group_idx)) + ' };\n\n')
    h.write(f'static const LevelRef {a.level}_refs[REF_COUNT] = {{\n' + ''.join(f'    {{ {e}, {s}, {c} }}, /* {n} */\n' for (e, s, c), n in zip(refs, REFS)) + '};\n\n')
    h.write(f'static const LevelCollider {a.level}_colliders[] = {{\n')
    for k, p, q, hh in colliders: h.write(f'    {{ {k}, {{{fl(p)}}}, {{{fl(q)}}}, {{{fl(hh)}}} }},\n')
    h.write('};\n\n')
    h.write(f'#define {L}_TEXTURE_FILES_PREFIX "textures/"\nstatic const char* const {a.level}_texture_files[] = {{\n' + ''.join(f'    "textures/{t}",\n' for t in tex_names) + '};\n\n')
    h.write(f'static const char* const {a.level}_mesh_files[] = {{\n' + ''.join(f'    "meshes/{n}",\n' for n in names) + '};\n\n')
    h.write(f'static const LevelMeshInst {a.level}_meshinst[] = {{\n')
    for m in meshinst:
        h.write(f'    {{ {m["mesh"]}, {{{m["tex"][0]}, {m["tex"][1]}, {m["tex"][2]}}}, {{{fl(m["pos"])}}}, {{{fl(m["rot"])}}}, {{{fl(m["scale"])}}}, {{{fl(m["center"])}}}, {m["radius"]:.4f}f, {m["tris"]}, {m["flags"]}, {{{{{fl(m["uv"][0])}}}, {{{fl(m["uv"][1])}}}, {{{fl(m["uv"][2])}}}}} }},\n')
    h.write('};\n\n#endif\n')

cnt = collections.Counter(ENTITY_TYPES[e['type']][1] for e in entities)
print(f'excluidos por ser del HUD/jugador: {skipped_hud} | MeshCollider grandes sin aproximar: {len(big_meshcol)}')
print(f'{a.level}: {len(entities)} entidades, {len(meshinst)} instancias de malla ({len(names)} mallas, {len(tex_names)} texturas), {len(colliders)} colliders, {len(clips)} sonidos, {n_obj} objetivos')
print(dict(cnt)); print('refs de eventos:', dict(zip(REFS, refs)))
