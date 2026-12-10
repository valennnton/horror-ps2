// skin.h - Cargador y skinning esquelético por software para archivos .skm.
// Formato SKM1 little-endian; matrices 3x4 combinadas por cuadro.
#ifndef SKIN_H
#define SKIN_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "mesh.h"

struct SkmHeader {
    char magic[4];
    unsigned nverts, nsub, nindices, nbones, nframes;
    float fps, duration;
    unsigned loop;
};
struct SkmVertex {
    float x, y, z, u, v;
    unsigned char bi[4], bw[4];
};
struct SkinMesh {
    SkmHeader h;
    MshSub* subs;
    SkmVertex* verts;
    unsigned short* indices;
    const float* mats;
    void* blob;
    MshVertex* out;
    float* poseMats;
    Mesh view;
};

static inline void skinFree(SkinMesh* s)
{
    if (!s) return;
    free(s->blob);
    free(s->out);
    free(s->poseMats);
    memset(s, 0, sizeof(*s));
}

static inline int skinMulSize(size_t a, size_t b, size_t* out)
{
    if (a && b > ((size_t)-1) / a) return 0;
    *out = a * b;
    return 1;
}

static inline int skinLoad(SkinMesh* s, const char* path)
{
    if (!s || !path) return 0;
    memset(s, 0, sizeof(*s));

    FILE* f = fopen(path, "rb");
    if (!f) return 0;

    int ok = 0;
    long fileSize = 0;
    size_t sb = 0, vb = 0, rawIb = 0, ib = 0, mb = 0, total = 0, tmp = 0;
    if (fseek(f, 0, SEEK_END) != 0) goto done;
    fileSize = ftell(f);
    if (fileSize < (long)sizeof(SkmHeader) || fseek(f, 0, SEEK_SET) != 0) goto done;
    if (fread(&s->h, sizeof(SkmHeader), 1, f) != 1) goto done;
    if (memcmp(s->h.magic, "SKM1", 4) != 0) goto done;

    // Límites defensivos: índices de 16 bits y huesos referenciados con un byte.
    if (!s->h.nverts || s->h.nverts > 65535 || !s->h.nsub || s->h.nsub > 64 ||
        !s->h.nindices || s->h.nindices > 1000000 || s->h.nindices % 3 ||
        !s->h.nbones || s->h.nbones > 255 || !s->h.nframes || s->h.nframes > 600 ||
        !(s->h.fps > 0.0f) || !isfinite(s->h.fps) || s->h.fps > 120.0f ||
        !isfinite(s->h.duration) || s->h.duration < 0.0f || s->h.duration > 1200.0f ||
        s->h.loop > 1) goto done;
    if (!skinMulSize(s->h.nsub, sizeof(MshSub), &sb) ||
        !skinMulSize(s->h.nverts, sizeof(SkmVertex), &vb) ||
        !skinMulSize(s->h.nindices, sizeof(unsigned short), &rawIb) ||
        !skinMulSize((size_t)s->h.nframes, (size_t)s->h.nbones, &tmp) ||
        !skinMulSize(tmp, 12 * sizeof(float), &mb)) goto done;
    if (rawIb > ((size_t)-1) - 3) goto done;
    ib = (rawIb + 3) & ~(size_t)3;
    if (sb > ((size_t)-1) - vb) goto done;
    total = sb + vb;
    if (total > ((size_t)-1) - ib) goto done;
    total += ib;
    if (total > ((size_t)-1) - mb) goto done;
    total += mb;
    // El tamaño debe coincidir exactamente con el formato SKM1: evita aceptar
    // archivos truncados o datos sobrantes que oculten una exportación corrupta.
    if (total > (size_t)-1 - sizeof(SkmHeader) ||
        (size_t)fileSize != sizeof(SkmHeader) + total) goto done;

    s->blob = malloc(total);
    s->out = (MshVertex*)malloc((size_t)s->h.nverts * sizeof(MshVertex));
    s->poseMats = (float*)malloc((size_t)s->h.nbones * 12 * sizeof(float));
    if (!s->blob || !s->out || !s->poseMats) goto done;
    if (fread(s->blob, 1, total, f) != total) goto done;

    s->subs = (MshSub*)s->blob;
    s->verts = (SkmVertex*)((char*)s->blob + sb);
    s->indices = (unsigned short*)((char*)s->blob + sb + vb);
    s->mats = (const float*)((char*)s->blob + sb + vb + ib);

    for (unsigned i = 0; i < s->h.nsub; ++i) {
        const unsigned first = s->subs[i].firstIndex;
        const unsigned count = s->subs[i].indexCount;
        if (first > s->h.nindices || count > s->h.nindices - first || count % 3) goto done;
    }
    for (unsigned i = 0; i < s->h.nindices; ++i)
        if (s->indices[i] >= s->h.nverts) goto done;
    for (size_t i = 0; i < (size_t)s->h.nframes * s->h.nbones * 12; ++i)
        if (!isfinite(s->mats[i])) goto done;
    for (unsigned i = 0; i < s->h.nverts; ++i) {
        if (!isfinite(s->verts[i].x) || !isfinite(s->verts[i].y) ||
            !isfinite(s->verts[i].z) || !isfinite(s->verts[i].u) ||
            !isfinite(s->verts[i].v)) goto done;
        unsigned sum = 0;
        for (int k = 0; k < 4; ++k) {
            sum += s->verts[i].bw[k];
            if (s->verts[i].bw[k] && s->verts[i].bi[k] >= s->h.nbones) goto done;
        }
        if (!sum) goto done;
    }

    memset(&s->view, 0, sizeof(Mesh));
    memcpy(s->view.h.magic, "MSH1", 4);
    s->view.h.nverts = s->h.nverts;
    s->view.h.nsub = s->h.nsub;
    s->view.h.nindices = s->h.nindices;
    s->view.subs = s->subs;
    s->view.verts = s->out;
    s->view.indices = s->indices;
    s->view.blob = 0;
    ok = 1;

done:
    fclose(f);
    if (!ok) skinFree(s);
    return ok;
}

