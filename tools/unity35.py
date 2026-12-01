import struct, sys, os, collections

CLASS_NAMES = {1:'GameObject',4:'Transform',20:'Camera',21:'Material',23:'MeshRenderer',25:'Renderer',28:'Texture2D',
 33:'MeshFilter',43:'Mesh',48:'Shader',54:'Rigidbody',64:'MeshCollider',65:'BoxCollider',74:'AnimationClip',
 82:'AudioSource',83:'AudioClip',81:'AudioListener',95:'Animator',108:'Light',111:'Animation',114:'MonoBehaviour',
 115:'MonoScript',120:'LineRenderer',124:'Behaviour',128:'Font',135:'SphereCollider',136:'CapsuleCollider',
 137:'SkinnedMeshRenderer',143:'CharacterController',152:'MovieTexture',153:'ConfigurableJoint',
 29:'OcclusionCullingSettings',104:'RenderSettings',157:'LightmapSettings',196:'NavMeshSettings',
 198:'ParticleSystem',199:'ParticleSystemRenderer',212:'SpriteRenderer',213:'Sprite',
 12:'ParticleAnimator',13:'InputManager',30:'GraphicsSettings',47:'Substance?',89:'Cubemap',
 12:'ParticleAnimator',26:'TextRenderer',27:'Texture',49:'TextAsset',68:'EllipsoidParticleEmitter',
 141:'BuildSettings',142:'AssetBundle',150:'PreloadData',121:'GameManager',
 96:'TrailRenderer',102:'TextMesh',117:'Texture3D',110:'WheelCollider',141:'BuildSettings'}

class SFile:
    def __init__(self, path):
        self.path = path
        d = open(path,'rb').read()
        self.d = d
        meta, fsize, ver, doff = struct.unpack('>IIII', d[:16])
        self.version, self.dataoff = ver, doff
        self.endian = d[16]   # 0 little
        p = 20
        e = d.index(b'\0', p)
        self.unity = d[p:e].decode(); p = e+1
        self.platform = struct.unpack('<i', d[p:p+4])[0]; p += 4
        ntypes = struct.unpack('<i', d[p:p+4])[0]; p += 4
        assert ntypes == 0, ('typetree present', ntypes)
        bigid = struct.unpack('<i', d[p:p+4])[0]; p += 4
        nobj = struct.unpack('<i', d[p:p+4])[0]; p += 4
        self.objs = {}
        for _ in range(nobj):
            pid, off, size, tid, cid, dest = struct.unpack('<iIIihh', d[p:p+20]); p += 20
            self.objs[pid] = dict(off=off+doff, size=size, cid=cid)
        # scripts + externals
        self.scripts = []
        next = struct.unpack('<i', d[p:p+4])[0]; p += 4
        self.externals = []
        for _ in range(next):
            e = d.index(b'\0', p); name = d[p:e].decode('latin1'); p = e+1
            guid = d[p:p+16]; p += 16
            typ = struct.unpack('<i', d[p:p+4])[0]; p += 4
            e = d.index(b'\0', p); path2 = d[p:e].decode('latin1'); p = e+1
            self.externals.append(path2 or name)
    def data(self, pid):
        o = self.objs[pid]; return self.d[o['off']:o['off']+o['size']]
    def counts(self):
        c = collections.Counter(o['cid'] for o in self.objs.values())
        return {CLASS_NAMES.get(k,k):v for k,v in sorted(c.items(), key=lambda kv:-kv[1])}

if __name__ == '__main__':
    base = '/mnt/user-data/uploads'
    for n in ['level0','level1','level2','level3','level4','mainData','sharedassets0.assets','sharedassets1.assets',
              'sharedassets2.assets','sharedassets3.assets','sharedassets4.assets','sharedassets5.assets']:
        try:
            f = SFile(os.path.join(base,n))
            print(f'== {n}: v{f.version} unity {f.unity} objs={len(f.objs)} ext={f.externals}')
            print('  ', f.counts())
        except Exception as ex:
            print(f'== {n}: ERROR {ex!r}')
