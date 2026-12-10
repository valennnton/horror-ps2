"""unity_mesh.py - Lectura de Mesh de Unity 3.5 (con o sin huesos) y escritura del formato .msh de PS2."""
import struct, math
from level_dump import R

CH_SIZE = {0: 12, 1: 12, 2: 4, 3: 8, 4: 8, 5: 16}

def strip_to_list(idx, tri_count):
    out = []
    for i in range(len(idx) - 2):
        p, q, r = idx[i], idx[i+1], idx[i+2]
        if p == q or q == r or p == r: continue
        out += [q, p, r] if i & 1 else [p, q, r]
    return out

def parse_mesh(d):
    r = R(d); name = r.str()
    ns = r.i32(); subs = []
    for _ in range(ns):
        fb, ic, topo, tc, fv, vc = struct.unpack_from('<IIiIII', d, r.p); r.p += 24; r.fl(6)
        subs.append((fb, ic, tc, fv, vc))
    r.p += 4
    isz = r.i32(); ib = d[r.p:r.p+isz]; r.p += isz; r.align()
    nskin = r.i32(); skin = [struct.unpack_from('<4f4i', d, r.p + 32 * i) for i in range(nskin)]; r.p += nskin * 32   # BoneInfluence: 4 pesos + 4 índices
    nbind = r.i32(); bind = [struct.unpack_from('<16f', d, r.p + 64 * i) for i in range(nbind)]; r.p += nbind * 64   # bind poses (fila por fila, traslación en la 4ª columna)
    cc = r.u32(); nv = r.u32()
    streams = [(r.u32(), r.u32(), r.u32(), r.u32()) for _ in range(4)]
    r.i32()                                           # tamaño de datos
    mask, off, stride, _ = streams[0]
    if cc & ~mask: raise ValueError('canales en varios streams')
    if sum(CH_SIZE[b] for b in range(6) if mask >> b & 1) != stride: raise ValueError('stride raro')
    pos_o = 0; nrm_o = 12 if mask & 2 else None
    o = 12 + (12 if mask & 2 else 0) + (4 if mask & 4 else 0)
    uv_o = o if mask & 8 else None
    verts = []
    for i in range(nv):
        b = r.p + off + i * stride
        x, y, z = struct.unpack_from('<3f', d, b)
        nx, ny, nz = struct.unpack_from('<3f', d, b + nrm_o) if nrm_o is not None else (0, 1, 0)
        u, v = struct.unpack_from('<2f', d, b + uv_o) if uv_o is not None else (0, 0)
        verts.append((x, y, z, nx, ny, nz, u, 1.0 - v))
    idx_all = struct.unpack('<%dH' % (len(ib) // 2), ib)
    sub_out, tris_ok = [], True
    for fb, ic, tc, fv, vc in subs:
        ids = idx_all[fb // 2: fb // 2 + ic]
        lst = list(ids) if ic == tc * 3 else strip_to_list(ids, tc)
        if len(lst) // 3 != tc: tris_ok = False
        sub_out.append(lst)
    return name, verts, sub_out, tris_ok, (skin or None), (bind or None)

def write_msh(path, verts, subs):
    xs, ys, zs = ([v[i] for v in verts] for i in range(3))
    bmin = [min(xs), min(ys), min(zs)]; bmax = [max(xs), max(ys), max(zs)]
    c = [(bmin[i] + bmax[i]) / 2 for i in range(3)]
    rad = max(math.dist(c, v[:3]) for v in verts)
    flat = [i for s in subs for i in s]
    with open(path, 'wb') as m:
        m.write(b'MSH1' + struct.pack('<3I', len(verts), len(subs), len(flat)))
        m.write(struct.pack('<4f3f3f', *c, rad, *bmin, *bmax))
        first = 0
        for s in subs: m.write(struct.pack('<2I', first, len(s))); first += len(s)
        for x, y, z, nx, ny, nz, u, v in verts:
            m.write(struct.pack('<3f3bx2f', x, y, z, *(max(-127, min(127, round(k * 127))) for k in (nx, ny, nz)), u, v))
        m.write(struct.pack('<%dH' % len(flat), *flat))
        if len(flat) & 1: m.write(b'\0\0')
    return c, rad, len(flat) // 3



def decimate(verts, subs, target_tris):
    """Reduce triángulos por agrupación de vértices (clustering en rejilla). Los vértices solo se fusionan si están cerca en el
    espacio Y en el UV, así las costuras de la textura no se estiran. Devuelve (verts, subs) con ~target_tris triángulos."""
    import numpy as np
    P = np.array([v[:3] for v in verts]); N = np.array([v[3:6] for v in verts]); UV = np.array([v[6:8] for v in verts])
    T = [np.array(s, dtype=int).reshape(-1, 3) for s in subs]
    total = sum(len(t) for t in T)
    if total <= target_tris: return verts, subs
    ext = (P.max(0) - P.min(0)).max()

    def cluster(h):
        key = np.concatenate([np.floor((P - P.min(0)) / h), np.floor(UV * 6)], 1).astype(np.int64)
        _, inv = np.unique(key, axis=0, return_inverse=True)
        inv = inv.reshape(-1)
        out_t = []
        for t in T:
            m = inv[t]; ok = (m[:, 0] != m[:, 1]) & (m[:, 1] != m[:, 2]) & (m[:, 0] != m[:, 2]); out_t.append(m[ok])
        return inv, out_t
    lo, hi = ext / 400.0, ext / 2.0
    best = None
    for _ in range(18):                                   # búsqueda binaria del tamaño de celda
        mid = (lo + hi) / 2; inv, tt = cluster(mid); n = sum(len(t) for t in tt)
        best = (inv, tt) if best is None or abs(n - target_tris) < abs(sum(len(t) for t in best[1]) - target_tris) else best
        if n > target_tris: lo = mid
        else: hi = mid
    inv, tt = best
    used = np.unique(np.concatenate([t.reshape(-1) for t in tt]))
    remap = -np.ones(inv.max() + 1, dtype=int); remap[used] = np.arange(len(used))
    cnt = np.bincount(inv, minlength=inv.max() + 1).astype(float)
    def avg(A): return np.stack([np.bincount(inv, weights=A[:, k], minlength=len(cnt)) / np.maximum(cnt, 1) for k in range(A.shape[1])], 1)
    Pa, Na, Ua = avg(P)[used], avg(N)[used], avg(UV)[used]
    Na /= np.maximum(np.linalg.norm(Na, axis=1, keepdims=True), 1e-6)
    nv = [tuple(Pa[i]) + tuple(Na[i]) + tuple(Ua[i]) for i in range(len(used))]
    ns = [list(remap[t].reshape(-1)) for t in tt]
    return nv, ns



def decimate_skinned(verts, subs, skin, target_tris):
    """Reduce malla conservando las influencias de huesos de cada vértice resultante."""
    import numpy as np
    nv0 = len(verts)
    if sum(len(s) for s in subs) // 3 <= target_tris:
        return verts, subs, skin
    nv, ns = decimate(verts, subs, target_tris)
    if nv is verts:
        return verts, subs, skin

    # decimate() no expone el mapa de vértices fusionados; asociamos cada salida
    # con la influencia original más cercana en posición y UV.
    P = np.array([v[:3] for v in verts])
    UV = np.array([v[6:8] for v in verts])
    cells = {}
    for i in range(nv0):
        key = tuple(int(round(float(x) * 40.0)) for x in P[i])
        cells.setdefault(key, []).append(i)

    newskin = []
    for v in nv:
        px, py, pz = v[0], v[1], v[2]
        key = (int(round(px * 40.0)), int(round(py * 40.0)), int(round(pz * 40.0)))
        candidates = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    candidates.extend(cells.get((key[0]+dx, key[1]+dy, key[2]+dz), []))
        if not candidates:
            candidates = range(nv0)
        best, best_d = 0, float("inf")
        for i in candidates:
            d = ((P[i, 0]-px)**2 + (P[i, 1]-py)**2 + (P[i, 2]-pz)**2 +
                 0.05*((UV[i, 0]-v[6])**2 + (UV[i, 1]-v[7])**2))
            if d < best_d:
                best, best_d = i, d
        newskin.append(skin[best])
    return nv, ns, newskin
