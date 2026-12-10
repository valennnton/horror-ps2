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
#include "engine/skin.h"
#include "engine/level2_anim.h"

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
static SkinMesh g_skm[LEVEL2_SKM_COUNT];
static unsigned char g_skmState[LEVEL2_SKM_COUNT];
static float g_charAnimTime[LEVEL2_CHAR_COUNT];
static unsigned char g_charWasVisible[LEVEL2_CHAR_COUNT];
static PcmClip g_clips[LEVEL2_CLIP_COUNT];
static PcmClip g_walkFallback;
static Player  g_player;
static Game    g_game;
static float   g_pos[3], g_groundY;
struct CullInst { float center[3]; float radius; unsigned short tris; };
static CullInst g_cull[LEVEL2_MESHINST_COUNT];

static void diagScreen(Gfx* gfx, GSFONTM* font, const char* a, const char* b, const char* c, const char* d, const char* e = 0)
{
    gfxBegin(gfx);
    const u64 white = GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x00);
    gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 24.0f, 3, 0.75f, white, "DREAM FALLEN - DIAGNOSTICO");
    if (a) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 90.0f, 3, 0.65f, white, a);
    if (b) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 130.0f, 3, 0.65f, white, b);
    if (c) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 170.0f, 3, 0.65f, white, c);
    if (d) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 210.0f, 3, 0.65f, white, d);
    if (e) gsKit_fontm_print_scaled(gfx->gs, font, 18.0f, 250.0f, 3, 0.65f, white, e);
    gfxEnd(gfx);
}

static void loadIopModules()
{
    SifInitRpc(0);
    SifLoadModule("rom0:SIO2MAN", 0, NULL);      // libpad
    SifLoadModule("rom0:PADMAN", 0, NULL);
    SifLoadModule("rom0:LIBSD", 0, NULL);        // audio
    // audsrv se desactiva temporalmente: en hardware real su inicializacion\n    // deja el arranque bloqueado. Primero verificamos que el juego avance sin audio.
}


static int loadAnimatedModels(Gfx* gfx, GSFONTM* font, unsigned int* ramBytes)
{
    int loaded = 0;
    memset(g_skmState, 0, sizeof(g_skmState));
    for (int i = 0; i < LEVEL2_SKM_COUNT; ++i) {
        char path[256], line[96];
        snprintf(path, sizeof path, "%s%s", GAME_ROOT, level2_skm_files[i]);
        snprintf(line, sizeof line, "MODELO ANIMADO %d/%d", i + 1, LEVEL2_SKM_COUNT);
        diagScreen(gfx, font, "Cargando personajes...", line, path, "SKM esquelético");
        if (skinLoad(&g_skm[i], path)) {
            g_skmState[i] = 1;
            loaded++;
            if (ramBytes) {
                const SkinMesh& sk = g_skm[i];
                *ramBytes += sk.h.nsub * sizeof(MshSub) +
                    sk.h.nverts * sizeof(SkmVertex) +
                    ((sk.h.nindices * 2 + 3) & ~3u) +
                    sk.h.nframes * sk.h.nbones * 12 * sizeof(float) +
                    sk.h.nverts * sizeof(MshVertex);
            }
        } else {
            g_skmState[i] = 2;
        }
    }
    return loaded;
}

static int animatedCharVisible(const LevelChar& ch)
{
    if (ch.ref < 0 || ch.ref >= REF_COUNT) return 0;
    const LevelRef& ref = level2_refs[ch.ref];
    if (ref.groupStart < 0 || ref.groupCount <= 0 ||
        ref.groupStart > LEVEL2_GROUP_COUNT ||
        ref.groupCount > LEVEL2_GROUP_COUNT - ref.groupStart) return 0;
    for (int i = 0; i < ref.groupCount; ++i) {
        const int inst = level2_group_idx[ref.groupStart + i];
        if (inst >= 0 && inst < LEVEL2_MESHINST_COUNT && !g_game.hidden[inst])
            return 1;
    }
    return 0;
}