static inline unsigned skinFrame(const SkinMesh* s, float t)
{
    if (!s || !s->h.nframes || s->h.nframes <= 1) return 0;
    if (t < 0.0f) t = 0.0f;
    unsigned frame = (unsigned)(t * s->h.fps);
    return s->h.loop ? frame % s->h.nframes :
           (frame >= s->h.nframes ? s->h.nframes - 1 : frame);
}

// Actualiza vértices en espacio mundo. W es una matriz 3x4 por filas.
static inline const Mesh* skinPose(SkinMesh* s, float t, const float W[12])
{
    if (!s || !s->blob || !s->out || !W || !s->h.nframes || !s->h.nbones) return 0;

    // Interpolar entre cuadros para evitar animaciones a saltos. En clips en loop,
    // el último cuadro interpola con el primero; en clips no-loop se congela al final.
    if (t < 0.0f) t = 0.0f;
    float framePos = t * s->h.fps;
    unsigned f0 = (unsigned)framePos;
    float blend = framePos - (float)f0;
    unsigned f1;
    if (s->h.loop) {
        f0 %= s->h.nframes;
        f1 = (f0 + 1) % s->h.nframes;
    } else {
        if (f0 >= s->h.nframes - 1) {
            f0 = s->h.nframes - 1;
            f1 = f0;
            blend = 0.0f;
        } else f1 = f0 + 1;
    }
    const float* M0 = s->mats + (size_t)f0 * s->h.nbones * 12;
    const float* M1 = s->mats + (size_t)f1 * s->h.nbones * 12;
    // Interpolar por hueso una sola vez, no por cada influencia de cada vértice.
    for (unsigned bone = 0; bone < s->h.nbones; ++bone) {
        float* dst = s->poseMats + (size_t)bone * 12;
        const float* a = M0 + (size_t)bone * 12;
        const float* b = M1 + (size_t)bone * 12;
        for (int q = 0; q < 12; ++q) dst[q] = a[q] + (b[q] - a[q]) * blend;
    }
    for (unsigned i = 0; i < s->h.nverts; ++i) {
        const SkmVertex& v = s->verts[i];
        float px = 0.0f, py = 0.0f, pz = 0.0f, weightSum = 0.0f;
        for (int k = 0; k < 4; ++k) {
            if (!v.bw[k]) continue;
            const float w = v.bw[k] * (1.0f / 255.0f);
            const float* m = s->poseMats + (size_t)v.bi[k] * 12;
            px += w * (m[0]*v.x + m[1]*v.y + m[2]*v.z + m[3]);
            py += w * (m[4]*v.x + m[5]*v.y + m[6]*v.z + m[7]);
            pz += w * (m[8]*v.x + m[9]*v.y + m[10]*v.z + m[11]);
            weightSum += w;
        }
        if (weightSum > 0.0f && weightSum != 1.0f) {
            px /= weightSum; py /= weightSum; pz /= weightSum;
        }
        MshVertex& o = s->out[i];
        o.x = W[0]*px + W[1]*py + W[2]*pz + W[3];
        o.y = W[4]*px + W[5]*py + W[6]*pz + W[7];
        o.z = W[8]*px + W[9]*py + W[10]*pz + W[11];
        o.nx = o.ny = o.nz = 0;
        o.pad = 0;
        o.u = v.u; o.v = v.v;
    }
    return &s->view;
}

#endif
