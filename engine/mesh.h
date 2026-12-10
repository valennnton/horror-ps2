// mesh.h - Cargador validado de archivos .msh (salida de convert_meshes.py).
// Formato little-endian. El archivo se valida completo antes de reservar memoria.
#ifndef MESH_H
#define MESH_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct MshHeader {
    char     magic[4];       // "MSH1"
    unsigned nverts, nsub, nindices;
    float    bsphere[4];
    float    bmin[3], bmax[3];
};
struct MshSub    { unsigned firstIndex, indexCount; };
struct MshVertex { float x, y, z; signed char nx, ny, nz, pad; float u, v; };

struct Mesh {
    MshHeader  h;
    MshSub*    subs;
    MshVertex* verts;
    unsigned short* indices;
    void*      blob;
};

static inline void meshReset(Mesh* m)
{
    if (!m) return;
    m->h.nverts = m->h.nsub = m->h.nindices = 0;
    m->subs = 0;
    m->verts = 0;
    m->indices = 0;
    m->blob = 0;
}

// Devuelve 1 si cargó bien. Rechaza cabeceras, tamaños, submallas e índices inválidos.
static inline int meshLoad(Mesh* m, const char* path)
{
    if (!m || !path) return 0;
    meshReset(m);

    FILE* f = fopen(path, "rb");
    if (!f) return 0;

    int ok = 0;
    long fileSize = 0;
    size_t maxSize = (size_t)-1;
    size_t sb = 0, vb = 0, ib = 0, payload = 0;
    void* blob = 0;
    MshSub* subs = 0;
    MshVertex* verts = 0;
    unsigned short* indices = 0;

    if (fseek(f, 0, SEEK_END) != 0) goto done;
    fileSize = ftell(f);
    if (fileSize < (long)sizeof(MshHeader)) goto done;
    if (fseek(f, 0, SEEK_SET) != 0) goto done;

    if (fread(&m->h, sizeof(MshHeader), 1, f) != 1) goto done;
    if (memcmp(m->h.magic, "MSH1", 4) != 0) goto done;

    // Evitar multiplicaciones y sumas desbordadas antes de malloc().
    if (!m->h.nverts || !m->h.nsub || !m->h.nindices) goto done;
    if (m->h.nindices % 3 != 0) goto done;
    if ((size_t)m->h.nsub > maxSize / sizeof(MshSub)) goto done;
    if ((size_t)m->h.nverts > maxSize / sizeof(MshVertex)) goto done;
    if ((size_t)m->h.nindices > (maxSize - 3) / sizeof(unsigned short)) goto done;

    sb = (size_t)m->h.nsub * sizeof(MshSub);
    vb = (size_t)m->h.nverts * sizeof(MshVertex);
    ib = ((size_t)m->h.nindices * sizeof(unsigned short) + 3) & ~(size_t)3;
    if (sb > maxSize - vb) goto done;
    payload = sb + vb;
    if (payload > maxSize - ib) goto done;
    payload += ib;

    // El formato .msh no contiene datos extra: tamaño exacto esperado.
    if (payload > (size_t)fileSize - sizeof(MshHeader)) goto done;
    if (payload != (size_t)fileSize - sizeof(MshHeader)) goto done;

    blob = malloc(payload);
    if (!blob) goto done;
    if (fread(blob, 1, payload, f) != payload) goto done;

    subs = (MshSub*)blob;
    verts = (MshVertex*)((char*)blob + sb);
    indices = (unsigned short*)((char*)blob + sb + vb);

    // Cada submalla debe apuntar dentro del array y contener triángulos completos.
    for (unsigned s = 0; s < m->h.nsub; s++) {
        unsigned first = subs[s].firstIndex;
        unsigned count = subs[s].indexCount;
        if (count % 3 != 0 || first > m->h.nindices || count > m->h.nindices - first)
            goto done;
    }
    // Evitar que una malla corrupta acceda a memoria fuera de sus vértices al renderizar.
    for (unsigned i = 0; i < m->h.nindices; i++)
        if (indices[i] >= m->h.nverts) goto done;

    m->subs = subs;
    m->verts = verts;
    m->indices = indices;
    m->blob = blob;
    blob = 0;
    ok = 1;

done:
    free(blob);
    fclose(f);
    if (!ok) meshReset(m);
    return ok;
}

static inline void meshFree(Mesh* m)
{
    if (!m) return;
    free(m->blob);
    meshReset(m);
}

#endif
