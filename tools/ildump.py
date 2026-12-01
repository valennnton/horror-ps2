#!/usr/bin/env python3
"""Mini desensamblador de IL de .NET (solo lectura) para ver qué hacen los scripts de Unity sin ILSpy."""
import struct, sys

OPS = {}
def _reg(code, name, op='N'): OPS[code] = (name, op)
for i, n in enumerate("nop break ldarg.0 ldarg.1 ldarg.2 ldarg.3 ldloc.0 ldloc.1 ldloc.2 ldloc.3 stloc.0 stloc.1 stloc.2 stloc.3".split()): _reg(i, n)
_reg(0x0E,'ldarg.s','b');_reg(0x0F,'ldarga.s','b');_reg(0x10,'starg.s','b');_reg(0x11,'ldloc.s','b');_reg(0x12,'ldloca.s','b');_reg(0x13,'stloc.s','b')
_reg(0x14,'ldnull')
for i, n in enumerate("ldc.i4.m1 ldc.i4.0 ldc.i4.1 ldc.i4.2 ldc.i4.3 ldc.i4.4 ldc.i4.5 ldc.i4.6 ldc.i4.7 ldc.i4.8".split()): _reg(0x15+i, n)
_reg(0x1F,'ldc.i4.s','sb');_reg(0x20,'ldc.i4','i');_reg(0x21,'ldc.i8','q');_reg(0x22,'ldc.r4','f');_reg(0x23,'ldc.r8','d')
_reg(0x25,'dup');_reg(0x26,'pop');_reg(0x27,'jmp','t');_reg(0x28,'call','t');_reg(0x29,'calli','t');_reg(0x2A,'ret')
for i, n in enumerate("br.s brfalse.s brtrue.s beq.s bge.s bgt.s ble.s blt.s bne.un.s bge.un.s bgt.un.s ble.un.s blt.un.s".split()): _reg(0x2B+i, n, 'br1')
for i, n in enumerate("br brfalse brtrue beq bge bgt ble blt bne.un bge.un bgt.un ble.un blt.un".split()): _reg(0x38+i, n, 'br4')
_reg(0x45,'switch','sw')
for i, n in enumerate("ldind.i1 ldind.u1 ldind.i2 ldind.u2 ldind.i4 ldind.u4 ldind.i8 ldind.i ldind.r4 ldind.r8 ldind.ref stind.ref stind.i1 stind.i2 stind.i4 stind.i8 stind.r4 stind.r8 add sub mul div div.un rem rem.un and or xor shl shr shr.un neg not conv.i1 conv.i2 conv.i4 conv.i8 conv.r4 conv.r8 conv.u4 conv.u8".split()): _reg(0x46+i, n)
_reg(0x6F,'callvirt','t');_reg(0x70,'cpobj','t');_reg(0x71,'ldobj','t');_reg(0x72,'ldstr','t');_reg(0x73,'newobj','t');_reg(0x74,'castclass','t');_reg(0x75,'isinst','t');_reg(0x76,'conv.r.un')
_reg(0x79,'unbox','t');_reg(0x7A,'throw');_reg(0x7B,'ldfld','t');_reg(0x7C,'ldflda','t');_reg(0x7D,'stfld','t');_reg(0x7E,'ldsfld','t');_reg(0x7F,'ldsflda','t');_reg(0x80,'stsfld','t');_reg(0x81,'stobj','t')
for i, n in enumerate("conv.ovf.i1.un conv.ovf.i2.un conv.ovf.i4.un conv.ovf.i8.un conv.ovf.u1.un conv.ovf.u2.un conv.ovf.u4.un conv.ovf.u8.un conv.ovf.i.un conv.ovf.u.un".split()): _reg(0x82+i, n)
_reg(0x8C,'box','t');_reg(0x8D,'newarr','t');_reg(0x8E,'ldlen');_reg(0x8F,'ldelema','t')
for i, n in enumerate("ldelem.i1 ldelem.u1 ldelem.i2 ldelem.u2 ldelem.i4 ldelem.u4 ldelem.i8 ldelem.i ldelem.r4 ldelem.r8 ldelem.ref stelem.i stelem.i1 stelem.i2 stelem.i4 stelem.i8 stelem.r4 stelem.r8 stelem.ref".split()): _reg(0x90+i, n)
_reg(0xA3,'ldelem','t');_reg(0xA4,'stelem','t');_reg(0xA5,'unbox.any','t')
for i, n in enumerate("conv.ovf.i1 conv.ovf.u1 conv.ovf.i2 conv.ovf.u2 conv.ovf.i4 conv.ovf.u4 conv.ovf.i8 conv.ovf.u8".split()): _reg(0xB3+i, n)
_reg(0xC2,'refanyval','t');_reg(0xC3,'ckfinite');_reg(0xC6,'mkrefany','t');_reg(0xD0,'ldtoken','t')
for i, n in enumerate("conv.u2 conv.u1 conv.i conv.ovf.i conv.ovf.u add.ovf add.ovf.un mul.ovf mul.ovf.un sub.ovf sub.ovf.un endfinally".split()): _reg(0xD1+i, n)
_reg(0xDD,'leave','br4');_reg(0xDE,'leave.s','br1');_reg(0xDF,'stind.i');_reg(0xE0,'conv.u')
OPS2 = {0x00:('arglist','N'),0x01:('ceq','N'),0x02:('cgt','N'),0x03:('cgt.un','N'),0x04:('clt','N'),0x05:('clt.un','N'),0x06:('ldftn','t'),0x07:('ldvirtftn','t'),
        0x09:('ldarg','h'),0x0A:('ldarga','h'),0x0B:('starg','h'),0x0C:('ldloc','h'),0x0D:('ldloca','h'),0x0E:('stloc','h'),0x0F:('localloc','N'),0x11:('endfilter','N'),
        0x12:('unaligned.','b'),0x13:('volatile.','N'),0x14:('tail.','N'),0x15:('initobj','t'),0x16:('constrained.','t'),0x17:('cpblk','N'),0x18:('initblk','N'),
        0x1A:('rethrow','N'),0x1C:('sizeof','t'),0x1D:('refanytype','N'),0x1E:('readonly.','N')}

