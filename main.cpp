// main.cpp - Bucle principal del port a PS2 (PS2SDK + gsKit). SIN PROBAR en hardware.
//   Controles: stick izq = caminar | stick der = mirar | R1 = correr | Cuadrado = linterna
//              X = interactuar | Select = objetivos | Start = salir (o reiniciar al ganar/perder)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <gsKit.h>
#include <gsFontM.h>

#include "player.h"
#include "game.h"
#include "level2_ps2.h"          // generado por tools/unity_to_ps2.py
#include "engine/audio.h"
#include "cull.h"
#include "mesh.h"
#include "render.h"
#include "collide.h"
#include "gfx_ps2.h"

#ifndef GAME_ROOT
#define GAME_ROOT "host:"        // "mass:/ps2_level/" (USB), "mc0:/ps2_level/" (memory card), "cdrom0:\\"...
#endif
#ifndef AUDSRV_IRX_PATH
#define AUDSRV_IRX_PATH "host:audsrv.irx" // Copiar audsrv.irx al filesystem host de PCSX2/ps2client.
#endif

static const float EYE_HEIGHT    = 1.47f;    // altura de la cámara sobre el CharacterController (de la escena Unity)
static const float PLAYER_RADIUS = 0.40f;
static const float PLAYER_HALF_H = 0.90f;    // el transform de Unity está en el centro del controlador
static const float INITIAL_YAW   = -0.4325f; // orientación de "Main Camera" en la escena
static const int   SCREEN_W = 640, SCREEN_H = 448;
static const int   AUDIO_RATE = 22050;

static Mesh    g_meshes[LEVEL2_MESH_COUNT];
static PcmClip g_clips[LEVEL2_CLIP_COUNT];
static PcmClip g_walkFallback;
static Player  g_player;
static Game    g_game;
static float   g_pos[3], g_groundY;
struct CullInst { float center[3]; float radius; unsigned short tris; };
static CullInst g_cull[LEVEL2_MESHINST_COUNT];

static void diagScreen(Gfx* gfx, GSFONTM* font, const char* a, const char* b, const char* c, const char* d)
{
    gfxBegin(gfx);
    const u64 white = GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x00);
    gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 24.0f, 3, 0.75f, white, "DREAM FALLEN - DIAGNOSTICO");
    if (a) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 90.0f, 3, 0.65f, white, a);
    if (b) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 130.0f, 3, 0.65f, white, b);
    if (c) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 170.0f, 3, 0.65f, white, c);
    if (d) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 210.0f, 3, 0.65f, white, d);
    gfxEnd(gfx);
}

static void loadIopModules()
{
    SifInitRpc(0);
    SifLoadModule("rom0:SIO2MAN", 0, NULL);      // libpad
    SifLoadModule("rom0:PADMAN", 0, NULL);
    SifLoadModule("rom0:LIBSD", 0, NULL);        // audio
    SifLoadModule(AUDSRV_IRX_PATH, 0, NULL);
}

static PcmClip* clip(int idx) { return (idx >= 0 && idx < LEVEL2_CLIP_COUNT && g_clips[idx].frames) ? &g_clips[idx] : 0; }

// Prepara una partida nueva (también se usa para reiniciar tras ganar o perder).
static void startSession()
{
    audioClearSources();
    g_player = Player();
    g_player.Awake();
    g_player.walk = clip(LEVEL2_CLIP_WALK);
    g_player.run  = clip(LEVEL2_CLIP_RUN);
    if (!g_player.walk && g_player.run) { g_walkFallback = *g_player.run; g_player.walk = &g_walkFallback; }   // 'caminhar' estaba en un .resS que falta
    g_player.lastWords = g_player.voiceDeadWin = clip(LEVEL2_CLIP_LASTWORDS);
    g_player.audioFear = clip(LEVEL2_CLIP_FEAR);
    g_player.footsteps.SetClip(g_player.walk); g_player.footsteps.loop = true; g_player.footsteps.mute = true; g_player.footsteps.Play();
    g_player.otherSounds.SetClip(g_player.audioFear);
    audioRegister(&g_player.footsteps); audioRegister(&g_player.otherSounds); audioRegister(&g_player.music);
    g_player.Start();
    g_player.yaw = INITIAL_YAW;
    gameInit(&g_game, &g_player, g_clips, LEVEL2_CLIP_COUNT);

    for (int i = 0; i < LEVEL2_ENTITY_COUNT; i++)
        if (level2_entities[i].type == ENT_PLAYER_SPAWN) for (int k = 0; k < 3; k++) g_pos[k] = level2_entities[i].pos[k];
    g_groundY = g_pos[1];
}

