#include <stdio.h>
#include <string.h>
#include <math.h>
#include "game.h"
#include "level2_ps2.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (cond) printf("  OK   %s\n", msg); else { printf("  FALLA %s\n", msg); fails++; } } while (0)

static PcmClip clips[LEVEL2_CLIP_COUNT];
static Game G; static Player P;
static const float DT = 1.0f / 60.0f;
static float pp[3], cam[3], fwd[3] = { 0, 0, 1 };
static PadInput none;

static void step(const PadInput& in, int n = 1)
{
    for (int i = 0; i < n; i++) {
        P.cam.position = Vec3(cam[0], cam[1], cam[2]);
        P.Update(DT, in);
        gameUpdate(&G, DT, in, pp, cam, fwd, 0.7f);
        short buf[512]; audioMix(buf, (int)(22050 * DT));      // el mezclador avanza como en el juego real
    }
}
static void place(const float p[3]) { for (int k = 0; k < 3; k++) { pp[k] = p[k]; cam[k] = p[k]; } cam[1] += 1.47f; }
static int firstOf(int type, int nth = 0) { for (int e = 0, n = 0; e < LEVEL2_ENTITY_COUNT; e++) if (level2_entities[e].type == type && n++ == nth) return e; return -1; }
static void interact(int e) { G.inter[e].onInteract(G.inter[e].userData); }

