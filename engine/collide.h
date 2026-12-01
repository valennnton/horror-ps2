// collide.h - Colisión del jugador contra las cajas exportadas del nivel (cajas con CUALQUIER rotación).
// El jugador se aproxima con 2 esferas (altura de rodillas y de cabeza) y solo se empuja en el plano XZ.
// Sin gravedad: el jugador camina sobre un plano a altura fija.
#ifndef COLLIDE_H
#define COLLIDE_H
#include <math.h>

// Empuja la posición p fuera de una caja orientada. T: int kind; float pos[3], rot[4], half[3].
// kind 0 = caja sólida (las demás clases no bloquean).
template <class T>
void collideMove(float p[3], float radius, float feetY, float headY, float stepHeight, const T* cols, int n)
{
    const float sampleY[2] = { feetY + stepHeight + radius * 0.5f, headY - radius };   // rodillas y cabeza
    for (int pass = 0; pass < 3; pass++)
    for (int i = 0; i < n; i++)
    {
        const T& b = cols[i];
        if (b.kind != 0) continue;
        const float qx = b.rot[0], qy = b.rot[1], qz = b.rot[2], qw = b.rot[3];
        const float R[9] = { 1-2*(qy*qy+qz*qz), 2*(qx*qy-qz*qw),   2*(qx*qz+qy*qw),
                             2*(qx*qy+qz*qw),   1-2*(qx*qx+qz*qz), 2*(qy*qz-qx*qw),
                             2*(qx*qz-qy*qw),   2*(qy*qz+qx*qw),   1-2*(qx*qx+qy*qy) };
        for (int s = 0; s < 2; s++)
        {
            const float d0 = p[0]-b.pos[0], d1 = sampleY[s]-b.pos[1], d2 = p[2]-b.pos[2];
            const float l[3] = { R[0]*d0 + R[3]*d1 + R[6]*d2,        // punto en el espacio local de la caja: R^T * d
                                 R[1]*d0 + R[4]*d1 + R[7]*d2,
                                 R[2]*d0 + R[5]*d1 + R[8]*d2 };
            float diff[3]; float dd = 0;
            for (int k = 0; k < 3; k++) {
                const float c = fmaxf(-b.half[k], fminf(b.half[k], l[k]));
                diff[k] = l[k] - c; dd += diff[k] * diff[k];
            }
            if (dd >= radius * radius) continue;
            float nl[3], pen;
            if (dd > 1e-8f) {                                         // fuera de la caja, tocándola
                const float d = sqrtf(dd);
                for (int k = 0; k < 3; k++) nl[k] = diff[k] / d;
                pen = radius - d;
            } else {                                                  // el centro quedó dentro: salir por la cara más cercana
                int best = 0; float bp = 1e9f;
                for (int k = 0; k < 3; k++) { const float o = b.half[k] - fabsf(l[k]); if (o < bp) { bp = o; best = k; } }
                nl[0] = nl[1] = nl[2] = 0; nl[best] = l[best] >= 0 ? 1.0f : -1.0f;
                pen = bp + radius;
            }
            // normal en el mundo: R * nl; solo importa la parte horizontal
            const float nx = R[0]*nl[0] + R[1]*nl[1] + R[2]*nl[2];
            const float nz = R[6]*nl[0] + R[7]*nl[1] + R[8]*nl[2];
            const float h = sqrtf(nx*nx + nz*nz);
            if (h < 0.3f) continue;                                   // golpe desde arriba/abajo (piso, techo): no empujar de costado
            p[0] += nx / h * pen;
            p[2] += nz / h * pen;
        }
    }
}
#endif
