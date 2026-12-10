#!/usr/bin/env python3
"""Valida los 16 modelos SKM1 usados por engine/level2_anim.h."""
import hashlib
import json
import os
import struct
import sys

root = sys.argv[1] if len(sys.argv) > 1 else "meshes"
manifest_path = os.path.join(root, "animated_models_manifest.json")
with open(manifest_path, "r", encoding="utf-8") as f:
    manifest = json.load(f)
if manifest.get("format") != "SKM1" or manifest.get("count") != 16:
    raise SystemExit("ERROR: manifiesto SKM1 incorrecto")

errors = []
for item in manifest["assets"]:
    path = os.path.join(root, item["file"])
    try:
        data = open(path, "rb").read()
    except OSError:
        errors.append(f"FALTA: {path}")
        continue
    if len(data) != item["bytes"]:
        errors.append(f"TAMANO: {path} ({len(data)} != {item['bytes']})")
        continue
    if hashlib.sha256(data).hexdigest() != item["sha256"]:
        errors.append(f"SHA256: {path}")
        continue
    if len(data) < 36 or data[:4] != b"SKM1":
        errors.append(f"FORMATO: {path}")
        continue
    nv, ns, ni, nb, nf = struct.unpack_from("<5I", data, 4)
    fps, duration, loop = struct.unpack_from("<2fI", data, 24)
    expected = 36 + ns * 8 + nv * 28 + ((ni * 2 + 3) & ~3) + nf * nb * 48
    if (not nv or not ns or not ni or not nb or not nf or
        ni % 3 or nb > 255 or nf > 600 or loop > 1 or
        expected != len(data)):
        errors.append(f"HEADER/LONGITUD: {path}")
        continue
    print(f"OK {item['file']}: {nv} vertices, {nb} huesos, {nf} cuadros")

if errors:
    print("\n".join(errors), file=sys.stderr)
    raise SystemExit(1)
print(f"OK: {manifest['count']} modelos SKM1 verificados.")
