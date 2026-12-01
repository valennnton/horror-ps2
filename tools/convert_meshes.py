#!/usr/bin/env python3
"""
convert_meshes.py - Convierte las Mesh de Unity 3.5 (no skinned) a un binario simple para PS2 (.msh).

Formato .msh (little-endian, todo alineado a 4 bytes):
  char  magic[4] = "MSH1"
  u32   nverts, nsub, nindices
  f32   bsphere[4]      // centro xyz + radio (para culling por distancia)
  f32   bmin[3], bmax[3]
  nsub  * { u32 firstIndex, u32 indexCount }          // triangle LIST, cada submalla = un material
  nverts* { f32 x,y,z;  s8 nx,ny,nz,pad;  f32 u,v }  // 24 bytes. UV ya con v invertida (coincide con los PNG)
  nindices * u16  (se rellena a múltiplo de 4 bytes)
Las tiras de triángulos de Unity se convierten a lista de triángulos (sin degenerados).
Uso: python3 convert_meshes.py --data RUTA/NombreJuego_Data --out salida/meshes
"""
import argparse, os, sys, json, struct, math
ap = argparse.ArgumentParser()
ap.add_argument('--data', default=os.environ.get('UNITY_DATA_DIR', '.'))
ap.add_argument('--out', default='meshes')
a = ap.parse_args()
os.environ['UNITY_DATA_DIR'] = a.data
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from unity35 import SFile
from level_dump import R

from unity_mesh import CH_SIZE, strip_to_list, parse_mesh, write_msh

os.makedirs(a.out, exist_ok=True)
index, fails, bad_tri, total_v, total_t = {}, [], 0, 0, 0
for fn in sorted(os.listdir(a.data)):
    if not (fn.startswith('sharedassets') and fn.endswith('.assets')): continue
    f = SFile(os.path.join(a.data, fn))
    for pid, o in sorted(f.objs.items()):
        if o['cid'] != 43: continue
        try:
            name, verts, subs, ok, _sk, _bp = parse_mesh(f.data(pid))
        except Exception as e:
            fails.append((fn, pid, str(e))); continue
        if not verts or any(max(s, default=0) >= len(verts) for s in subs):
            fails.append((fn, pid, 'índices fuera de rango')); continue
        bad_tri += (not ok)
        fname = f"{fn.replace('sharedassets','sa').replace('.assets','')}_{pid}.msh"
        c, rad, ntri = write_msh(os.path.join(a.out, fname), verts, subs)
        flat = [i for s in subs for i in s]
        index[f'{fn}:{pid}'] = dict(name=name, file=fname, verts=len(verts), tris=len(flat)//3, submeshes=len(subs),
                                    center=[round(v, 4) for v in c], radius=round(rad, 4))
        total_v += len(verts); total_t += len(flat) // 3
# ---- primitivas integradas de Unity (no están en los archivos del juego) ----
def cube():
    V, T = [], []
    faces = [((0,0,-1),(-1,-1,-1),(-1,1,-1),(1,1,-1),(1,-1,-1)), ((0,0,1),(1,-1,1),(1,1,1),(-1,1,1),(-1,-1,1)),
             ((-1,0,0),(-1,-1,1),(-1,1,1),(-1,1,-1),(-1,-1,-1)), ((1,0,0),(1,-1,-1),(1,1,-1),(1,1,1),(1,-1,1)),
             ((0,1,0),(-1,1,-1),(-1,1,1),(1,1,1),(1,1,-1)), ((0,-1,0),(-1,-1,1),(-1,-1,-1),(1,-1,-1),(1,-1,1))]
    for n, *q in faces:
        b = len(V)
        for (x, y, z), (u, v) in zip(q, ((0,0),(0,1),(1,1),(1,0))): V.append((x/2, y/2, z/2, *n, u, 1-v))
        T += [b, b+1, b+2, b, b+2, b+3]
    return V, [T]
def plane():
    V = [(-5,0,-5,0,1,0,1,0),(-5,0,5,0,1,0,0,0),(5,0,5,0,1,0,0,1),(5,0,-5,0,1,0,1,1)]
    return V, [[0,1,2,0,2,3]]
def sphere(nl=10, nm=16):
    V, T = [], []
    for i in range(nl+1):
        th = math.pi*i/nl
        for j in range(nm+1):
            ph = 2*math.pi*j/nm
            x, y, z = math.sin(th)*math.cos(ph), math.cos(th), math.sin(th)*math.sin(ph)
            V.append((x/2, y/2, z/2, x, y, z, j/nm, i/nl))
    for i in range(nl):
        for j in range(nm):
            p = i*(nm+1)+j; T += [p, p+nm+1, p+1, p+1, p+nm+1, p+nm+2]
    return V, [T]
for bid, gen in ((10202, cube), (10207, sphere), (10209, plane)):
    V, S = gen(); fname = f'builtin_{bid}.msh'
    c, rad, ntri = write_msh(os.path.join(a.out, fname), V, S)
    index[f'library/unity default resources:{bid}'] = dict(name=gen.__name__, file=fname, verts=len(V), tris=ntri, submeshes=1,
                                                         center=[round(v, 4) for v in c], radius=round(rad, 4))
json.dump(index, open(os.path.join(a.out, 'meshes.json'), 'w'), indent=1)
print(f'{len(index)} mallas convertidas ({total_v} vértices, {total_t} triángulos); {len(fails)} omitidas; {bad_tri} con conteo de triángulos distinto')
from collections import Counter
print('motivos de omisión:', dict(Counter(x[2] for x in fails)))
