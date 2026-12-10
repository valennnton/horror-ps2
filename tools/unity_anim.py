"""unity_anim.py - Lee AnimationClip (animación legacy) de Unity 3.5 y la muestrea por hueso."""
import math
from level_dump import R

def _curve(r, nval):
    n = r.i32()
    if n < 0 or n > 200000:
        raise ValueError(f"curva: cantidad de claves inválida {n}")
    keys = []
    for _ in range(n):
        t = r.f(); v = r.fl(nval); ins = r.fl(nval); outs = r.fl(nval)
        keys.append((t, v, ins, outs))
    pre = r.i32(); post = r.i32()
    return keys, pre, post

def parse_clip(d):
    r = R(d); name = r.str(); r.p += 4
    out = dict(name=name, rot={}, pos={}, scale={})
    for kind, nval in (('rot', 4), ('_comp', 4), ('pos', 3), ('scale', 3)):
        cnt = r.i32()
        if not (0 <= cnt < 2000): raise ValueError(f'{kind}: cantidad absurda {cnt}')
        if kind == '_comp':
            if cnt: raise ValueError('curvas de rotación comprimidas: no soportadas')
            continue
        for _ in range(cnt):
            keys, pre, post = _curve(r, nval)
            if not (0 <= pre < 8 and 0 <= post < 8): raise ValueError(f'{kind}: modo de extrapolación inválido {pre},{post}')
            path = r.str()
            out[kind][path] = keys
    out['float_curves'] = r.i32()
    out['_end'] = r.p
    return out

def _hermite(a, b, t, i):
    dt = b[0] - a[0]
    if dt <= 0: return a[1][i]
    s = (t - a[0]) / dt; s2 = s*s; s3 = s2*s
    return ((2*s3-3*s2+1)*a[1][i] + (s3-2*s2+s)*dt*a[3][i]
            + (-2*s3+3*s2)*b[1][i] + (s3-s2)*dt*b[2][i])

def sample(keys, t, nval, loop_len=None, quat=False):
    if not keys: return [0.0]*nval
    if loop_len and loop_len > 0: t %= loop_len
    if t <= keys[0][0]: return list(keys[0][1])
    if t >= keys[-1][0]: return list(keys[-1][1])
    for a, b in zip(keys, keys[1:]):
        if a[0] <= t <= b[0]:
            if quat:
                q = [_hermite(a, b, t, i) for i in range(4)]
                norm = math.sqrt(sum(x*x for x in q)) or 1.0
                return [x/norm for x in q]
            return [_hermite(a, b, t, i) for i in range(nval)]
    return list(keys[-1][1])

def duration(clip):
    return max([k[-1][0] for c in ('rot', 'pos', 'scale') for k in clip[c].values()] + [0.0])
