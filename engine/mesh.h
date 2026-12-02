// mesh.h - Cargador de archivos .msh (salida de convert_meshes.py). Header-only.
// Formato: ver cabecera de tools/convert_meshes.py. Little-endian = nativo en la PS2.
#ifndef MESH_H
#define MESH_H

#include <stdio.h>
#include <cstdio>
#include <stdlib.h>
#include <string.h>

struct MshHeader {
    char     magic[4];       // "MSH1"
    unsigned nverts, nsub, nindices;
    float    bsphere[4];     // centro xyz + radio
    float    bmin[3], bmax[3];
};
struct MshSub    { unsigned firstIndex, indexCount; };            // un material por submalla
struct MshVertex { float x, y, z; signed char nx, ny, nz, pad; float u, v; };   // 24 bytes

struct Mesh {
    MshHeader  h;
    MshSub*    subs;
    MshVertex* verts;
    unsigned short* indices;  // lista de triángulos
    void*      blob;
};

// Devuelve 1 si cargó bien. path puede ser "host:meshes/sa3_325.msh", "mc0:...", "cdrom0:\\..."
static inline int meshLoad(Mesh* m, const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fread(&m->h, sizeof(MshHeader), 1, f) != 1 || memcmp(m->h.magic, "MSH1", 4) != 0) { fclose(f); return 0; }
    size_t sb = m->h.nsub * sizeof(MshSub), vb = m->h.nverts * sizeof(MshVertex);
    size_t ib = (m->h.nindices * 2 + 3) & ~(size_t)3;
    m->blob = malloc(sb + vb + ib);
    if (!m->blob || fread(m->blob, 1, sb + vb + ib, f) != sb + vb + ib) { free(m->blob); fclose(f); return 0; }
    fclose(f);
    m->subs    = (MshSub*)m->blob;
    m->verts   = (MshVertex*)((char*)m->blob + sb);
    m->indices = (unsigned short*)((char*)m->blob + sb + vb);
    return 1;
}
static inline void meshFree(Mesh* m) { free(m->blob); m->blob = 0; }

#endif