static void animatedCharWorld(const LevelChar& ch, float W[12])
{
    for (int i = 0; i < 12; ++i) W[i] = ch.root[i];
    if (ch.entity < 0 || ch.entity >= LEVEL2_ENTITY_COUNT) return;

    const int enemyCount = g_game.nEnemy < 0 ? 0 :
        (g_game.nEnemy > GAME_MAX_ENEMY ? GAME_MAX_ENEMY : g_game.nEnemy);
    for (int e = 0; e < enemyCount; ++e) {
        const EnemyRt& enemy = g_game.enemy[e];
        if (enemy.ent != ch.entity) continue;
        const LevelEntity& base = level2_entities[ch.entity];
        const float d = enemy.yaw - enemy.yaw0;
        const float c = cosf(d), sn = sinf(d);
        const float r0[3] = { ch.root[0], ch.root[1], ch.root[2] };
        const float r1[3] = { ch.root[4], ch.root[5], ch.root[6] };
        const float r2[3] = { ch.root[8], ch.root[9], ch.root[10] };
        for (int k = 0; k < 3; ++k) {
            W[k] = c * r0[k] + sn * r2[k];
            W[4+k] = r1[k];
            W[8+k] = -sn * r0[k] + c * r2[k];
        }
        const float ox = ch.root[3] - base.pos[0];
        const float oy = ch.root[7] - base.pos[1];
        const float oz = ch.root[11] - base.pos[2];
        W[3] = enemy.pos[0] + c * ox + sn * oz;
        W[7] = enemy.pos[1] + oy;
        W[11] = enemy.pos[2] - sn * ox + c * oz;
        return;
    }
}

static int animatedCharReady(const LevelChar& ch)
{
    if (ch.partStart < 0 || ch.partCount <= 0 ||
        ch.partStart > LEVEL2_CHARPART_COUNT ||
        ch.partCount > LEVEL2_CHARPART_COUNT - ch.partStart) return 0;
    for (int p = 0; p < ch.partCount; ++p) {
        const int skm = level2_charparts[ch.partStart + p].skm;
        if (skm < 0 || skm >= LEVEL2_SKM_COUNT || !g_skmState[skm] || !g_skm[skm].blob)
            return 0;
    }
    return 1;
}

static unsigned char g_animatedPlaceholder[LEVEL2_MESHINST_COUNT];

// Construir una vez por cuadro la máscara de instancias sustituidas por modelos
// esqueléticos. Evita recorrer los grupos de los 5 personajes por cada instancia.
static void rebuildAnimatedPlaceholderMask()
{
    memset(g_animatedPlaceholder, 0, sizeof(g_animatedPlaceholder));
    for (int ci = 0; ci < LEVEL2_CHAR_COUNT; ++ci) {
        const LevelChar& ch = level2_chars[ci];
        if (!animatedCharReady(ch) || !animatedCharVisible(ch)) continue;
        if (ch.ref < 0 || ch.ref >= REF_COUNT) continue;
        const LevelRef& ref = level2_refs[ch.ref];
        if (ref.groupStart < 0 || ref.groupCount <= 0 ||
            ref.groupStart > LEVEL2_GROUP_COUNT ||
            ref.groupCount > LEVEL2_GROUP_COUNT - ref.groupStart) continue;
        for (int k = 0; k < ref.groupCount; ++k) {
            const int inst = level2_group_idx[ref.groupStart + k];
            if (inst >= 0 && inst < LEVEL2_MESHINST_COUNT)
                g_animatedPlaceholder[inst] = 1;
        }
    }
}

static void updateAnimatedCharacterTimes(float dt)
{
    for (int ci = 0; ci < LEVEL2_CHAR_COUNT; ++ci) {
        const int visible = animatedCharVisible(level2_chars[ci]);
        if (!visible) { g_charWasVisible[ci] = 0; continue; }
        if (!g_charWasVisible[ci]) g_charAnimTime[ci] = 0.0f;
        g_charAnimTime[ci] += dt;
        g_charWasVisible[ci] = 1;
    }
}

