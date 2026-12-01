#!/usr/bin/env python3
"""
convert_audio.py - Extrae los AudioClip (WAV) de los sharedassets de Unity 3.5 y los convierte a PCM crudo
(16 bits, mono, 22050 Hz) para el mezclador de audio de la PS2 (audio.h). Requiere ffmpeg.
Uso: python3 convert_audio.py --data RUTA/Juego_Data --out audio [--rate 22050]
"""
import argparse, os, sys, json, struct, subprocess
ap = argparse.ArgumentParser()
ap.add_argument('--data', default=os.environ.get('UNITY_DATA_DIR', '.'))
ap.add_argument('--out', default='audio')
ap.add_argument('--rate', type=int, default=22050)
a = ap.parse_args()
os.environ['UNITY_DATA_DIR'] = a.data
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from unity35 import SFile
from level_dump import R
os.makedirs(a.out, exist_ok=True); tmp = os.path.join(a.out, '_tmp'); os.makedirs(tmp, exist_ok=True)
rep, skipped, total = [], [], 0
for fn in sorted(os.listdir(a.data)):
    if not (fn.startswith('sharedassets') and fn.endswith('.assets')): continue
    f = SFile(os.path.join(a.data, fn))
    for pid, o in sorted(f.objs.items()):
        if o['cid'] != 83: continue
        d = f.data(pid); r = R(d); name = r.str()
        k = d.find(b'RIFF', r.p, r.p + 64)
        ext = 'wav'
        if k < 0: k = d.find(b'OggS', r.p, r.p + 64); ext = 'ogg'          # Ogg Vorbis (type 14), también incrustado en el .assets
        if k >= 0:
            size = struct.unpack_from('<I', d, k - 4)[0]; blob = d[k:k + size]
        else:                                                                # streaming: los datos están en el .resS del mismo .assets
            fmt_, typ_, fa, fb, size, off = struct.unpack_from('<6I', d, r.p)
            base = fn[:-len('.assets')]
            cand = [os.path.join(a.data, c) for c in (base + '.assets.resS', base + '_assets.resS')]
            res = next((c for c in cand if os.path.exists(c)), None)
            if not res: skipped.append((fn, name, 'streaming: falta ' + base + '.assets.resS')); continue
            with open(res, 'rb') as rf: rf.seek(off); blob = rf.read(size)
            ext = 'wav' if blob[:4] == b'RIFF' else ('ogg' if blob[:4] == b'OggS' else 'bin')
        safe = ''.join(c if c.isalnum() or c in '-_' else '_' for c in name)
        wav = os.path.join(tmp, f'{pid}.{ext}'); open(wav, 'wb').write(blob)
        out = f'{fn.replace("sharedassets", "sa").replace(".assets", "")}_{pid}_{safe}.pcm'
        p = subprocess.run(['ffmpeg', '-y', '-v', 'error', '-i', wav, '-ac', '1', '-ar', str(a.rate), '-f', 's16le', os.path.join(a.out, out)], capture_output=True)
        if p.returncode: skipped.append((fn, name, p.stderr.decode()[:80])); continue
        n = os.path.getsize(os.path.join(a.out, out)); total += n
        rep.append(dict(source=fn, unity_id=pid, id=f'{fn}:{pid}', name=name, file=out, bytes=n, seconds=round(n / 2 / a.rate, 2)))
for x in os.listdir(tmp): os.remove(os.path.join(tmp, x))
os.rmdir(tmp)
json.dump(dict(rate=a.rate, clips=rep), open(os.path.join(a.out, 'audio.json'), 'w'), indent=1)
print(f'{len(rep)} sonidos convertidos, {total/1048576:.1f} MB en RAM a {a.rate} Hz mono 16 bits; omitidos: {len(skipped)}')
for s in skipped: print('omitido:', s)
for c in sorted(rep, key=lambda c: -c['bytes'])[:25]: print(f"  {c['unity_id']:5} {c['name']:24} {c['seconds']:6.1f} s  {c['bytes']/1024:7.0f} KB")
