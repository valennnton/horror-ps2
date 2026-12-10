"""skelbake.py - Hornea matrices de piel por fotograma para personajes de Unity 3.5."""
import os, struct, collections
import numpy as np
from unity35 import SFile
from unity_mesh import parse_mesh, decimate_skinned
from unity_anim import parse_clip, sample, duration

FPS = 30.0

def _mat(p, q, s):
    x, y, z, w = q
    R = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                  [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                  [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
    M = np.eye(4); M[:3, :3] = R * np.array(s)[None, :]; M[:3, 3] = p
    return M

def write_skm(path, verts, subs, skin, mats, fps, dur, loop):
    flat = [i for sub in subs for i in sub]
    nf, nb = mats.shape[0], mats.shape[1]
    if not verts or not flat or len(flat) % 3 or nb > 255:
        raise ValueError("malla SKM vacía o cantidad de huesos inválida")
    with open(path, 'wb') as f:
        f.write(b'SKM1' + struct.pack('<5I', len(verts), len(subs), len(flat), nb, nf))
        f.write(struct.pack('<2fI', fps, dur, 1 if loop else 0))
        first = 0
        for sub in subs:
            f.write(struct.pack('<2I', first, len(sub))); first += len(sub)
        for v, sk in zip(verts, skin):
            weights = np.maximum(np.array(sk[:4], dtype=float), 0)
            weights /= max(float(weights.sum()), 1e-6)
            wq = np.round(weights * 255).astype(int)
            wq[np.argmax(wq)] += 255 - int(wq.sum())
            bones = [min(max(int(b), 0), 255) for b in sk[4:]]
            f.write(struct.pack('<5f4B4B', v[0], v[1], v[2], v[6], v[7],
                                *bones, *[max(0, int(x)) for x in wq]))
        f.write(struct.pack('<%dH' % len(flat), *flat))
        if len(flat) & 1: f.write(b'\0\0')
        f.write(mats.astype('<f4').tobytes())

def bake_characters(objs, ttree, tworld, data_dir, out_dir, budget=3500, exclude_roots=(), log=print):
    children = collections.defaultdict(list)
    for tid, tr in ttree.items(): children[tr['parent']].append(tid)
    def subtree(tid):
        yield tid
        for child in children.get(tid, []): yield from subtree(child)
    sfiles = {}
    def sf(src):
        if src not in sfiles: sfiles[src] = SFile(os.path.join(data_dir, src))
        return sfiles[src]
    skinned = [o for o in objs if o.get('skinned') and o.get('bones') and o.get('mesh_id')]
    chars, written = [], {}
    for animator in objs:
        anim = animator.get('anim')
        if not anim or not anim.get('default') or animator['root'] in exclude_roots: continue
        src, pid = anim['default']
        clip = parse_clip(sf(src).data(pid))
        if not clip['rot']: continue
        tids = set(subtree(animator['tid']))
        parts_obj = [o for o in skinned if o['tid'] in tids]
        if not parts_obj: continue
        def path_of(tid):
            names = []
            while tid != animator['tid']:
                names.append(ttree[tid]['name']); tid = ttree[tid]['parent']
            return '/'.join(reversed(names))
        dur = duration(clip); loop = dur >= 0.2
        nf = max(2, int(round(dur * FPS))) if loop else 1
        times = [k/FPS for k in range(nf)] if loop else [dur]
        memo = {}
        def A(tid, fi):
            if tid == animator['tid']: return np.eye(4)
            if (tid, fi) in memo: return memo[(tid, fi)]
            tr = ttree[tid]; pth = path_of(tid); tm = times[fi]
            q = sample(clip['rot'].get(pth, []), tm, 4, dur if loop else None, quat=True) if pth in clip['rot'] else tr['lq']
            scale = sample(clip['scale'].get(pth, []), tm, 3, dur if loop else None) if pth in clip['scale'] else tr['ls']
            pos = sample(clip['pos'].get(pth, []), tm, 3, dur if loop else None) if pth in clip['pos'] else tr['lp']
            M = A(tr['parent'], fi) @ _mat(pos, q, scale)
            memo[(tid, fi)] = M
            return M
        parsed = {}
        for o in parts_obj:
            mesh_src, mesh_pid = o['mesh_id'].rsplit(':', 1)
            parsed[o['id']] = parse_mesh(sf(mesh_src).data(int(mesh_pid)))
        total = sum(sum(len(sub) for sub in parsed[o['id']][2]) // 3 for o in parts_obj)
        ratio = min(1.0, budget / max(total, 1))
        parts, bmin, bmax = [], np.full(3, 1e9), np.full(3, -1e9)
        for o in parts_obj:
            name, verts, subs, ok, skin, bind = parsed[o['id']]
            if not skin or not bind or len(bind) != len(o['bones']): continue
            key = (src, pid, o['mesh_id'])
            cached = written.get(key)
            mats = np.stack([np.stack([(A(t, fi) @ np.array(b).reshape(4,4))[:3,:4]
                                       for t, b in zip(o['bones'], bind)]) for fi in range(nf)])
            if not cached:
                before = sum(len(sub) for sub in subs) // 3
                if ratio < 1.0:
                    verts, subs, skin = decimate_skinned(verts, subs, skin, max(150, int(before*ratio)))
                fname = f'char_{o["id"]}.skm'
                write_skm(os.path.join(out_dir, fname), verts, subs, skin, mats, FPS, dur, loop)
                log(f'{name}: {before} -> {sum(len(sub) for sub in subs)//3} tris, {nf} frames')
                vp = np.array([v[:3] for v in verts]); fb0 = np.full(3, 1e9); fb1 = np.full(3, -1e9)
                Vh = np.concatenate([vp, np.ones((len(vp),1))], 1)
                for fi in range(nf):
                    acc = np.zeros_like(vp)
                    for k in range(4):
                        w = np.array([x[k] for x in skin])[:,None]
                        bi = np.array([int(x[4+k]) for x in skin])
                        acc += w * np.einsum('nij,nj->ni', mats[fi][bi], Vh)
                    fb0 = np.minimum(fb0, acc.min(0)); fb1 = np.maximum(fb1, acc.max(0))
                cached = (fname, fb0, fb1); written[key] = cached
            bmin = np.minimum(bmin, cached[1]); bmax = np.maximum(bmax, cached[2])
            parts.append(dict(file=cached[0], tex_refs=o.get('tex_refs'), obj=o['id']))
            o['_charpart'] = True
        if not parts: continue
        center = (bmin+bmax)/2
        chars.append(dict(root_tid=animator['tid'], root_go=animator['id'], root_name=animator['name'],
                          root=_mat(*tworld[animator['tid']])[:3,:4].reshape(-1).tolist(),
                          center=center.tolist(), radius=float(np.linalg.norm(bmax-bmin)/2),
                          parts=parts, loop=loop, dur=dur, frames=nf, clip=clip['name']))
    return chars