static void drawAnimatedCharacters(const RCamera* cam, TriFunc tri, void* ctx)
{
    const float identityRot[4] = { 0, 0, 0, 1 };
    const float identityScale[3] = { 1, 1, 1 };
    const float zeroPos[3] = { 0, 0, 0 };
    for (int ci = 0; ci < LEVEL2_CHAR_COUNT; ++ci) {
        const LevelChar& ch = level2_chars[ci];
        // No mezclar piezas animadas incompletas con el modelo estático de respaldo.
        if (!animatedCharVisible(ch) || !animatedCharReady(ch)) continue;
        float W[12];
        animatedCharWorld(ch, W);

        // Rechazo de esfera en espacio de cámara antes de hacer skinning por CPU.
        // El centro local se transforma con la matriz raíz del personaje.
        const float cx = W[0]*ch.center[0] + W[1]*ch.center[1] + W[2]*ch.center[2] + W[3];
        const float cy = W[4]*ch.center[0] + W[5]*ch.center[1] + W[6]*ch.center[2] + W[7];
        const float cz = W[8]*ch.center[0] + W[9]*ch.center[1] + W[10]*ch.center[2] + W[11];
        const float dx = cx - cam->pos[0], dy = cy - cam->pos[1], dz = cz - cam->pos[2];
        const float vx = dx*cam->right[0] + dy*cam->right[1] + dz*cam->right[2];
        const float vy = dx*cam->up[0] + dy*cam->up[1] + dz*cam->up[2];
        const float vz = dx*cam->fwd[0] + dy*cam->fwd[1] + dz*cam->fwd[2];
        const float radius = ch.radius > 0.0f ? ch.radius : 2.0f;
        if (vz + radius < cam->nearZ || vz - radius > cam->fogEnd) continue;
        const float safeZ = vz > cam->nearZ ? vz : cam->nearZ;
        const float halfW = safeZ * cam->width / (2.0f * cam->fx) + radius;
        const float halfH = safeZ * cam->height / (2.0f * cam->fy) + radius;
        if (fabsf(vx) > halfW || fabsf(vy) > halfH) continue;

        for (int p = 0; p < ch.partCount; ++p) {
            const LevelCharPart& part = level2_charparts[ch.partStart + p];
            if (part.skm < 0 || part.skm >= LEVEL2_SKM_COUNT || !g_skmState[part.skm] ||
                !g_skm[part.skm].blob) continue;
            const Mesh* posed = skinPose(&g_skm[part.skm], g_charAnimTime[ci], W);
            if (posed) renderInstance(posed, part.tex, part.uv, zeroPos, identityRot,
                                      identityScale, cam, tri, ctx);
        }
    }
}

static PcmClip* clip(int idx) { return (idx >= 0 && idx < LEVEL2_CLIP_COUNT && g_clips[idx].frames) ? &g_clips[idx] : 0; }


// Carga progresiva de texturas: los indices y referencias de materiales no cambian.
// Estado: 0 pendiente, 1 cargada en VRAM, 2 fallo (no reintentar cada frame).
static unsigned char g_textureState[LEVEL2_TEXTURE_COUNT];
static const float TEXTURE_INITIAL_RADIUS = 25.0f;
static const float TEXTURE_STREAM_RADIUS  = 48.0f;

// Ultimo intento de carga: se conserva para mostrar el archivo exacto en el panel.
static int g_lastTextureIndex = -1;
static int g_lastTextureResult = 0; // -1 o menor = fallo; 0 = aun no intentado; positivo = OK

static const char* gameEventName(int event)
{
    switch (event) {
    case EV_START: return "INTRO";
    case EV_OBJECTIVE: return "VOZ OBJETIVOS";
    case EV_SHOW_OBJECTIVES: return "ESPERANDO SELECT";
    case EV_CLOTILDE: return "VOZ CLOTILDE";
    case EV_FLASHLIGHT: return "ESPERANDO LINTERNA";
    case EV_RETURNFLASHLIGHT: return "ESPERANDO CUADRADO";
    case EV_TRAPSKULL: return "SUSTO";
    case EV_BACK_DARK: return "OSCURIDAD";
    case EV_BACK_DARK_END: return "VOLVIENDO LUZ";
    case EV_MONSTER1: return "ACTIVAR MONSTRUO 1";
    case EV_MONSTER2: return "ACTIVAR MONSTRUO 2";
    case EV_SKULL1: return "SUSTO CALAVERA 1";
    case EV_SKULL2: return "SUSTO CALAVERA 2";
    case EV_TRIGGERMADRUGA: return "TRIGGER MADRUGA";
    case EV_MADRUGA: return "SUSTO MADRUGA";
    case EV_BOXS: return "VOZ CAJAS";
    case EV_NOKEY: return "VOZ SIN LLAVE";
    case EV_KIKO: return "SUSTO KIKO";
    case EV_CHAVES: return "SUSTO LLAVES";
    case EV_QUIT: return "CONFIRMAR SALIDA";
    default: return "NINGUNO";
    }
}

