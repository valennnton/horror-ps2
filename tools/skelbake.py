"""skelbake.py - Reconstruye esqueletos de Unity 3.5 y genera mallas SKM1 animadas."""
import os
import struct
import collections
import numpy as np
from unity35 import SFile
from unity_mesh import parse_mesh, decimate_skinned
from unity_anim import parse_clip, sample, duration

FPS = 30.0


def _mat(p, q, s):
    x, y, z, w = q
    R = np.array([
        [1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
        [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
        [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]
    ])
    M = np.eye(4)
    M[:3, :3] = R * np.array(s)[None, :]
    M[:3, 3] = p
    return M


def write_skm(path, verts, subs, skin, mats, fps, dur, loop):
    """Escribe matrices (frames, bones, 3, 4) y vértices con cuatro influencias."""
    flat = [i for sub in subs for i in sub]
    nf, nb = mats.shape[0], mats.shape[1]
    if not verts or not flat or len(verts) > 65535 or nb > 255:
        raise ValueError("malla SKM fuera de límites")
    if len(skin) != len(verts) or not nf or nf > 600:
        raise ValueError("datos de skinning inconsistentes")
    with open(path, "wb") as out:
        out.write(b"SKM1" + struct.pack("<5I", len(verts), len(subs), len(flat), nb, nf))
        out.write(struct.pack("<2fI", fps, dur, 1 if loop else 0))
        first = 0
        for sub in subs:
            if len(sub) % 3:
                raise ValueError("submalla no triangular")
            out.write(struct.pack("<2I", first, len(sub)))
            first += len(sub)
        for v, influences in zip(verts, skin):
            weights = np.array(influences[:4], dtype=float)
            weights = weights / max(float(weights.sum()), 1e-6)
            quantized = np.round(weights * 255).astype(int)
            quantized[np.argmax(quantized)] += 255 - int(quantized.sum())
            bones = [int(b) for b in influences[4:8]]
            if len(bones) != 4 or any(b < 0 or b >= nb or b > 255 for b in bones):
                raise ValueError("índice de hueso fuera de rango")
            out.write(struct.pack("<5f4B4B", v[0], v[1], v[2], v[6], v[7],
                                  *bones, *[max(0, min(255, int(w))) for w in quantized]))
        out.write(struct.pack("<%dH" % len(flat), *flat))
        if len(flat) & 1:
            out.write(b"\0\0")
        out.write(mats.astype("<f4").tobytes())


def bake_characters(objs, ttree, tworld, data_dir, out_dir, budget=3500,
                    exclude_roots=(), log=print):
    children = collections.defaultdict(list)
    for tid, transform in ttree.items():
        children[transform["parent"]].append(tid)

    def subtree(tid):
        yield tid
        for child in children.get(tid, []):
            yield from subtree(child)

    sfiles = {}

    def sf(src):
        if src not in sfiles:
            sfiles[src] = SFile(os.path.join(data_dir, src))
        return sfiles[src]

    skinned = [o for o in objs if o.get("skinned") and o.get("bones") and o.get("mesh_id")]
    written, chars = {}, []
    os.makedirs(out_dir, exist_ok=True)

    for animator in objs:
        anim = animator.get("anim")
        if not anim or not anim.get("default") or animator["root"] in exclude_roots:
            continue
        src, pid = anim["default"]
        clip = parse_clip(sf(src).data(pid))
        if not clip["rot"]:
            continue
        tids = set(subtree(animator["tid"]))
        parts_obj = [o for o in skinned if o["tid"] in tids]
        if not parts_obj:
            continue

        def path_of(tid):
            names = []
            while tid != animator["tid"]:
                names.append(ttree[tid]["name"])
                tid = ttree[tid]["parent"]
            return "/".join(reversed(names))

        dur = duration(clip)
        loop = dur >= 0.2
        nframes = max(2, int(round(dur * FPS))) if loop else 1
        times = [k / FPS for k in range(nframes)] if loop else [dur]
        memo = {}

        def world_anim(tid, frame):
            if tid == animator["tid"]:
                return np.eye(4)
            key = (tid, frame)
            if key in memo:
                return memo[key]
            transform = ttree[tid]
            path = path_of(tid)
            tm = times[frame]
            q = sample(clip["rot"][path], tm, 4, dur if loop else None, quat=True) if path in clip["rot"] else transform["lq"]
            scale = sample(clip["scale"][path], tm, 3, dur if loop else None) if path in clip["scale"] else transform["ls"]
            pos = sample(clip["pos"][path], tm, 3, dur if loop else None) if path in clip["pos"] else transform["lp"]
            result = world_anim(transform["parent"], frame) @ _mat(pos, q, scale)
            memo[key] = result
            return result

        parsed = {}
        for obj in parts_obj:
            mesh_source, mesh_id = obj["mesh_id"].rsplit(":", 1)
            parsed[obj["id"]] = parse_mesh(sf(mesh_source).data(int(mesh_id)))
        total_tris = sum(sum(len(sub) for sub in parsed[o["id"]][2]) // 3 for o in parts_obj)
        ratio = min(1.0, budget / max(total_tris, 1))
        parts, bounds_min, bounds_max = [], np.full(3, 1e9), np.full(3, -1e9)

        for obj in parts_obj:
            name, verts, subs, valid, skin, bind = parsed[obj["id"]]
            if not skin or not bind or len(bind) != len(obj["bones"]) or len(skin) != len(verts):
                continue
            cache_key = (src, pid, obj["mesh_id"])
            cached = written.get(cache_key)
            mats = np.stack([
                np.stack([(world_anim(tid, frame) @ np.array(bindpose).reshape(4, 4))[:3, :4]
                          for tid, bindpose in zip(obj["bones"], bind)])
                for frame in range(nframes)
            ])
            if cached is None:
                before = sum(len(sub) for sub in subs) // 3
                v2, s2, k2 = verts, subs, skin
                if ratio < 1.0:
                    v2, s2, k2 = decimate_skinned(verts, subs, skin, max(150, int(before * ratio)))
                filename = "char_%s.skm" % obj["id"]
                write_skm(os.path.join(out_dir, filename), v2, s2, k2, mats, FPS, dur, loop)
                log("%s: %d -> %d triángulos, %d huesos, %d cuadros" %
                    (name, before, sum(len(sub) for sub in s2)//3, mats.shape[1], nframes))

                points = np.array([v[:3] for v in v2])
                influences = k2
                bmin, bmax = np.full(3, 1e9), np.full(3, -1e9)
                vh = np.concatenate([points, np.ones((len(points), 1))], axis=1)
                for frame in range(nframes):
                    accum = np.zeros_like(points)
                    for k in range(4):
                        weights = np.array([item[k] for item in influences])[:, None]
                        bone_ids = np.array([int(item[4+k]) for item in influences])
                        accum += weights * np.einsum("nij,nj->ni", mats[frame][bone_ids], vh)
                    bmin = np.minimum(bmin, accum.min(0))
                    bmax = np.maximum(bmax, accum.max(0))
                cached = (filename, bmin, bmax)
                written[cache_key] = cached

            bounds_min = np.minimum(bounds_min, cached[1])
            bounds_max = np.maximum(bounds_max, cached[2])
            parts.append(dict(file=cached[0], tex_refs=obj.get("tex_refs"), obj=obj["id"]))
            obj["_charpart"] = True

        if parts:
            center = (bounds_min + bounds_max) / 2
            chars.append(dict(
                root_tid=animator["tid"], root_go=animator["id"], root_name=animator["name"],
                root=_mat(*tworld[animator["tid"]])[:3, :4].reshape(-1).tolist(),
                center=center.tolist(), radius=float(np.linalg.norm(bounds_max-bounds_min)/2),
                parts=parts, loop=loop, dur=dur, frames=nframes, clip=clip["name"]
            ))
    return chars
