// preview.cpp - Vista previa en el PC: usa el MISMO cull.h / mesh.h / render.h que la PS2,
// pero con un rasterizador por software que escribe una imagen. Sirve para comprobar que los
// datos convertidos (posiciones, mallas, texturas, UV) están bien antes de probar en la consola.
//   g++ -O2 -I.. -Iengine tools/preview.cpp -o preview
//   python3 tools/make_preview_textures.py  (genera preview_tex.bin)
//   ./preview x y z yaw pitch salida.ppm [cullMode]
#include <stdio.h>
#include <string.h>
#include "level2_ps2.h"
#include "cull.h"
#include "render.h"

static const int W = 640, H = 448;                       // resolución NTSC de la PS2
struct Tex { int w, h; unsigned char* px; };
static Tex g_tex[256]; static int g_ntex = 0;
static float g_zb[W * H]; static unsigned char g_img[W * H * 3];

static void raster(void*, int tex, const SVert* a, const SVert* b, const SVert* c, float shade)
{
    const float area = (b->x-a->x)*(c->y-a->y) - (c->x-a->x)*(b->y-a->y);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)fmaxf(0, floorf(fminf(a->x, fminf(b->x, c->x)))), x1 = (int)fminf(W-1, ceilf(fmaxf(a->x, fmaxf(b->x, c->x))));
    int y0 = (int)fmaxf(0, floorf(fminf(a->y, fminf(b->y, c->y)))), y1 = (int)fminf(H-1, ceilf(fmaxf(a->y, fmaxf(b->y, c->y))));
    const float ia = 1.0f / a->z, ib = 1.0f / b->z, ic = 1.0f / c->z;
    const Tex* T = (tex >= 0 && tex < g_ntex) ? &g_tex[tex] : 0;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        const float px = x + 0.5f, py = y + 0.5f;
        float w0 = ((b->x-px)*(c->y-py) - (c->x-px)*(b->y-py)) / area;
        float w1 = ((c->x-px)*(a->y-py) - (a->x-px)*(c->y-py)) / area;
        float w2 = 1.0f - w0 - w1;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        const float iz = w0*ia + w1*ib + w2*ic;
        if (iz <= g_zb[y*W+x]) continue;
        float r = 0.55f, g = 0.55f, bl = 0.55f;
        if (T) {
            float u = (w0*a->u*ia + w1*b->u*ib + w2*c->u*ic) / iz, v = (w0*a->v*ia + w1*b->v*ib + w2*c->v*ic) / iz;
            u -= floorf(u); v -= floorf(v);
            const unsigned char* p = T->px + 4 * ((int)(v*T->h) % T->h * T->w + (int)(u*T->w) % T->w);
            if (p[3] < 128) continue;                         // recorte (hojas, rejas)
            r = p[0]/255.f; g = p[1]/255.f; bl = p[2]/255.f;
        }
        g_zb[y*W+x] = iz;
        unsigned char* o = &g_img[(y*W+x)*3];
        o[0] = (unsigned char)(r*shade*255); o[1] = (unsigned char)(g*shade*255); o[2] = (unsigned char)(bl*shade*255);
    }
}

int main(int argc, char** argv)
{
    if (argc < 7) { puts("uso: preview x y z yaw pitch salida.ppm [cullMode]"); return 1; }
    float pos[3] = { (float)atof(argv[1]), (float)atof(argv[2]), (float)atof(argv[3]) };
    float yaw = (float)atof(argv[4]), pitch = (float)atof(argv[5]);
    FILE* tf = fopen("/tmp/preview_tex.bin", "rb"); unsigned n; fread(&n, 4, 1, tf);
    for (unsigned i = 0; i < n; i++) { unsigned wh[2]; fread(wh, 8, 1, tf); g_tex[i].w = wh[0]; g_tex[i].h = wh[1];
        g_tex[i].px = (unsigned char*)malloc(wh[0]*wh[1]*4); fread(g_tex[i].px, 4, wh[0]*wh[1], tf); } g_ntex = n; fclose(tf);

    static Mesh meshes[LEVEL2_MESH_COUNT]; int bad = 0;
    for (int i = 0; i < LEVEL2_MESH_COUNT; i++) {
        char p[256]; snprintf(p, sizeof p, "/mnt/user-data/outputs/ps2_level/%s", level2_mesh_files[i]);
        if (!meshLoad(&meshes[i], p)) bad++;
    }
    for (int i = 0; i < W*H; i++) g_zb[i] = 0;
    for (int i = 0; i < W*H*3; i++) g_img[i] = (i % 3 == 2) ? 12 : 4;

    RCamera cam; camSet(&cam, pos, yaw, pitch, 60.0f, W, H);
    cam.cullMode = argc > 7 ? atoi(argv[7]) : 0;
    cam.maxEdgePx = argc > 8 ? (float)atof(argv[8]) : 0.0f;
    CullSettings cs = cullDefaults();
    if (argc > 9) cs.triBudget = atoi(argv[9]);
    cam.fogStart = cs.drawDistance * 0.55f; cam.fogEnd = cs.drawDistance * 1.05f;
    static CullItem vis[1024]; int tris = 0;
    int nvis = cullVisible(level2_meshinst, LEVEL2_MESHINST_COUNT, cam.pos, cam.fwd, cs, vis, 1024, &tris);
    int sent = 0;
    for (int i = nvis - 1; i >= 0; i--) {                                   // da igual el orden: hay z-buffer
        const LevelMeshInst& m = level2_meshinst[vis[i].index];
        short tx[3] = { m.tex[0], m.tex[1], m.tex[2] };
        sent += renderInstance(&meshes[m.mesh], tx, m.uv, m.pos, m.rot, m.scale, &cam, raster, 0);
    }
    printf("mallas sin cargar: %d | instancias visibles: %d | triángulos del culling: %d | triángulos enviados al rasterizador: %d\n", bad, nvis, tris, sent);
    FILE* o = fopen(argv[6], "wb"); fprintf(o, "P6\n%d %d\n255\n", W, H); fwrite(g_img, 1, W*H*3, o); fclose(o);
    return 0;
}
