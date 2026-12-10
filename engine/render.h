// render.h - Pipeline 3D por software (independiente de la plataforma).
// Transforma las mallas a espacio de vista, recorta contra el plano cercano, proyecta a pantalla,
// aplica niebla por distancia y entrega cada triángulo a un "backend" (gsKit en PS2, rasterizador en PC).
//
// Convención Unity: Y arriba, mano izquierda, la cámara mira hacia +Z de vista.
#ifndef RENDER_H
#define RENDER_H

#include <math.h>
#include <stdlib.h>
#include "mesh.h"

struct RCamera {
    float pos[3], right[3], up[3], fwd[3];
    float fx, fy;            // distancia focal en píxeles
    float cx, cy;            // centro de pantalla
    int   width, height;
    float nearZ;
    float fogStart, fogEnd;  // la niebla oscurece hasta negro entre estas distancias (disimula el corte)
    int   cullMode;          // 0 = dibuja ambas caras, 1 / -1 = descarta una orientación en pantalla
    float maxEdgePx;         // >0: parte los triángulos con aristas más largas (la GS de PS2 no corrige perspectiva en la textura). 0 = no partir
};

struct SVert { float x, y, z, u, v; };   // x,y = píxeles; z = profundidad de vista (metros)

// ctx = datos del backend; tex = índice de textura (-1 = ninguna); shade = 0..1 (niebla)
typedef void (*TriFunc)(void* ctx, int tex, const SVert* a, const SVert* b, const SVert* c, float shade);

static inline void camSet(RCamera* c, const float pos[3], float yaw, float pitch, float fovYDeg, int w, int h)
{
    const float cp = cosf(pitch), sp = sinf(pitch), cy = cosf(yaw), sy = sinf(yaw);
    c->pos[0] = pos[0]; c->pos[1] = pos[1]; c->pos[2] = pos[2];
    c->fwd[0] = sy * cp;  c->fwd[1] = sp;  c->fwd[2] = cy * cp;
    c->right[0] = cy;     c->right[1] = 0; c->right[2] = -sy;
    c->up[0] = -sy * sp;  c->up[1] = cp;   c->up[2] = -cy * sp;
    c->width = w; c->height = h; c->cx = w * 0.5f; c->cy = h * 0.5f;
    c->fy = c->cy / tanf(fovYDeg * 0.5f * 3.14159265f / 180.0f);
    c->fx = c->fy;
    c->nearZ = 0.3f; c->fogStart = 25.0f; c->fogEnd = 45.0f; c->cullMode = 0; c->maxEdgePx = 0.0f;
}

static float* g_rscratch = 0;
static unsigned g_rscratchCap = 0;


// Proyecta un triángulo ya recortado (z >= nearZ), lo parte si es muy grande en pantalla,
// aplica niebla / descarte de caras y lo entrega al backend. P = {x,y,z de vista, u, v}.
static inline int rSubmit(const RCamera* c, int tx, const float* A, const float* B, const float* D,
                          TriFunc tri, void* ctx, int depth)
{
    const float* P[3] = { A, B, D };
    SVert S[3];
    for (int k = 0; k < 3; k++) {
        const float iz = 1.0f / P[k][2];
        S[k].x = c->cx + P[k][0] * iz * c->fx;
        S[k].y = c->cy - P[k][1] * iz * c->fy;
        S[k].z = P[k][2]; S[k].u = P[k][3]; S[k].v = P[k][4];
    }
    const float minx = fminf(S[0].x, fminf(S[1].x, S[2].x)), maxx = fmaxf(S[0].x, fmaxf(S[1].x, S[2].x));
    const float miny = fminf(S[0].y, fminf(S[1].y, S[2].y)), maxy = fmaxf(S[0].y, fmaxf(S[1].y, S[2].y));
    if (maxx < 0 || maxy < 0 || minx > c->width || miny > c->height) return 0;      // fuera de pantalla

    if (c->maxEdgePx > 0 && depth < 4 && (maxx - minx > c->maxEdgePx || maxy - miny > c->maxEdgePx)) {
        float M[3][5];                                    // puntos medios en espacio de vista (exacto en perspectiva)
        for (int q = 0; q < 5; q++) { M[0][q] = (A[q]+B[q])*0.5f; M[1][q] = (B[q]+D[q])*0.5f; M[2][q] = (D[q]+A[q])*0.5f; }
        return rSubmit(c, tx, A, M[0], M[2], tri, ctx, depth+1) + rSubmit(c, tx, M[0], B, M[1], tri, ctx, depth+1)
             + rSubmit(c, tx, M[2], M[1], D, tri, ctx, depth+1) + rSubmit(c, tx, M[0], M[1], M[2], tri, ctx, depth+1);
    }
    if (c->cullMode) {
        const float area = (S[1].x-S[0].x)*(S[2].y-S[0].y) - (S[2].x-S[0].x)*(S[1].y-S[0].y);
        if ((c->cullMode > 0) ? (area < 0) : (area > 0)) return 0;
    }
    float zmin = S[0].z; if (S[1].z < zmin) zmin = S[1].z; if (S[2].z < zmin) zmin = S[2].z;
    float shade = 1.0f;
    if (zmin > c->fogStart) shade = 1.0f - (zmin - c->fogStart) / (c->fogEnd - c->fogStart);
    if (shade <= 0.03f) return 0;
    tri(ctx, tx, &S[0], &S[1], &S[2], shade);
    return 1;
}

