import os, sys, json, struct, math
from unity35 import SFile
from level_dump import R, BASE, load_level, world
from unity_fields import parse as parse_fields

def ext_file(f, fileid):
    return None if fileid == 0 else f.externals[fileid-1]

def load_names(fname, cid):
    f = SFile(os.path.join(BASE, fname)); out = {}
    for pid, o in f.objs.items():
        if o['cid'] == cid:
            out[pid] = R(f.data(pid)).str()
    return out

_matcache = {}
def material_textures(srcfile):
    """pid de material -> (archivo, id) de su textura principal (_MainTex), si la tiene"""
    if srcfile in _matcache: return _matcache[srcfile]
    out = {}
    p = os.path.join(BASE, srcfile)
    if os.path.exists(p):
        sf = SFile(p)
        for pid, o in sf.objs.items():
            if o['cid'] != 21: continue
            try:
                r = R(sf.data(pid)); r.str(); r.pptr(); n = r.i32(); main = None
                for _ in range(n):
                    k = r.str(); fid, tid = r.pptr(); sc_off = r.fl(4)
                    if k == '_MainTex' and tid: main = (ext_file(sf, fid) or srcfile, tid, *sc_off)
                out[pid] = main
            except Exception:
                out[pid] = None
    _matcache[srcfile] = out
    return out