int main()
{
    Gfx gfx; gfxInit(&gfx);
    GSFONTM* font = gsKit_init_fontm();
    gsKit_fontm_upload(gfx.gs, font);
    font->Spacing = 0.9f;
    diagScreen(&gfx, font, "Video GS: inicializado", "Cargando modulos IOP...", 0, 0);

    loadIopModules();
    diagScreen(&gfx, font, "Video GS: OK", "Modulos IOP: cargados (verificar)", "Preparando carga de archivos...", 0);

    // --- datos del nivel: mostrar en pantalla el archivo exacto antes de abrirlo ---
    int okTex = 0, okMesh = 0, okSnd = 0;
    unsigned int meshRamUsed = 0, audioRamUsed = 0;
    char line1[96], line2[96], line3[96], path[256], progress[96];
    gfx.tex = (GSTEXTURE*)calloc(LEVEL2_TEXTURE_COUNT, sizeof(GSTEXTURE));
    gfx.ntex = LEVEL2_TEXTURE_COUNT;
    // Estimación informativa de VRAM ocupada; gsKit administra y valida
    // las reservas reales teniendo en cuenta framebuffer y Z-buffer.
    unsigned int textureVramUsed = 0;
    for (int i = 0; i < LEVEL2_TEXTURE_COUNT; i++) {
        snprintf(path, sizeof path, "%s%s", GAME_ROOT, level2_texture_files[i]);
        snprintf(progress, sizeof progress, "TEXTURA %d/%d", i + 1, LEVEL2_TEXTURE_COUNT);
        // Prueba temporal: omitir SOLO la textura 27 para comprobar si
        // ese archivo provoca el bloqueo. Se conserva su entrada e indice
        // en el array; el PNG original sigue dentro del paquete del juego.
        if (i == 26) {
            gfx.tex[i].Width = 0;
            diagScreen(&gfx, font, progress, path,
                       "PRUEBA: textura omitida temporalmente",
                       "El archivo original se conserva");
            continue;
        }
        // gsKit_texture_png() no solo decodifica: internamente reserva VRAM,
        // sube la textura al GS y libera Mem/Clut antes de retornar.
        // No llamar gsKit_texture_upload() otra vez: seria una segunda subida
        // usando buffers que gsKit ya libero.
        diagScreen(&gfx, font, progress, path, "Decodificando y subiendo PNG...", 0);
        const unsigned int gsBefore = gfx.gs->CurrentPointer;
        int pngResult = gsKit_texture_png(gfx.gs, &gfx.tex[i], path);
        const unsigned int gsAfter = gfx.gs->CurrentPointer;
        if (pngResult < 0) {
            gfx.tex[i].Width = 0;
            snprintf(line1, sizeof line1, "ERROR PNG #%d", i + 1);
            snprintf(line2, sizeof line2, "GS antes:%u despues:%u", gsBefore, gsAfter);
            diagScreen(&gfx, font, progress, path, line1, line2);
            continue;
        }
        unsigned int texBytes = gsKit_texture_size(gfx.tex[i].Width, gfx.tex[i].Height, gfx.tex[i].PSM);
        snprintf(line1, sizeof line1, "PNG OK: %ux%u PSM:%u", (unsigned)gfx.tex[i].Width, (unsigned)gfx.tex[i].Height, (unsigned)gfx.tex[i].PSM);
        snprintf(line2, sizeof line2, "GS antes:%u despues:%u", gsBefore, gsAfter);
        snprintf(line3, sizeof line3, "VRAM usada estimada: %u KB", (textureVramUsed + texBytes) / 1024);
        diagScreen(&gfx, font, progress, path, line1, line2);
        if (gfx.tex[i].PSM == GS_PSM_T8) texBytes += gsKit_texture_size(16, 16, GS_PSM_CT32);
        else if (gfx.tex[i].PSM == GS_PSM_T4) texBytes += gsKit_texture_size(8, 2, GS_PSM_CT32);
        textureVramUsed += texBytes;
        // Contabilizar y guardar datos en RAM solamente. Evitamos dos flips
        // adicionales por textura: el proximo ciclo mostrara el siguiente
        // archivo antes de abrirlo. Asi distinguimos un bloqueo de pantalla
        // de un bloqueo dentro del decodificador/subida PNG.
        okTex++;
    }
    snprintf(line1, sizeof line1, "Texturas PNG: %d/%d", okTex, LEVEL2_TEXTURE_COUNT);
    for (int i = 0; i < LEVEL2_MESH_COUNT; i++) {
        snprintf(path, sizeof path, "%s%s", GAME_ROOT, level2_mesh_files[i]);
        snprintf(progress, sizeof progress, "MODELO 3D %d/%d", i + 1, LEVEL2_MESH_COUNT);
        diagScreen(&gfx, font, line1, progress, path, "Abriendo MSH...");
        if (meshLoad(&g_meshes[i], path)) {
            const Mesh& m = g_meshes[i];
            const unsigned int sb = m.h.nsub * sizeof(MshSub);
            const unsigned int vb = m.h.nverts * sizeof(MshVertex);
            const unsigned int ib = (m.h.nindices * 2 + 3) & ~3u;
            meshRamUsed += sb + vb + ib;
            okMesh++;
        }
    }
    snprintf(line2, sizeof line2, "Modelos 3D: %d/%d", okMesh, LEVEL2_MESH_COUNT);
    for (int i = 0; i < LEVEL2_CLIP_COUNT; i++) {
        snprintf(path, sizeof path, "%s%s", GAME_ROOT, level2_clip_files[i]);
        snprintf(progress, sizeof progress, "AUDIO PCM %d/%d", i + 1, LEVEL2_CLIP_COUNT);
        diagScreen(&gfx, font, line1, line2, progress, path);
        if (audioLoadClip(&g_clips[i], path)) {
            audioRamUsed += g_clips[i].frames * sizeof(short);
            okSnd++;
        }
    }
    snprintf(line3, sizeof line3, "Audio PCM: %d/%d", okSnd, LEVEL2_CLIP_COUNT);
    diagScreen(&gfx, font, line1, line2, line3, "Inicializando audio...");
    audioInit(AUDIO_RATE);
    diagScreen(&gfx, font, line1, line2, line3, "Iniciando jugador...");
    startSession();
    snprintf(line1, sizeof line1, "RAM modelos: %u KB", meshRamUsed / 1024);
    snprintf(line2, sizeof line2, "RAM audio: %u KB", audioRamUsed / 1024);
    snprintf(line3, sizeof line3, "VRAM texturas: %u KB (estimado)", textureVramUsed / 1024);
    diagScreen(&gfx, font, "Carga terminada - memoria medida", line1, line2, line3);

    const float dt = 1.0f / 60.0f;               // NTSC; usá 1/50 en PAL (o medí el tiempo real)
    const float halfFov = 0.70f;                 // medio FOV horizontal + margen
    CullSettings cs = cullDefaults();
    static CullItem vis[1024];
    RCamera cam;

    for (;;)
    {
        PadInput in; g_player.readPad(in);                       // el joystick se lee UNA vez por frame

        const float eye[3] = { g_pos[0], g_pos[1] + EYE_HEIGHT, g_pos[2] };
        camSet(&cam, eye, g_player.yaw, g_player.pitch, g_player.cam.fieldOfView, SCREEN_W, SCREEN_H);

        if (g_game.result == GAME_PLAYING)
        {
            g_player.cam.position = Vec3(eye[0], eye[1], eye[2]);
            g_player.cam.forward  = Vec3(cam.fwd[0], cam.fwd[1], cam.fwd[2]);

            // 1) jugador (si está habilitado) y 2) mover con colisiones
            g_player.Update(dt, in);
            if (g_player.enabled && g_player.motor.canControl) {
                const float sp = g_player.motor.movement.maxForwardSpeed * dt;
                g_pos[0] += g_player.motor.inputMoveDirection.x * sp;
                g_pos[2] += g_player.motor.inputMoveDirection.z * sp;
                g_pos[1] = g_groundY;
                collideMove(g_pos, PLAYER_RADIUS, g_pos[1] - PLAYER_HALF_H, g_pos[1] + PLAYER_HALF_H, 0.5f,
                            g_game.colliders, LEVEL2_COLLIDER_COUNT);
            }
            // 3) lógica del nivel: eventos, triggers, puertas, enemigos
            gameUpdate(&g_game, dt, in, g_pos, eye, cam.fwd, halfFov);
        }
        else if (in.quit) startSession();                        // pantalla de victoria/derrota: Start reinicia
        if (g_game.wantQuit) break;

        audioUpdate(dt);

        // 4) cámara y niebla
        const float eye2[3] = { g_pos[0], g_pos[1] + EYE_HEIGHT, g_pos[2] };
        camSet(&cam, eye2, g_player.yaw, g_player.pitch, g_player.cam.fieldOfView, SCREEN_W, SCREEN_H);
        cam.maxEdgePx = 128.0f;                                  // parte triángulos grandes (la GS no corrige perspectiva)
        cam.fogStart = cs.drawDistance * 0.55f;
        cam.fogEnd   = cs.drawDistance * 1.05f;
        gfx.brightness = gameBrightness(&g_game);

        // 5) qué dibujar (distancia + cono de visión + presupuesto de triángulos)
        int tris = 0;
        for (int i = 0; i < LEVEL2_MESHINST_COUNT; i++) {             // centros actuales (puertas y enemigos se mueven)
            for (int k = 0; k < 3; k++) g_cull[i].center[k] = g_game.icenter[i][k];
            g_cull[i].radius = level2_meshinst[i].radius; g_cull[i].tris = gameInstVisible(&g_game, i) ? level2_meshinst[i].tris : 0;
        }
        const int nvis = cullVisible(g_cull, LEVEL2_MESHINST_COUNT, cam.pos, cam.fwd, cs, vis, 1024, &tris);

        // 6) dibujar
        gfxBegin(&gfx);
        for (int i = 0; i < nvis; i++) {
            const int idx = vis[i].index;
            const LevelMeshInst& m = level2_meshinst[idx];
            if (!gameInstVisible(&g_game, idx) || !g_meshes[m.mesh].blob) continue;
            const short tx[3] = { m.tex[0], m.tex[1], m.tex[2] };
            renderInstance(&g_meshes[m.mesh], tx, m.uv, g_game.ipos[idx], g_game.irot[idx], m.scale, &cam, gfxTri, &gfx);
        }
        g_player.OnGUI(gfx.gs, font, dt);
        gameHud(&g_game, gfx.gs, font);
        gfxEnd(&gfx);
    }
    return 0;
}