static int nearestPendingTexture(const float playerPos[3], float maxDistanceSq)
{
    int bestTexture = -1;
    float bestDistanceSq = maxDistanceSq;

    for (int t = 0; t < LEVEL2_TEXTURE_COUNT; t++) {
        if (g_textureState[t] != 0 || !level2_texture_files[t][0]) continue;

        float nearestSq = 1.0e30f;
        for (int i = 0; i < LEVEL2_MESHINST_COUNT; i++) {
            const LevelMeshInst& inst = level2_meshinst[i];
            if (inst.tex[0] != t && inst.tex[1] != t && inst.tex[2] != t) continue;

            const float dx = g_game.icenter[i][0] - playerPos[0];
            const float dy = g_game.icenter[i][1] - playerPos[1];
            const float dz = g_game.icenter[i][2] - playerPos[2];
            const float d2 = dx*dx + dy*dy + dz*dz;

            // Medir hasta la superficie de la malla, no hasta su centro.
            // El piso ocupa gran parte del nivel: su centro puede quedar lejos
            // aunque el jugador ya esté encima y necesite su textura.
            const float centerDistance = sqrtf(d2);
            const float surfaceDistance = centerDistance - inst.radius;
            const float surfaceDistanceSq = surfaceDistance > 0.0f
                ? surfaceDistance * surfaceDistance : 0.0f;
            if (surfaceDistanceSq < nearestSq) nearestSq = surfaceDistanceSq;
        }

        if (nearestSq <= bestDistanceSq) {
            bestDistanceSq = nearestSq;
            bestTexture = t;
        }
    }
    return bestTexture;
}

static int loadOneTexture(Gfx* gfx, int index, unsigned int* vramBytes)
{
    if (!gfx || index < 0 || index >= LEVEL2_TEXTURE_COUNT) return 0;
    if (g_textureState[index] != 0) return g_textureState[index] == 1;
    g_lastTextureIndex = index;
    g_lastTextureResult = 0;
    if (!level2_texture_files[index][0]) {
        g_lastTextureResult = -2;
        // El slot 25 (textura retirada con autorización) queda vacío para
        // conservar los indices originales de los materiales.
        g_textureState[index] = 2;
        return 0;
    }

    char path[256];
    snprintf(path, sizeof path, "%s%s", GAME_ROOT, level2_texture_files[index]);

    // gsKit_texture_png decodifica, reserva VRAM, sube al GS y libera sus
    // buffers temporales. No llamar gsKit_texture_upload() por segunda vez.
    const int result = gsKit_texture_png(gfx->gs, &gfx->tex[index], path);
    g_lastTextureResult = result;
    if (result < 0) {
        gfx->tex[index].Width = 0;
        g_textureState[index] = 2;
        return 0;
    }

    gfx->tex[index].Filter = GS_FILTER_NEAREST;
    if (vramBytes) {
        unsigned int bytes = gsKit_texture_size(gfx->tex[index].Width,
                                                gfx->tex[index].Height,
                                                gfx->tex[index].PSM);
        if (gfx->tex[index].PSM == GS_PSM_T8)
            bytes += gsKit_texture_size(16, 16, GS_PSM_CT32);
        else if (gfx->tex[index].PSM == GS_PSM_T4)
            bytes += gsKit_texture_size(8, 2, GS_PSM_CT32);
        *vramBytes += bytes;
    }
    g_textureState[index] = 1;
    return 1;
}

static int loadInitialZoneTextures(Gfx* gfx, GSFONTM* font, const float playerPos[3],
                                   int* loaded, unsigned int* vramBytes)
{
    int count = 0;
    const float radiusSq = TEXTURE_INITIAL_RADIUS * TEXTURE_INITIAL_RADIUS;
    for (;;) {
        const int index = nearestPendingTexture(playerPos, radiusSq);
        if (index < 0) break;

        char progress[96], path[256];
        snprintf(progress, sizeof progress, "ZONA INICIAL - TEXTURA %d/%d", count + 1, LEVEL2_TEXTURE_COUNT);
        snprintf(path, sizeof path, "%s%s", GAME_ROOT, level2_texture_files[index]);
        diagScreen(gfx, font, progress, path, "Preparando texturas de la primera zona...", 0);

        if (loadOneTexture(gfx, index, vramBytes)) {
            count++;
            if (loaded) (*loaded)++;
        }
    }
    return count;
}