class Asm:
    def __init__(self, path):
        d = self.d = open(path, 'rb').read()
        pe = struct.unpack_from('<I', d, 0x3C)[0]
        nsec = struct.unpack_from('<H', d, pe + 6)[0]; optsz = struct.unpack_from('<H', d, pe + 20)[0]
        opt = pe + 24; magic = struct.unpack_from('<H', d, opt)[0]
        ddoff = opt + (96 if magic == 0x10B else 112)
        clr_rva = struct.unpack_from('<I', d, ddoff + 14 * 8)[0]
        self.secs = []
        so = opt + optsz
        for i in range(nsec):
            vs, va, rs, rp = struct.unpack_from('<IIII', d, so + i * 40 + 8)
            self.secs.append((va, vs, rp))
        cli = self.off(clr_rva)
        md_rva = struct.unpack_from('<I', d, cli + 8)[0]
        md = self.off(md_rva); self.md = md
        vlen = struct.unpack_from('<I', d, md + 12)[0]
        p = md + 16 + vlen + 2; ns = struct.unpack_from('<H', d, p)[0]; p += 2
        self.streams = {}
        for _ in range(ns):
            o, s = struct.unpack_from('<II', d, p); p += 8
            e = d.index(b'\0', p); nm = d[p:e].decode(); p = (e + 4) & ~3
            self.streams[nm] = (md + o, s)
        self._tables()
    def off(self, rva):
        for va, vs, rp in self.secs:
            if va <= rva < va + max(vs, 1): return rva - va + rp
        raise ValueError(rva)
    def S(self, i):
        o, s = self.streams['#Strings']; e = self.d.index(b'\0', o + i); return self.d[o + i:e].decode('utf8', 'replace')
    def US(self, i):
        o, s = self.streams['#US']; p = o + i; b = self.d[p]
        if b & 0x80 == 0: n = b; p += 1
        elif b & 0xC0 == 0x80: n = ((b & 0x3F) << 8) | self.d[p+1]; p += 2
        else: n = ((b & 0x1F) << 24) | (self.d[p+1] << 16) | (self.d[p+2] << 8) | self.d[p+3]; p += 4
        return self.d[p:p + n - 1].decode('utf-16le', 'replace')
    def _tables(self):
        d = self.d; o, s = self.streams['#~']
        hs = d[o + 6]; mask = struct.unpack_from('<Q', d, o + 8)[0]
        rows = [0] * 64; p = o + 24
        for t in range(64):
            if mask >> t & 1: rows[t] = struct.unpack_from('<I', d, p)[0]; p += 4
        self.rows = rows
        sI = 4 if hs & 1 else 2; gI = 4 if hs & 2 else 2; bI = 4 if hs & 4 else 2
        def idx(t): return 4 if rows[t] >= 65536 else 2
        def coded(bits, tabs): return 4 if max(rows[t] for t in tabs) >= (1 << (16 - bits)) else 2
        TDR = coded(2, (2, 1, 27)); HC = coded(2, (4, 8, 23)); HCA = coded(5, (6,4,1,2,8,9,10,0,14,23,20,17,26,27,32,35,38,39,40,42,44,43))
        HFM = coded(1, (4, 8)); HDS = coded(2, (2, 6, 32)); MRP = coded(3, (2, 1, 26, 6, 27)); HS = coded(1, (20, 23))
        MDR = coded(1, (6, 10)); MF = coded(1, (4, 6)); IMP = coded(2, (38, 35, 39)); CAT = coded(3, (6, 10)); RS = coded(2, (0, 26, 35, 1)); TMD = coded(1, (2, 6))
        L = {0: [2, sI, gI, gI, gI], 1: [RS, sI, sI], 2: [4, sI, sI, TDR, idx(4), idx(6)], 3: [idx(4)], 4: [2, sI, bI], 5: [idx(6)], 6: [4, 2, 2, sI, bI, idx(8)],
             7: [idx(8)], 8: [2, 2, sI], 9: [idx(2), TDR], 10: [MRP, sI, bI], 11: [2, HC, bI], 12: [HCA, CAT, bI], 13: [HFM, bI], 14: [2, HDS, bI], 15: [2, 4, idx(2)],
             16: [4, idx(4)], 17: [bI], 18: [idx(2), idx(20)], 19: [idx(20)], 20: [2, sI, TDR], 21: [idx(2), idx(23)], 22: [idx(23)], 23: [2, sI, bI], 24: [2, idx(6), HS],
             25: [idx(2), MDR, MDR], 26: [sI], 27: [bI], 28: [2, MF, sI, idx(26)], 29: [4, idx(4)], 32: [4, 2, 2, 2, 2, 4, bI, sI, sI], 33: [4], 34: [4, 4, 4],
             35: [2, 2, 2, 2, 4, bI, sI, sI, bI], 36: [4, idx(35)], 37: [4, 4, 4, idx(35)], 38: [4, sI, bI], 39: [4, 4, sI, sI, IMP], 40: [4, 4, sI, IMP],
             41: [idx(2), idx(2)], 42: [2, 2, TMD, sI], 43: [MDR, bI], 44: [idx(42), TDR]}
        self.T = {}
        for t in range(64):
            if not rows[t]: continue
            tab = []
            for r in range(rows[t]):
                row = []
                for w in L[t]:
                    row.append(int.from_bytes(d[p:p + w], 'little')); p += w
                tab.append(row)
            self.T[t] = tab
        self.TDR_tags = (2, 1, 27)
        # TypeDef -> campos / métodos
        td = self.T[2]; self.types = []
        for i, r in enumerate(td):
            f0 = r[4]; f1 = td[i+1][4] if i + 1 < len(td) else rows[4] + 1
            m0 = r[5]; m1 = td[i+1][5] if i + 1 < len(td) else rows[6] + 1
            self.types.append(dict(name=self.S(r[1]), ns=self.S(r[2]), ext=r[3], fields=list(range(f0, f1)), methods=list(range(m0, m1))))
        self.field_owner = {}; self.method_owner = {}
        for ti, t in enumerate(self.types):
            for f in t['fields']: self.field_owner[f] = ti
            for m in t['methods']: self.method_owner[m] = ti
    def typeref_name(self, coded_val):
        tag, ix = coded_val & 3, coded_val >> 2
        if tag == 0: return self.types[ix - 1]['name'] if ix else '?'
        if tag == 1: r = self.T[1][ix - 1]; return self.S(r[1])
        return '<spec>'
    def tok(self, t):
        tb, ix = t >> 24, t & 0xFFFFFF
        try:
            if tb == 0x70: return '"' + self.US(ix).replace('\n', '\\n') + '"'
            if tb == 0x0A:
                r = self.T[10][ix - 1]; tag, ci = r[0] & 7, r[0] >> 3
                cls = self.types[ci - 1]['name'] if tag == 0 else (self.S(self.T[1][ci - 1][1]) if tag == 1 else '?')
                return f'{cls}::{self.S(r[1])}'
            if tb == 0x06: return f"{self.types[self.method_owner[ix]]['name']}::{self.S(self.T[6][ix-1][3])}"
            if tb == 0x04: return f"{self.types[self.field_owner[ix]]['name']}::{self.S(self.T[4][ix-1][1])}"
            if tb == 0x01: return self.S(self.T[1][ix - 1][1])
            if tb == 0x02: return self.types[ix - 1]['name']
            if tb == 0x2B: return 'methodspec'
        except Exception: pass
        return f'tok{t:08X}'
    def body(self, mi):
        rva = self.T[6][mi - 1][0]
        if not rva: return None
        d = self.d; p = self.off(rva); b = d[p]
        if b & 3 == 2: size = b >> 2; p += 1
        else:
            hdr = (struct.unpack_from('<H', d, p)[0] >> 12) * 4; size = struct.unpack_from('<I', d, p + 4)[0]; p += hdr
        return self.disasm(d[p:p + size])
    def disasm(self, code):
        out = []; i = 0
        while i < len(code):
            at = i; c = code[i]; i += 1
            if c == 0xFE: c2 = code[i]; i += 1; name, op = OPS2[c2]
            else: name, op = OPS.get(c, (f'op{c:02X}', 'N'))
            arg = ''
            if op == 'b': arg = str(code[i]); i += 1
            elif op == 'sb': arg = str(struct.unpack_from('<b', code, i)[0]); i += 1
            elif op == 'h': arg = str(struct.unpack_from('<H', code, i)[0]); i += 2
            elif op == 'i': arg = str(struct.unpack_from('<i', code, i)[0]); i += 4
            elif op == 'q': arg = str(struct.unpack_from('<q', code, i)[0]); i += 8
            elif op == 'f': arg = '%g' % struct.unpack_from('<f', code, i)[0]; i += 4
            elif op == 'd': arg = '%g' % struct.unpack_from('<d', code, i)[0]; i += 8
            elif op == 't': arg = self.tok(struct.unpack_from('<I', code, i)[0]); i += 4
            elif op == 'br1': arg = 'IL_%04X' % (i + 1 + struct.unpack_from('<b', code, i)[0]); i += 1
            elif op == 'br4': arg = 'IL_%04X' % (i + 4 + struct.unpack_from('<i', code, i)[0]); i += 4
            elif op == 'sw':
                n = struct.unpack_from('<I', code, i)[0]; i += 4; base = i + 4 * n
                arg = ' '.join('IL_%04X' % (base + struct.unpack_from('<i', code, i + 4 * k)[0]) for k in range(n)); i += 4 * n
            out.append(f'  IL_{at:04X}: {name} {arg}'.rstrip())
        return out
    def dump(self, only=None):
        for ti, t in enumerate(self.types):
            if t['name'] == '<Module>' or (only and t['name'] not in only): continue
            base = self.typeref_name(t['ext']) if t['ext'] else ''
            print(f"\n=== class {t['name']} : {base}")
            for f in t['fields']:
                if f - 1 < len(self.T[4]): print('  campo', self.S(self.T[4][f-1][1]))
            for m in t['methods']:
                if m - 1 >= len(self.T[6]): continue
                print(f"  -- método {self.S(self.T[6][m-1][3])}")
                for l in (self.body(m) or []): print(l)

if __name__ == '__main__':
    a = Asm(sys.argv[1]); a.dump(set(sys.argv[2:]) or None)