def export(lv, include_tree=False):
    f, gos, trs = load_level(lv)
    scripts = load_names('sharedassets0.assets', 115)      # MonoScript -> nombre de clase
    meshes = {}
    for n in sorted(os.listdir(BASE)):
        if n.startswith('sharedassets') and n.endswith('.assets'):
            meshes[n] = load_names(n, 43)
    go2tr = {t['go']: tid for tid, t in trs.items()}
    comp2go = {cp[1]: gid for gid, g in gos.items() for _, cp in g['comps']}
    comp = {}   # go pathID -> dict de componentes
    for pid, o in f.objs.items():
        c = o['cid']; r = R(f.data(pid))
        if c in (33, 65, 64, 135, 143, 108, 114, 82, 54, 20, 23, 137, 111):
            go = r.pptr()[1]
            d = comp.setdefault(go, {})
            if c == 111:                                   # Animation: clip por defecto + lista de clips
                r.u8(); r.align(); dfid, dpid = r.pptr(); cn = r.i32()
                if cn < 0 or cn > 4096:
                    raise ValueError(f"Animation: cantidad de clips inválida {cn}")
                lst = [r.pptr() for _ in range(cn)]
                d['anim'] = dict(default=(ext_file(f, dfid) or lv, dpid) if dpid else None,
                                 clips=[((ext_file(f, fid) or lv), cid) for fid, cid in lst if cid])
            elif c == 33:
                fid, mid = r.pptr()
                src = ext_file(f, fid) or lv
                d['mesh'] = meshes.get(src, {}).get(mid, f'?{src}:{mid}'); d['mesh_id'] = f'{src}:{mid}'
            elif c == 23:
                fl = d_fl = r.b[r.p:r.p+4]; r.p += 4; st = r.fl(4); n = r.i32()
                refs = []
                for _ in range(n):
                    fid, mid = r.pptr(); src = ext_file(f, fid) or lv
                    refs.append(material_textures(src).get(mid) if mid else None)
                d['tex_refs'] = [list(x) if x else None for x in refs]
                d['lightmap'] = dict(index=fl[3], st=[round(v, 4) for v in st])
            elif c == 137:                                   # SkinnedMeshRenderer: se dibuja en pose de bind (sin animación)
                fl = r.b[r.p:r.p+4]; r.p += 4; st = r.fl(4); n = r.i32()
                refs = []
                for _ in range(n):
                    fid, mid = r.pptr(); src = ext_file(f, fid) or lv
                    refs.append(material_textures(src).get(mid) if mid else None)
                d['tex_refs'] = [list(x) if x else None for x in refs]
                d['lightmap'] = dict(index=fl[3], st=[round(v, 4) for v in st])
                d['skinned'] = True
                for off in range(r.p, len(r.b) - 8, 4):      # busca el PPtr<Mesh> entre los campos que siguen
                    fid, mid = struct.unpack_from('<ii', r.b, off)
                    if fid < 0 or fid > len(f.externals): continue
                    src = ext_file(f, fid) or lv
                    if mid in meshes.get(src, {}):
                        d['mesh'] = meshes[src][mid]; d['mesh_id'] = f'{src}:{mid}'
                        cnt = struct.unpack_from('<i', r.b, off + 8)[0]               # m_Bones: lista de PPtr<Transform>
                        if 0 < cnt < 512: d['bones'] = [struct.unpack_from('<ii', r.b, off + 12 + 8 * i)[1] for i in range(cnt)]
                        break
            elif c == 65:
                r.pptr(); trig = r.u8(); r.p += 3            # material, isTrigger(+enabled+pad)
                size = r.fl(3); center = r.fl(3)               # en Unity 3.5 m_Size va ANTES que m_Center
                d['box'] = dict(center=center, size=size, trigger=bool(trig))
            elif c == 135:
                r.p += 4; r.pptr()
                d['sphere'] = dict(radius=r.f(), center=r.fl(3))
            elif c == 64:
                d['meshcollider'] = True
            elif c == 114:
                r.u8(); r.align(); fid, sid = r.pptr()
                cls = scripts.get(sid, f'?{sid}')
                d.setdefault('scripts', []).append(cls)
                if cls in ('DoorBehaviour', 'TriggerEventBehaviour', 'BateryBehaviour', 'InteractObjectBehaviour', 'EnemyBehaviour',
                           'EventsBehaviour', 'ObjectivesBehaviour', 'PlayerBehaviour', 'HeartHudBehaviour', 'WinGameBehaviour'):
                    try: d.setdefault('params', {})[cls] = parse_fields(cls, f.data(pid))
                    except Exception as ex: d.setdefault('params', {})[cls] = {'_error': str(ex)}
            elif c == 108:
                d['light'] = True
            elif c == 82:
                r.u8(); r.align(); cfid, cid = r.pptr()
                d['audio'] = True
                if cid: d['audio_clip'] = f'{(ext_file(f, cfid) or lv)}:{cid}'
            elif c == 54:
                d['rigidbody'] = True
            elif c == 20:
                d['camera'] = True
            elif c == 143:
                d['charctrl'] = True
    cache = {}; out = []
    for gid, g in gos.items():
        tid = go2tr.get(gid)
        if tid is None: continue
        p, q, s = world(trs, tid, cache)
        d = comp.get(gid, {})
        t2 = tid
        while trs[t2]['father'] in trs: t2 = trs[t2]['father']
        root = gos.get(trs[t2]['go'], {}).get('name', '?')
        out.append(dict(id=gid, tid=tid, name=g['name'], root=root, active=g['active'], layer=g['layer'],
                        parent=trs[tid]['father'], pos=[round(v,4) for v in p],
                        rot=[round(v,5) for v in q], scale=[round(v,4) for v in s], **d))
    tworld = {tid: world(trs, tid, cache) for tid in trs}
    if include_tree:
        ttree = {tid: dict(name=gos.get(t['go'], {}).get('name', '?'), parent=t['father'],
                           lp=t['p'], lq=t['q'], ls=t['s'], go=t['go']) for tid, t in trs.items()}
        return out, comp2go, tworld, ttree
    return out, comp2go, tworld

if __name__ == '__main__':
    lv = sys.argv[1]
    data, _c2g, _tw = export(lv)
    os.makedirs('/mnt/user-data/outputs', exist_ok=True)
    json.dump(data, open(f'/mnt/user-data/outputs/{lv}.json', 'w'), indent=1)
    from collections import Counter
    sc = Counter(s for o in data for s in o.get('scripts', []))
    print(lv, len(data), 'objetos')
    print('scripts:', dict(sc))
    print('con mesh:', sum('mesh' in o for o in data), '| box:', sum('box' in o for o in data),
          '| sphere:', sum('sphere' in o for o in data), '| meshcollider:', sum('meshcollider' in o for o in data),
          '| luces:', sum('light' in o for o in data), '| camaras:', sum('camera' in o for o in data))
    print('--- objetos de gameplay ---')
    for o in data:
        if o.get('scripts') and o['name'] not in ('Door',):
            print(f"{o['name']!r:28} {o['scripts']} pos={o['pos']}")