static void streamNearbyTextures(Gfx* gfx, const float playerPos[3], int* loaded,
                                 unsigned int* vramBytes)
{
    const float radiusSq = TEXTURE_STREAM_RADIUS * TEXTURE_STREAM_RADIUS;
    const int index = nearestPendingTexture(playerPos, radiusSq);
    if (index >= 0 && loadOneTexture(gfx, index, vramBytes) && loaded)
        (*loaded)++;
}

// Panel persistente de diagnóstico: se dibuja encima del juego y no detiene el loop.
static void drawRuntimePanel(Gfx* gfx, GSFONTM* font, const PadInput& in,
                             int loaded, unsigned int vramBytes, const float playerPos[3])
{
    int failed = 0, pending = 0;
    for (int i = 0; i < LEVEL2_TEXTURE_COUNT; i++) {
        if (g_textureState[i] == 2) failed++;
        else if (g_textureState[i] == 0 && level2_texture_files[i][0]) pending++;
    }

    const u64 white = GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x00);
    char line[128];
    const float x = 350.0f;
    float y = 12.0f;
    const float scale = 0.43f;

    snprintf(line, sizeof line, "PS2 DEBUG  TEX %d/%d", loaded, LEVEL2_TEXTURE_COUNT);
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;
    snprintf(line, sizeof line, "OK:%d  ERROR:%d  PEND:%d", loaded, failed, pending);
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;

    if (g_lastTextureIndex >= 0 && g_lastTextureIndex < LEVEL2_TEXTURE_COUNT) {
        const char* file = level2_texture_files[g_lastTextureIndex];
        const char* base = strrchr(file, '/');
        base = base ? base + 1 : file;
        snprintf(line, sizeof line, "ULTIMA %d: %.28s", g_lastTextureIndex, base);
    } else snprintf(line, sizeof line, "ULTIMA: ninguna");
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;

    if (g_lastTextureResult < 0) snprintf(line, sizeof line, "PNG ERROR: %d", g_lastTextureResult);
    else if (g_lastTextureIndex >= 0) snprintf(line, sizeof line, "PNG RESULT: %d", g_lastTextureResult);
    else snprintf(line, sizeof line, "PNG: esperando");
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;

    snprintf(line, sizeof line, "VRAM estimada: %u KB", vramBytes / 1024);
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;
    snprintf(line, sizeof line, "EVENTO: %s", gameEventName(g_game.currentEvent));
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;
    snprintf(line, sizeof line, "PLAYER:%s MOTOR:%s",
             g_player.enabled ? "ON" : "OFF", g_player.motor.canControl ? "ON" : "OFF");
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;
    snprintf(line, sizeof line, "PAD X:%+.1f Y:%+.1f",
             in.horizontal, in.vertical);
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;
    snprintf(line, sizeof line, "POS %.1f %.1f %.1f",
             playerPos[0], playerPos[1], playerPos[2]);
    gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, line); y += 17.0f;

    if (g_game.currentEvent == EV_SHOW_OBJECTIVES) {
        gsKit_fontm_print_scaled(gfx->gs, font, x, y, 3, scale, white, "PULSA SELECT PARA JUGAR");
    }
}

