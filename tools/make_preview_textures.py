import json, struct, sys, re
from PIL import Image
OUT='/mnt/user-data/outputs/ps2_level'
h=open(OUT+'/level2_ps2.h').read()
files=re.findall(r'"textures/([^"]+)"', h)
with open('/tmp/preview_tex.bin','wb') as f:
    f.write(struct.pack('<I',len(files)))
    for fn in files:
        im=Image.open(OUT+'/textures/'+fn).convert('RGBA'); f.write(struct.pack('<II',*im.size)); f.write(im.tobytes())
print(len(files),'texturas para la vista previa')
d=json.load(open(OUT+'/level2.json'))
import math
def qrot(q,v):
    x,y,z,w=q; vx,vy,vz=v
    tx=2*(y*vz-z*vy); ty=2*(z*vx-x*vz); tz=2*(x*vy-y*vx)
    return (vx+w*tx+(y*tz-z*ty), vy+w*ty+(z*tx-x*tz), vz+w*tz+(x*ty-y*tx))
c=[o for o in d if o['name']=='Main Camera'][0]
f=qrot(c['rot'],(0,0,1))
print(json.dumps(dict(pos=c['pos'],yaw=math.atan2(f[0],f[2]),pitch=math.asin(f[1]))))