// Dibuja una instancia (malla + transform de Unity). Devuelve la cantidad de triángulos enviados.
static inline int renderInstance(const Mesh* m, const short tex[3], const float uv[3][4], const float pos[3], const float rot[4],
                                 const float scale[3], const RCamera* c, TriFunc tri, void* ctx)
{
    // Evita continuar si una malla inválida o una falta de memoria impide
    // reservar el búfer temporal de transformación.
    if (!m || !m->verts || !m->indices || !m->subs || !m->h.nverts) return 0;
    if (g_rscratchCap < m->h.nverts) {
        const unsigned extra = 1024;
        if (m->h.nverts > 0xFFFFFFFFu - extra) return 0;
        const unsigned newCap = m->h.nverts + extra;
        if (newCap > 0xFFFFFFFFu / (5u * (unsigned)sizeof(float))) return 0;
        float* newScratch = (float*)realloc(g_rscratch, (size_t)newCap * 5u * sizeof(float));
        if (!newScratch) return 0;
        g_rscratch = newScratch;
        g_rscratchCap = newCap;
    }
    // Rotación del objeto (cuaternión de Unity) -> matriz R
    const float qx = rot[0], qy = rot[1], qz = rot[2], qw = rot[3];
    const float R[9] = {
        1 - 2*(qy*qy + qz*qz), 2*(qx*qy - qz*qw),     2*(qx*qz + qy*qw),
        2*(qx*qy + qz*qw),     1 - 2*(qx*qx + qz*qz), 2*(qy*qz - qx*qw),
        2*(qx*qz - qy*qw),     2*(qy*qz + qx*qw),     1 - 2*(qx*qx + qy*qy) };
    // A = Rvista * R  (filas de Rvista = right, up, fwd)
    const float* Rv[3] = { c->right, c->up, c->fwd };
    float A[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
        A[i*3+j] = Rv[i][0]*R[0*3+j] + Rv[i][1]*R[1*3+j] + Rv[i][2]*R[2*3+j];
    const float d0 = pos[0]-c->pos[0], d1 = pos[1]-c->pos[1], d2 = pos[2]-c->pos[2];
    float T[3];
    for (int i = 0; i < 3; i++) T[i] = Rv[i][0]*d0 + Rv[i][1]*d1 + Rv[i][2]*d2;

    for (unsigned i = 0; i < m->h.nverts; i++) {                 // vértices -> espacio de vista
        const MshVertex* v = &m->verts[i];
        const float x = v->x*scale[0], y = v->y*scale[1], z = v->z*scale[2];
        float* o = g_rscratch + i*5;
        o[0] = A[0]*x + A[1]*y + A[2]*z + T[0];
        o[1] = A[3]*x + A[4]*y + A[5]*z + T[1];
        o[2] = A[6]*x + A[7]*y + A[8]*z + T[2];
        o[3] = v->u; o[4] = v->v;
    }

    int sent = 0;
    for (unsigned s = 0; s < m->h.nsub; s++) {
        const int tx = (s < 3) ? tex[s] : -1;
        const float* st = uv ? uv[s < 3 ? s : 0] : 0;               // escala/offset de UV del material
        const unsigned short* ix = m->indices + m->subs[s].firstIndex;
        for (unsigned t = 0; t + 2 < m->subs[s].indexCount; t += 3) {
            float P[4][5]; int n = 3;
            for (int k = 0; k < 3; k++) {
                const float* p = g_rscratch + ix[t+k]*5;
                P[k][0] = p[0]; P[k][1] = p[1]; P[k][2] = p[2];
                P[k][3] = st ? p[3]*st[0] + st[2] : p[3];
                P[k][4] = st ? p[4]*st[1] + st[3] : p[4];
            }
            if (P[0][2] < c->nearZ || P[1][2] < c->nearZ || P[2][2] < c->nearZ) {     // recorte plano cercano
                if (P[0][2] < c->nearZ && P[1][2] < c->nearZ && P[2][2] < c->nearZ) continue;
                float Q[4][5]; int qn = 0;
                for (int k = 0; k < 3; k++) {
                    const float* a = P[k]; const float* b = P[(k+1)%3];
                    const bool ina = a[2] >= c->nearZ, inb = b[2] >= c->nearZ;
                    if (ina) { for (int q = 0; q < 5; q++) Q[qn][q] = a[q]; qn++; }
                    if (ina != inb) {
                        const float f = (c->nearZ - a[2]) / (b[2] - a[2]);
                        for (int q = 0; q < 5; q++) Q[qn][q] = a[q] + (b[q]-a[q]) * f;
                        qn++;
                    }
                }
                for (int k = 0; k < qn; k++) for (int q = 0; q < 5; q++) P[k][q] = Q[k][q];
                n = qn;
            }
            for (int k = 1; k + 1 < n; k++) sent += rSubmit(c, tx, P[0], P[k], P[k+1], tri, ctx, 0);
        }
    }
    return sent;
}

#endif