// Prepara una partida nueva (también se usa para reiniciar tras ganar o perder).
static void startSession()
{
    audioClearSources();
    memset(g_charAnimTime, 0, sizeof(g_charAnimTime));
    memset(g_charWasVisible, 0, sizeof(g_charWasVisible));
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

    // Reservar la tabla con los indices originales. Las texturas se cargan
    // primero para la zona inicial y luego de forma progresiva durante el juego.
    int okTex = 0, okMesh = 0, okSnd = 0;
    unsigned int meshRamUsed = 0, audioRamUsed = 0, textureVramUsed = 0;
    char line1[96] = "Cargando recursos...", line2[96], line3[96], line4[96], path[256], progress[96];
    gfx.tex = (GSTEXTURE*)calloc(LEVEL2_TEXTURE_COUNT, sizeof(GSTEXTURE));
    gfx.ntex = LEVEL2_TEXTURE_COUNT;
    memset(g_textureState, 0, sizeof(g_textureState));
    if (!gfx.tex) {
        diagScreen(&gfx, font, "ERROR: no hay RAM para tabla de texturas", 0, 0, 0);
        return 1;
    }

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

    // Inicializar la partida y cargar primero las texturas de la zona inicial.
    // Los PCM y SKM se cargan despues: si un archivo de audio tarda o falla,
    // no debe impedir que el juego llegue a preparar las texturas del escenario.
    diagScreen(&gfx, font, line1, line2, "Iniciando jugador...", "Preparando zona inicial...");
    startSession();
    const int initialTextureCount = loadInitialZoneTextures(&gfx, font, g_pos, &okTex, &textureVramUsed);

    // Audio: carga posterior a las texturas iniciales para evitar que el arranque
    // quede detenido en la etapa PCM antes de mostrar el escenario.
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
    audioInit(AUDIO_RATE, 0);

    // Modelos animados: no bloquean la primera carga de texturas.
    unsigned int skinRamUsed = 0;
    const int okSkm = loadAnimatedModels(&gfx, font, &skinRamUsed);

    snprintf(line1, sizeof line1, "Zona inicial: %d texturas", initialTextureCount);
    snprintf(line2, sizeof line2, "RAM modelos: %u KB", meshRamUsed / 1024);
    snprintf(line3, sizeof line3, "RAM audio: %u KB", audioRamUsed / 1024);
    snprintf(line4, sizeof line4, "SKM: %d/%d - RAM %u KB", okSkm, LEVEL2_SKM_COUNT, skinRamUsed / 1024);
    diagScreen(&gfx, font, "Carga terminada - memoria medida", line1, line2, line3, line4);

    const float dt = 1.0f / 60.0f;               // NTSC; usá 1/50 en PAL (o medí el tiempo real)
    const float halfFov = 0.70f;                 // medio FOV horizontal + margen
    CullSettings cs = cullDefaults();
    static CullItem vis[1024];
    RCamera cam;

    unsigned int textureStreamFrame = 0;
    for (;;)
    {
        PadInput in; g_player.readPad(in);
        // Una textura cada cuatro frames como maximo: evita una rafaga de
        // decodificaciones y prepara las zonas cercanas mientras se juega.
        if ((++textureStreamFrame & 3u) == 0u)
            streamNearbyTextures(&gfx, g_pos, &okTex, &textureVramUsed);                       // el joystick se lee UNA vez por frame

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

        updateAnimatedCharacterTimes(dt);
        audioUpdate(dt);

        // 4) cámara y niebla
        const float eye2[3] = { g_pos[0], g_pos[1] + EYE_HEIGHT, g_pos[2] };
        camSet(&cam, eye2, g_player.yaw, g_player.pitch, g_player.cam.fieldOfView, SCREEN_W, SCREEN_H);
        cam.maxEdgePx = 128.0f;                                  // parte triángulos grandes (la GS no corrige perspectiva)
        cam.fogStart = cs.drawDistance * 0.55f;
        cam.fogEnd   = cs.drawDistance * 1.05f;
        gfx.brightness = gameBrightness(&g_game);

        // 5) qué dibujar (distancia + cono de visión + presupuesto de triángulos)
        rebuildAnimatedPlaceholderMask();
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
            if (!gameInstVisible(&g_game, idx) || !g_meshes[m.mesh].blob || g_animatedPlaceholder[idx]) continue;
            const short tx[3] = { m.tex[0], m.tex[1], m.tex[2] };
            renderInstance(&g_meshes[m.mesh], tx, m.uv, g_game.ipos[idx], g_game.irot[idx], m.scale, &cam, gfxTri, &gfx);
        }
        drawAnimatedCharacters(&cam, gfxTri, &gfx);
        g_player.OnGUI(gfx.gs, font, dt);
        gameHud(&g_game, gfx.gs, font);
        drawRuntimePanel(&gfx, font, in, okTex, textureVramUsed, g_pos);
        gfxEnd(&gfx);
    }
    return 0;
}
