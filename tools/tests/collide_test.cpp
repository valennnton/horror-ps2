#include <stdio.h>
#include <math.h>
#include "level2_ps2.h"
#include "collide.h"
struct B { int kind; float pos[3], rot[4], half[3]; };
int main()
{
    // 1) caja simple en el origen (semiejes 1) - jugador pegado por +X
    B b = { 0, {0,0,0}, {0,0,0,1}, {1,1,1} };
    float p[3] = { 1.2f, 0, 0 };
    collideMove(p, 0.4f, -0.9f, 0.9f, 0.5f, &b, 1);
    printf("caja simple: x=%.3f (esperado 1.400)\n", p[0]);
    // 2) caja rotada 45 grados en Y: punto sobre su diagonal
    float a = 3.14159265f / 4; B r = { 0, {0,0,0}, {0, sinf(a/2), 0, cosf(a/2)}, {1,1,1} };
    float q[3] = { 1.5f, 0, 0 };
    collideMove(q, 0.4f, -0.9f, 0.9f, 0.5f, &r, 1);
    printf("caja rotada: distancia al centro %.3f (esperado >= %.3f, la mitad de la diagonal es 1.414)\n", sqrtf(q[0]*q[0]+q[2]*q[2]), 1.414f + 0.0f);
    // 3) caminata de prueba en el nivel real: 8 direcciones x 600 pasos desde el spawn; nunca debe quedar atravesando una caja
    float spawn[3] = {0,0,0};
    for (int i = 0; i < LEVEL2_ENTITY_COUNT; i++) if (level2_entities[i].type == ENT_PLAYER_SPAWN) for (int k=0;k<3;k++) spawn[k]=level2_entities[i].pos[k];
    int bad = 0; float maxMove = 0;
    for (int h = 0; h < 8; h++) {
        float pos[3] = { spawn[0], spawn[1], spawn[2] }, ang = h * 0.785398f;
        for (int s = 0; s < 600; s++) {
            pos[0] += sinf(ang) * 3.0f / 60; pos[2] += cosf(ang) * 3.0f / 60;
            collideMove(pos, 0.4f, pos[1]-0.9f, pos[1]+0.9f, 0.5f, level2_colliders, LEVEL2_COLLIDER_COUNT);
        }
        float d = hypotf(pos[0]-spawn[0], pos[2]-spawn[2]); if (d > maxMove) maxMove = d;
        // comprobación independiente: ¿queda dentro de alguna caja (con margen 0.3)?
        float before[3] = { pos[0], pos[1], pos[2] };
        collideMove(pos, 0.3f, pos[1]-0.9f, pos[1]+0.9f, 0.5f, level2_colliders, LEVEL2_COLLIDER_COUNT);
        if (fabsf(pos[0]-before[0]) + fabsf(pos[2]-before[2]) > 0.05f) bad++;
    }
    printf("caminata: %d/8 direcciones terminaron atravesando una caja; mayor distancia recorrida %.1f m de 30 posibles\n", bad, maxMove);
    return 0;
}
