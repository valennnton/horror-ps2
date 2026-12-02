// gfx_ps2.h - Backend de render para PS2 con gsKit (SIN PROBAR en hardware: ajustá según tu versión de gsKit).
//   - Video 640x448 NTSC, color 16 bits + Z 16 bits (deja ~2 MB de VRAM libres para texturas).
//   - Texturas PNG de 8 bits con paleta (salida de convert_textures.py).
#ifndef GFX_PS2_H
#define GFX_PS2_H

#include <stdio.h>
#include <cstdio>
#include <math.h>
#include <gsKit.h>
#include <gsToolkit.h>  // gsKit_texture_png()
#include <dmaKit.h>
#include "render.h"

struct Gfx {
    GSGLOBAL*  gs;
    GSTEXTURE* tex;
    int        ntex;
    float      brightness;      // 1 normal .. 0 oscuridad total (evento BACK_DARK)
};

static inline void gfxInit(Gfx* g)
{
    g->gs = gsKit_init_global();
    g->gs->PSM  = GS_PSM_CT16;            // 16 bits: ahorra VRAM para las texturas
    g->gs->PSMZ = GS_PSMZ_16S;
    g->gs->ZBuffering      = GS_SETTING_ON;
    g->gs->DoubleBuffering = GS_SETTING_ON;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(g->gs);
    gsKit_mode_switch(g->gs, GS_ONESHOT);
    gsKit_set_test(g->gs, GS_ZTEST_ON);
    gsKit_set_clamp(g->gs, GS_CMODE_REPEAT);   // las texturas se repiten (UV fuera de 0..1)
    g->tex = 0; g->ntex = 0; g->brightness = 1.0f;
}

// Carga y sube a VRAM todos los PNG. files[i] es relativo a root (p. ej. "host:ps2_level/").
static inline int gfxLoadTextures(Gfx* g, const char* root, const char* const* files, int n)
{
    g->tex = (GSTEXTURE*)calloc(n, sizeof(GSTEXTURE)); g->ntex = n;
    int ok = 0; char path[256];
    for (int i = 0; i < n; i++) {
        snprintf(path, sizeof path, "%s%s", root, files[i]);
        if (gsKit_texture_png(g->gs, &g->tex[i], path) < 0) { g->tex[i].Width = 0; continue; }
        g->tex[i].Filter = GS_FILTER_NEAREST;
        gsKit_texture_upload(g->gs, &g->tex[i]); ok++;
    }
    return ok;
}

static inline void gfxBegin(Gfx* g)
{
    gsKit_clear(g->gs, GS_SETREG_RGBAQ(0x04, 0x04, 0x0C, 0x00, 0x00));
}
static inline void gfxEnd(Gfx* g)
{
    gsKit_queue_exec(g->gs);
    gsKit_sync_flip(g->gs);
}

// Callback para render.h: dibuja un triángulo ya proyectado.
static inline void gfxTri(void* ctx, int tex, const SVert* a, const SVert* b, const SVert* c, float shade)
{
    Gfx* g = (Gfx*)ctx;
    const float ZMAX = 65535.0f, NEARZ = 0.3f;
    int iz[3]; const SVert* v[3] = { a, b, c };
    for (int k = 0; k < 3; k++) {                                // en la GS mayor Z = más cerca; 1/z es lineal en pantalla
        float z = ZMAX * (NEARZ / v[k]->z); if (z < 1) z = 1; if (z > ZMAX) z = ZMAX; iz[k] = (int)z;
    }
    const u8 lum = (u8)(0x80 * shade * g->brightness);
    const u64 col = GS_SETREG_RGBAQ(lum, lum, lum, 0x80, 0x00);
    if (tex < 0 || tex >= g->ntex || g->tex[tex].Width == 0) {         // sin textura: color plano rojizo (marcador de enemigo)
        const u64 flat = GS_SETREG_RGBAQ(lum, lum / 5, lum / 5, 0x80, 0x00);
        gsKit_prim_triangle_3d(g->gs, a->x, a->y, iz[0], b->x, b->y, iz[1], c->x, c->y, iz[2], flat);
        return;
    }
    GSTEXTURE* t = &g->tex[tex];
    // La GS guarda UV con poca precisión: se resta la parte entera para que los valores queden chicos
    // (con REPEAT el resultado visual es idéntico).
    const float ou = floorf(fminf(a->u, fminf(b->u, c->u))), ov = floorf(fminf(a->v, fminf(b->v, c->v)));
    gsKit_prim_triangle_texture_3d(g->gs, t,
        a->x, a->y, iz[0], (a->u - ou) * t->Width, (a->v - ov) * t->Height,
        b->x, b->y, iz[1], (b->u - ou) * t->Width, (b->v - ov) * t->Height,
        c->x, c->y, iz[2], (c->u - ou) * t->Width, (c->v - ov) * t->Height, col);
}

#endif
