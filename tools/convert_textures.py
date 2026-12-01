#!/usr/bin/env python3
"""
convert_textures.py - Convierte las Texture2D de Unity 3.5 a PNG de 8 bits con paleta (256 colores),
reducidas para la VRAM de la PS2 (4 MB). gsKit las puede cargar con gsKit_texture_png().

Uso: python3 convert_textures.py --data RUTA/NombreJuego_Data --out salida/textures --max 128
"""
import argparse, os, sys, io, json, struct
ap = argparse.ArgumentParser()
ap.add_argument('--data', default=os.environ.get('UNITY_DATA_DIR', '.'))
ap.add_argument('--out', default='textures')
ap.add_argument('--max', type=int, default=128, help='lado máximo en píxeles (potencia de 2)')
a = ap.parse_args()
os.environ['UNITY_DATA_DIR'] = a.data
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
from unity35 import SFile
from level_dump import R

def dds(w, h, fourcc, blob):
    hdr = struct.pack('<4sI', b'DDS ', 124)
    hdr += struct.pack('<IIIIII', 0x1007 | 0x80000, h, w, len(blob), 0, 1) + b'\0' * 44
    hdr += struct.pack('<II4s5I', 32, 4, fourcc, 0, 0, 0, 0, 0) + struct.pack('<IIIII', 0x1000, 0, 0, 0, 0)
    return hdr + blob

def decode(fmt, w, h, data):
    if fmt == 10: return Image.open(io.BytesIO(dds(w, h, b'DXT1', data[:w*h//2]))).convert('RGBA')
    if fmt == 12: return Image.open(io.BytesIO(dds(w, h, b'DXT5', data[:w*h]))).convert('RGBA')
    if fmt == 3:  return Image.frombytes('RGB', (w, h), data[:w*h*3]).convert('RGBA')
    if fmt == 4:  return Image.frombytes('RGBA', (w, h), data[:w*h*4])
    if fmt == 5:  # ARGB32
        im = Image.frombytes('RGBA', (w, h), data[:w*h*4]); aa, r, g, b = im.split(); return Image.merge('RGBA', (r, g, b, aa))
    if fmt == 7:  # RGB565
        px = struct.unpack('<%dH' % (w*h), data[:w*h*2])
        return Image.frombytes('RGB', (w, h), bytes(c for p in px for c in ((p >> 11) * 255 // 31, ((p >> 5) & 63) * 255 // 63, (p & 31) * 255 // 31))).convert('RGBA')
    raise ValueError('formato %d no soportado' % fmt)

os.makedirs(a.out, exist_ok=True)
report, tot_in, tot_out, skipped = [], 0, 0, []
for fn in sorted(os.listdir(a.data)):
    if not (fn.startswith('sharedassets') and fn.endswith('.assets')) and fn != 'mainData': continue
    f = SFile(os.path.join(a.data, fn))
    for pid, o in sorted(f.objs.items()):
        if o['cid'] != 28: continue
        d = f.data(pid); r = R(d)
        name = r.str(); w = r.i32(); h = r.i32(); cis = r.i32(); fmt = r.i32()
        try:
            im = decode(fmt, w, h, d[-cis:]).transpose(Image.FLIP_TOP_BOTTOM)   # Unity guarda de abajo hacia arriba
        except Exception as e:
            skipped.append((fn, name, fmt, str(e))); continue
        has_alpha = im.getchannel('A').getextrema()[0] < 255
        scale = max(w, h) / a.max if max(w, h) > a.max else 1
        nw, nh = max(8, int(w / scale)), max(8, int(h / scale))
        im2 = im.resize((nw, nh), Image.LANCZOS)
        if has_alpha: q = im2.quantize(256, method=Image.FASTOCTREE)
        else:         q = im2.convert('RGB').quantize(256, method=Image.MEDIANCUT)
        safe = ''.join(c if c.isalnum() or c in '-_' else '_' for c in name)
        out = f"sa{fn.replace('sharedassets','').replace('.assets','') or 'M'}_{pid}_{safe}.png"
        q.save(os.path.join(a.out, out), optimize=True)
        in_b, out_b = cis, nw * nh + 1024
        tot_in += in_b; tot_out += out_b
        report.append(dict(source=fn, unity_id=pid, name=name, file=out, orig=[w, h], size=[nw, nh], alpha=has_alpha, vram_bytes=out_b))
json.dump(report, open(os.path.join(a.out, 'textures.json'), 'w'), indent=1)
print(f'{len(report)} texturas convertidas, {len(skipped)} omitidas')
print(f'datos originales: {tot_in/1048576:.1f} MB  ->  VRAM PS2 (8 bits + paleta): {tot_out/1048576:.2f} MB de 4 MB')
for s in skipped: print('omitida:', s)
