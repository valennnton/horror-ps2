"""unity_anim.py - Lee AnimationClip legacy de Unity 3.5 y lo muestrea por hueso."""
import math
from level_dump import R


def _curve(r, nval, stride_extra=0):
    n = r.i32()
    if n < 0 or n > 200000:
        raise ValueError("cantidad de keys inválida: %d" % n)
    keys = []
    for _ in range(n):
        t = r.f()
        v = r.fl(nval)
        ins = r.fl(nval)
        outs = r.fl(nval)
        if stride_extra:
            r.p += stride_extra
        keys.append((t, v, ins, outs))
    pre = r.i32()
    post = r.i32()
    return keys, pre, post


def parse_clip(data):
    r = R(data)
    name = r.str()
    r.p += 4  # dos booleanos y relleno de Unity 3.5
    out = dict(name=name, rot={}, pos={}, scale={})
    for kind, nval in (("rot", 4), ("_comp", 4), ("pos", 3), ("scale", 3)):
        count = r.i32()
        if not (0 <= count < 2000):
            raise ValueError("%s: cantidad inválida %d" % (kind, count))
        if kind == "_comp":
            if count:
                raise ValueError("curvas de rotación comprimidas no soportadas")
            continue
        for _ in range(count):
            keys, pre, post = _curve(r, nval)
            if not (0 <= pre < 8 and 0 <= post < 8):
                raise ValueError("modo de extrapolación inválido")
            path = r.str()
            out[kind][path] = keys
    out["float_curves"] = r.i32()
    out["_end"] = r.p
    return out


def _hermite(k0, k1, t, i):
    dt = k1[0] - k0[0]
    if dt <= 0:
        return k0[1][i]
    s = (t - k0[0]) / dt
    s2, s3 = s * s, s * s * s
    return ((2*s3 - 3*s2 + 1) * k0[1][i] +
            (s3 - 2*s2 + s) * dt * k0[3][i] +
            (-2*s3 + 3*s2) * k1[1][i] +
            (s3 - s2) * dt * k1[2][i])


def sample(keys, t, nval, loop_len=None, quat=False):
    if not keys:
        return [0.0] * nval
    if loop_len and loop_len > 0:
        t %= loop_len
    if t <= keys[0][0]:
        return list(keys[0][1])
    if t >= keys[-1][0]:
        return list(keys[-1][1])
    for a, b in zip(keys, keys[1:]):
        if a[0] <= t <= b[0]:
            values = [_hermite(a, b, t, i) for i in range(nval)]
            if quat:
                norm = math.sqrt(sum(x*x for x in values)) or 1.0
                return [x / norm for x in values]
            return values
    return list(keys[-1][1])


def duration(clip):
    return max([keys[-1][0] for kind in ("rot", "pos", "scale")
                for keys in clip[kind].values() if keys] + [0.0])
