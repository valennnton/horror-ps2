// cull.h - Distancia de dibujado + frustum + presupuesto de triángulos (header-only, sin STL).
//
// Idea: en vez de una distancia fija, se dibuja lo MÁS CERCANO primero hasta agotar un
// presupuesto de triángulos por frame. Así en pasillos (poca geometría) ves más lejos y en
// habitaciones llenas de muebles la distancia baja sola, y los FPS se mantienen estables.
//
// Uso (por frame):
//   CullSettings cs = cullDefaults();
//   CullItem vis[1024];
//   int n = cullVisible(level2_meshinst, LEVEL2_MESHINST_COUNT, camPos, camFwd, cs, vis, 1024, &tris);
//   for (i = 0; i < n; i++) drawInstance(level2_meshinst[vis[i].index]);
#ifndef CULL_H
#define CULL_H

#include <math.h>
#include <stdlib.h>

struct CullSettings {
    float drawDistance;   // distancia máxima en metros
    float smallRadius;    // objetos con radio menor a esto se consideran "pequeños"
    float smallFactor;    // los pequeños se dibujan solo hasta drawDistance * smallFactor
    float halfFov;        // medio FOV horizontal en radianes, con un poco de margen
    int   triBudget;      // máximo de triángulos por frame (0 = sin límite)
};

struct CullItem { int index; float dist; };

static inline CullSettings cullDefaults()
{
    CullSettings s;
    s.drawDistance = 25.0f;
    s.smallRadius  = 1.0f;
    s.smallFactor  = 0.5f;
    s.halfFov      = 0.70f;      // ~40 grados: FOV vertical 60 en pantalla 4:3 + margen
    s.triBudget    = 15000;   // punto de partida seguro; subilo mientras los FPS aguanten
    return s;
}

static inline int cullCompare(const void* a, const void* b)
{
    float d = ((const CullItem*)a)->dist - ((const CullItem*)b)->dist;
    return d < 0 ? -1 : (d > 0 ? 1 : 0);
}

// T debe tener: float center[3]; float radius; unsigned short tris;  (LevelMeshInst lo cumple)
template <class T>
int cullVisible(const T* inst, int count, const float cam[3], const float fwd[3],
                const CullSettings& s, CullItem* out, int outMax, int* trisOut)
{
    int n = 0;
    for (int i = 0; i < count && n < outMax; i++)
    {
        // Las instancias ocultas llegan con tris == 0: no deben entrar al ordenamiento
        // ni ocupar espacio del listado visible.
        if (inst[i].tris == 0) continue;

        const float vx = inst[i].center[0] - cam[0];
        const float vy = inst[i].center[1] - cam[1];
        const float vz = inst[i].center[2] - cam[2];
        const float r  = inst[i].radius;
        const float R  = (r < s.smallRadius) ? s.drawDistance * s.smallFactor : s.drawDistance;
        const float d2 = vx*vx + vy*vy + vz*vz;

        if (d2 > (R + r) * (R + r)) continue;                 // 1) demasiado lejos

        if (d2 > r * r)                                       // 2) fuera del cono de visión
        {
            const float d    = sqrtf(d2);
            const float cosA = (vx*fwd[0] + vy*fwd[1] + vz*fwd[2]) / d;
            const float lim  = s.halfFov + asinf(r / d > 1.0f ? 1.0f : r / d);
            if (lim < 3.14159f && cosA < cosf(lim)) continue;
        }
        out[n].index = i;
        // prioridad = distancia a la SUPERFICIE de la esfera (no al centro): las paredes y pisos son enormes,
        // con el centro lejos aunque los tengas pegados, y no pueden quedar fuera del presupuesto.
        const float dc = sqrtf(d2) - r;
        out[n].dist  = dc > 0.0f ? dc : 0.0f;
        n++;
    }

    qsort(out, n, sizeof(CullItem), cullCompare);             // más cercanos primero

    int tris = 0, keep = n;
    if (s.triBudget > 0)                                      // 3) presupuesto de triángulos
    {
        keep = 0;
        for (int i = 0; i < n; i++)
        {
            if (tris + inst[out[i].index].tris > s.triBudget && keep > 0) break;
            tris += inst[out[i].index].tris;
            keep++;
        }
    }
    else for (int i = 0; i < n; i++) tris += inst[out[i].index].tris;

    if (trisOut) *trisOut = tris;
    return keep;
}

#endif
