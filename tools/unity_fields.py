"""Lee los campos públicos de un MonoBehaviour de Unity 3.5 (sin typetree) usando los tipos de Assembly-CSharp.dll."""
import os, struct, sys
sys.path.insert(0, '/home/claude')
from ildump import Asm
from level_dump import R
_a = None
def asm():
    global _a
    if _a is None: _a = Asm(os.path.join(os.environ.get('UNITY_DATA_DIR', '/mnt/user-data/uploads'), 'Assembly-CSharp.dll'))
    return _a
def _blob(a, i):
    o, s = a.streams['#Blob']; p = o + i; b = a.d[p]
    if b & 0x80 == 0: n = b; p += 1
    elif b & 0xC0 == 0x80: n = ((b & 0x3F) << 8) | a.d[p+1]; p += 2
    else: n = ((b & 0x1F) << 24) | (a.d[p+1] << 16) | (a.d[p+2] << 8) | a.d[p+3]; p += 4
    return a.d[p:p+n]
ET = {2: 'bool', 4: 'i1', 5: 'u1', 6: 'i2', 7: 'u2', 8: 'int', 0xC: 'float', 0xE: 'string', 0x11: 'enum', 0x12: 'ptr'}
def public_fields(cls):
    a = asm(); t = [x for x in a.types if x['name'] == cls][0]; out = []
    for f in t['fields']:
        r = a.T[4][f-1]
        if r[0] & 7 != 6 or r[0] & 0x10: continue
        sig = _blob(a, r[2]); et = sig[1]; elem = None
        if et == 0x1D: elem = ET.get(sig[2], 'ptr')
        out.append((a.S(r[1]), 'array' if et == 0x1D else ET.get(et, hex(et)), elem))
    return out
def parse(cls, data, header_name_read=True):
    """data = bytes de la MonoBehaviour. Devuelve dict nombre -> valor. PPtr -> (fileID, pathID)."""
    r = R(data); r.pptr(); r.u8(); r.align(); r.pptr(); r.str()
    out = {}
    for name, ty, elem in public_fields(cls):
        if ty == 'bool': out[name] = r.u8(); r.align()
        elif ty in ('int', 'enum'): out[name] = r.i32()
        elif ty == 'float': out[name] = r.f()
        elif ty == 'ptr': out[name] = r.pptr()
        elif ty == 'string': out[name] = r.str()
        elif ty == 'array':
            n = r.i32(); sz = 8 if elem == 'ptr' else 4
            out[name] = [r.pptr() if elem == 'ptr' else (r.f() if elem == 'float' else r.i32()) for _ in range(n)]
        else: raise ValueError(f'{cls}.{name}: tipo {ty} no soportado')
    return out