int main()
{
    int loaded = 0;
    for (int i = 0; i < LEVEL2_CLIP_COUNT; i++) { char p[256]; snprintf(p, sizeof p, "%s", level2_clip_files[i]); loaded += audioLoadClip(&clips[i], p); }
    printf("sonidos cargados: %d/%d\n", loaded, LEVEL2_CLIP_COUNT);
    P.Awake(); P.Start();
    audioRegister(&P.footsteps); audioRegister(&P.otherSounds);
    gameInit(&G, &P, clips, LEVEL2_CLIP_COUNT);
    const int spawn = firstOf(ENT_PLAYER_SPAWN); place(level2_entities[spawn].pos);

    printf("\n[1] Intro\n");
    step(none);
    CHECK(G.currentEvent == EV_OBJECTIVE && G.voice.isPlaying(), "arranca la locución de objetivos");
    CHECK(!P.enabled, "el jugador está bloqueado durante la intro");
    step(none, 60 * 8);
    CHECK(G.currentEvent == EV_SHOW_OBJECTIVES, "al terminar la locución pide mostrar los objetivos");
    PadInput sel = none; sel.objectives = true; step(sel);
    CHECK(P.enabled && G.currentEvent == EV_NONE, "SELECT libera al jugador");
    CHECK(G.hidden[level2_group_idx[level2_refs[REF_SKULL1].groupStart]] == 1, "las calaveras empiezan ocultas");

    printf("\n[2] Linterna, pila, llave y puertas\n");
    int bat = firstOf(ENT_BATTERY); const float c0 = P.chargeFlashLight;
    interact(bat);
    CHECK(P.chargeFlashLight == c0, "la pila no se recoge sin linterna");
    int fl = firstOf(ENT_FLASHLIGHT); interact(fl);
    CHECK(P.handLanternaActive && G.objDone[0] && G.currentEvent == EV_FLASHLIGHT, "linterna: objetivo 1 y evento FLASHLIGHT");
    step(none, 2); CHECK(G.currentEvent == EV_RETURNFLASHLIGHT, "mensaje 'ligar a lanterna'");
    PadInput sq = none; sq.flashlight = true; step(sq);
    CHECK(G.currentEvent == EV_NONE, "cuadrado enciende la linterna y limpia el evento");
    interact(bat);
    CHECK(P.chargeFlashLight == c0 + 50.0f && (G.entState[bat] & ST_USED), "pila: +50 de carga (30 -> 80)");
    int doorNeed = -1, doorFree = -1;
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) if (level2_entities[e].type == ENT_DOOR) { if (level2_entities[e].p[0] != 0) { if (doorNeed < 0) doorNeed = e; } else if (doorFree < 0) doorFree = e; }
    interact(doorNeed);
    CHECK(!(G.entState[doorNeed] & ST_OPEN) && G.currentEvent == EV_NOKEY, "puerta con llave cerrada sin llave -> evento NOKEY");
    step(none, 60 * 5);
    interact(doorFree);
    const int c = level2_entities[doorFree].collider; const float ox = G.ipos[level2_group_idx[level2_entities[doorFree].groupStart]][0];
    CHECK((G.entState[doorFree] & ST_OPEN) && (c < 0 || G.colliders[c].kind == 3), "puerta sin llave se abre y libera su collider");
    step(none, 60); const float nx = G.ipos[level2_group_idx[level2_entities[doorFree].groupStart]][0];
    const int di = level2_group_idx[level2_entities[doorFree].groupStart];
    CHECK(G.doorT[doorFree] >= 1.0f && (fabsf(nx - ox) > 1e-3f || fabsf(G.irot[di][1]) > 1e-3f || fabsf(G.irot[di][3] - level2_meshinst[di].rot[3]) > 1e-3f), "la hoja de la puerta giró");
    int key = firstOf(ENT_KEY); interact(key); CHECK(P.haveKey, "llave recogida");
    interact(doorNeed);
    CHECK((G.entState[doorNeed] & ST_OPEN) && !P.haveKey, "puerta con llave se abre y consume la llave");

    printf("\n[3] Raycast de interacción\n");
    int hit = 0;
    for (int e = 0; e < LEVEL2_ENTITY_COUNT && !hit; e++) {
        if (level2_entities[e].type != ENT_INTERACT || (G.entState[e] & ST_USED)) continue;
        for (int a = 0; a < 8 && !hit; a++) {
            float ang = a * 0.785398f, d[3] = { -sinf(ang), 0, -cosf(ang) };
            Vec3 o(level2_entities[e].pos[0] - d[0] * 1.2f, level2_entities[e].pos[1] - d[1] * 1.2f, level2_entities[e].pos[2] - d[2] * 1.2f);
            Interactable* it = P.hooks.raycastInteract(o, Vec3(d[0], d[1], d[2]), 3.0f);
            if (it == &G.inter[e]) hit = 1;
        }
    }
    CHECK(hit, "un rayo hacia un objeto interactuable lo detecta");

    printf("\n[4] Triggers y eventos\n");
    const float h0 = P.heart.timeToHit;
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        if (level2_entities[e].type != ENT_TRIGGER_EVENT || level2_entities[e].p[0] != EV_TRAPSKULL) continue;
        place(level2_colliders[level2_entities[e].collider].pos); step(none, 3);
        CHECK((G.entState[e] & ST_USED) && P.heart.timeToHit < h0, "trigger TRAPSKULL dispara el susto y baja el latido");
        break;
    }
    place(level2_entities[spawn].pos);
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        if (level2_entities[e].type != ENT_TRIGGER_EVENT || level2_entities[e].p[0] != EV_BACK_DARK) continue;
        place(level2_colliders[level2_entities[e].collider].pos); step(none, 2);
        float maxfog = 0; for (int i = 0; i < 60 * 8; i++) { step(none); if (G.fog > maxfog) maxfog = G.fog; }
        CHECK(maxfog > 0.9f && G.fog < 0.1f && fabsf(P.yaw - 1.5708f) < 1e-3f, "BACK_DARK: oscurece, gira al jugador y vuelve la luz");
        break;
    }
    const int tm = level2_refs[REF_TRIGGER_MADRUGA].entity;
    CHECK(tm >= 0 && (G.entState[tm] & ST_OFF), "el trigger de Madruga empieza desactivado");
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        if (level2_entities[e].type != ENT_TRIGGER_EVENT || level2_entities[e].p[0] != EV_TRIGGERMADRUGA) continue;
        place(level2_colliders[level2_entities[e].collider].pos); step(none, 3); break;
    }
    CHECK(!(G.entState[tm] & ST_OFF), "evento TRIGGERMADRUGA activa ese trigger");
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        if (level2_entities[e].type != ENT_TRIGGER_EVENT || level2_entities[e].p[0] != EV_SKULL1) continue;
        place(level2_colliders[level2_entities[e].collider].pos); step(none, 3);
        CHECK(!G.hidden[level2_group_idx[level2_refs[REF_SKULL1].groupStart]], "SKULL1: la calavera aparece");
        step(none, 60 * 3);
        CHECK(G.hidden[level2_group_idx[level2_refs[REF_SKULL1].groupStart]], "...y desaparece a los 2 s (DestroyAfterTime)");
        break;
    }

    printf("\n[5] Enemigo\n");
    const int me = level2_refs[REF_MONSTER1].entity; EnemyRt* en = 0;
    for (int i = 0; i < G.nEnemy; i++) if (G.enemy[i].ent == me) en = &G.enemy[i];
    CHECK(en && !en->active, "el monstruo 1 empieza inactivo");
    gameSwitchEvent(&G, EV_MONSTER1); step(none, 2);
    CHECK(en->active, "el evento MONSTER1 lo activa");
    const LevelEntity& ME = level2_entities[me]; const int mi = level2_group_idx[ME.groupStart];
    CHECK(ME.groupCount > 0 && !G.hidden[mi], "el modelo del monstruo aparece al activarse");
    // jugador a 12 m del monstruo, mirando hacia él, con la linterna prendida (te detecta de más lejos)
    float away[3] = { en->pos[0] + 12.0f, en->pos[1], en->pos[2] }; place(away);
    fwd[0] = -1; fwd[1] = 0; fwd[2] = 0; P.lightFlash.enabled = true;
    const float hb = P.heart.timeToHit; float d0 = 12.0f;
    const float mx0 = G.ipos[mi][0]; float mxMid = mx0, cMid = G.icenter[mi][0];
    int frames = 0; while (!en->dead && frames < 60 * 20) { step(none); frames++; if (frames == 30) { d0 = fabsf(en->pos[0] - pp[0]); mxMid = G.ipos[mi][0]; cMid = G.icenter[mi][0]; } }
    CHECK(d0 < 12.0f - 0.5f, "el monstruo avanza hacia el jugador");
    CHECK(fabsf(mxMid - mx0) > 1.0f && fabsf(cMid - level2_meshinst[mi].center[0]) > 1.0f, "las piezas del modelo y su centro de culling siguen al enemigo");
    CHECK(en->dead && G.hidden[mi], "el modelo desaparece al matarte (Destroy)");
    CHECK(en->dead && P.heart.timeToHit <= hb - 0.49f, "al alcanzarlo hace AddHorror (-0.5 al latido) y desaparece");
    printf("       (llegó en %.1f s)\n", frames / 60.0f);

    printf("\n[6] Victoria\n");
    fwd[0] = 0; fwd[2] = 1;
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) if (level2_entities[e].type == ENT_INTERACT) interact(e);
    int done = 0; for (int i = 0; i < LEVEL2_OBJECTIVE_COUNT; i++) done += G.objDone[i];
    CHECK(done == LEVEL2_OBJECTIVE_COUNT && G.result == GAME_WIN, "los 6 objetivos completos -> YouWin");

    printf("\n[7] Muerte\n");
    G.result = GAME_PLAYING; P.heart.timeToHit = 0.2f; step(none, 60 * 6);
    CHECK(G.result == GAME_LOSE, "latido <= 0.3 -> el jugador muere y carga YouLose");
    printf("\n%s (%d fallas)\n", fails ? "HAY FALLAS" : "TODO OK", fails);
    return fails;
}
