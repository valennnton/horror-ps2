import struct, os, math, json, sys
from unity35 import SFile, CLASS_NAMES
BASE = os.environ.get('UNITY_DATA_DIR', '/mnt/user-data/uploads')

class R:
    def __init__(s, b): s.b=b; s.p=0
    def i32(s): v=struct.unpack_from('<i',s.b,s.p)[0]; s.p+=4; return v
    def u32(s): v=struct.unpack_from('<I',s.b,s.p)[0]; s.p+=4; return v
    def u16(s): v=struct.unpack_from('<H',s.b,s.p)[0]; s.p+=2; return v
    def u8(s): v=s.b[s.p]; s.p+=1; return v
    def f(s): v=struct.unpack_from('<f',s.b,s.p)[0]; s.p+=4; return v
    def fl(s,n): return [s.f() for _ in range(n)]
    def align(s): s.p=(s.p+3)&~3
    def str(s):
        n=s.i32(); v=s.b[s.p:s.p+n].decode('utf-8','replace'); s.p+=n; s.align(); return v
    def pptr(s): return (s.i32(), s.i32())

def qmul(a,b):
    ax,ay,az,aw=a; bx,by,bz,bw=b
    return (aw*bx+ax*bw+ay*bz-az*by, aw*by-ax*bz+ay*bw+az*bx, aw*bz+ax*by-ay*bx+az*bw, aw*bw-ax*bx-ay*by-az*bz)
def qrot(q,v):
    x,y,z,w=q; vx,vy,vz=v
    # v' = v + 2w(q x v) + 2 q x (q x v)
    tx=2*(y*vz-z*vy); ty=2*(z*vx-x*vz); tz=2*(x*vy-y*vx)
    return (vx+w*tx+(y*tz-z*ty), vy+w*ty+(z*tx-x*tz), vz+w*tz+(x*ty-y*tx))

def load_level(name):
    f = SFile(os.path.join(BASE, name))
    gos, trs = {}, {}
    for pid,o in f.objs.items():
        c=o['cid']; r=R(f.data(pid))
        if c==1:
            n=r.i32(); comps=[(r.i32(), r.pptr()) for _ in range(n)]
            layer=r.u32(); nm=r.str(); tag=r.u16(); act=r.u8()
            gos[pid]=dict(name=nm, comps=comps, layer=layer, tag=tag, active=bool(act))
        elif c==4:
            go=r.pptr(); q=tuple(r.fl(4)); p=tuple(r.fl(3)); s=tuple(r.fl(3))
            n=r.i32(); ch=[r.pptr()[1] for _ in range(n)]; fa=r.pptr()[1]
            trs[pid]=dict(go=go[1], q=q, p=p, s=s, children=ch, father=fa)
    return f, gos, trs

def world(trs, tid, cache):
    if tid in cache: return cache[tid]
    t=trs[tid]
    if t['father']==0 or t['father'] not in trs:
        res=(t['p'], t['q'], t['s'])
    else:
        pp,pq,ps=world(trs, t['father'], cache)
        sp=(t['p'][0]*ps[0], t['p'][1]*ps[1], t['p'][2]*ps[2])
        rp=qrot(pq, sp)
        res=((pp[0]+rp[0], pp[1]+rp[1], pp[2]+rp[2]), qmul(pq,t['q']), (ps[0]*t['s'][0], ps[1]*t['s'][1], ps[2]*t['s'][2]))
    cache[tid]=res; return res

if __name__=='__main__':
    lv = sys.argv[1] if len(sys.argv)>1 else 'level2'
    f,gos,trs = load_level(lv)
    print(lv, len(gos), 'GameObjects', len(trs), 'Transforms')
    go2tr = {t['go']:tid for tid,t in trs.items()}
    cache={}
    rows=[]
    for gid,g in gos.items():
        tid=go2tr.get(gid)
        if tid is None: continue
        w=world(trs,tid,cache)
        rows.append((g['name'], g['active'], w[0], trs[tid]['father']))
    print('--- primeros 25 ---')
    for r in rows[:25]:
        print(f"{r[0]!r:40} act={r[1]} pos=({r[2][0]:.2f},{r[2][1]:.2f},{r[2][2]:.2f}) padre={r[3]}")
    xs=[r[2][0] for r in rows]; ys=[r[2][1] for r in rows]; zs=[r[2][2] for r in rows]
    print('rango X',min(xs),max(xs),'Y',min(ys),max(ys),'Z',min(zs),max(zs))
    from collections import Counter
    print(Counter(r[0] for r in rows).most_common(25))
