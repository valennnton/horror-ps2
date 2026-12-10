// game.cpp - Lógica de juego del nivel 2 (ver game.h). Portada del IL de Assembly-CSharp.dll.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "game.h"
#include "level2_ps2.h"
#include "engine/level2_door_anim.h"

static Game* s_game = 0;

// ---------------------------------------------------------------- utilidades
static float lerpf(float a, float b, float t) { if (t < 0) t = 0; if (t > 1) t = 1; return a + (b - a) * t; }
static PcmClip* clipOf(Game* g, int idx) { return (idx >= 0 && idx < g->nclips && g->clips[idx].frames) ? &g->clips[idx] : 0; }
static void playOn(Game* g, AudioSource& s, int clipIdx, float vol = 1.0f)
{
    PcmClip* c = clipOf(g, clipIdx);
    if (!c) return;                                   // sonido ausente (p. ej. los que estaban en un .resS no convertido)
    s.SetClip(c); s.volume = vol; s.Play();
}
static void setGroup(Game* g, int gs, int gc, bool visible)
{
    if (!g || gs < 0 || gc <= 0 || gs > LEVEL2_GROUP_COUNT ||
        gc > LEVEL2_GROUP_COUNT - gs) return;
    for (int i = 0; i < gc; i++) {
        const int inst = level2_group_idx[gs + i];
        if (inst >= 0 && inst < LEVEL2_MESHINST_COUNT)
            g->hidden[inst] = visible ? 0 : 1;
    }
}
static void setEntityVisible(Game* g, int e, bool v)
{
    if (!g || e < 0 || e >= LEVEL2_ENTITY_COUNT) return;
    setGroup(g, level2_entities[e].groupStart, level2_entities[e].groupCount, v);
}
static void disableCollider(Game* g, int e)
{
    if (!g || e < 0 || e >= LEVEL2_ENTITY_COUNT) return;
    const int c = level2_entities[e].collider;
    if (c >= 0 && c < LEVEL2_COLLIDER_COUNT)
        g->colliders[c].kind = 3;             // 3 = desactivado (collide.h solo bloquea kind 0)
}
static bool insideBox(const float p[3], const LevelCollider& b, float margin)
{
    const float qx = b.rot[0], qy = b.rot[1], qz = b.rot[2], qw = b.rot[3];
    const float R[9] = { 1-2*(qy*qy+qz*qz), 2*(qx*qy-qz*qw), 2*(qx*qz+qy*qw), 2*(qx*qy+qz*qw), 1-2*(qx*qx+qz*qz), 2*(qy*qz-qx*qw),
                         2*(qx*qz-qy*qw), 2*(qy*qz+qx*qw), 1-2*(qx*qx+qy*qy) };
    const float d[3] = { p[0]-b.pos[0], p[1]-b.pos[1], p[2]-b.pos[2] };
    for (int k = 0; k < 3; k++) {
        const float l = R[0*3+k]*d[0] + R[1*3+k]*d[1] + R[2*3+k]*d[2];
        if (fabsf(l) > b.half[k] + margin) return false;
    }
    return true;
}
// Rayo contra una caja orientada. Devuelve distancia (>=0) o -1.
static float rayBox(const float o[3], const float dir[3], const float pos[3], const float rot[4], const float half[3])
{
    const float qx = rot[0], qy = rot[1], qz = rot[2], qw = rot[3];
    const float R[9] = { 1-2*(qy*qy+qz*qz), 2*(qx*qy-qz*qw), 2*(qx*qz+qy*qw), 2*(qx*qy+qz*qw), 1-2*(qx*qx+qz*qz), 2*(qy*qz-qx*qw),
                         2*(qx*qz-qy*qw), 2*(qy*qz+qx*qw), 1-2*(qx*qx+qy*qy) };
    float tmin = 0, tmax = 1e9f;
    for (int k = 0; k < 3; k++) {
        const float lo = R[0*3+k]*(o[0]-pos[0]) + R[1*3+k]*(o[1]-pos[1]) + R[2*3+k]*(o[2]-pos[2]);
        const float ld = R[0*3+k]*dir[0] + R[1*3+k]*dir[1] + R[2*3+k]*dir[2];
        if (fabsf(ld) < 1e-8f) { if (fabsf(lo) > half[k]) return -1; continue; }
        float t1 = (-half[k] - lo) / ld, t2 = (half[k] - lo) / ld;
        if (t1 > t2) { const float t = t1; t1 = t2; t2 = t; }
        if (t1 > tmin) tmin = t1;
        if (t2 < tmax) tmax = t2;
        if (tmin > tmax) return -1;
    }
    return tmin;
}
static float raySphere(const float o[3], const float dir[3], const float c[3], float r)
{
    const float m[3] = { o[0]-c[0], o[1]-c[1], o[2]-c[2] };
    const float b = m[0]*dir[0] + m[1]*dir[1] + m[2]*dir[2];
    const float cc = m[0]*m[0] + m[1]*m[1] + m[2]*m[2] - r*r;
    if (cc > 0 && b > 0) return -1;
    const float disc = b*b - cc;
    if (disc < 0) return -1;
    const float t = -b - sqrtf(disc);
    return t < 0 ? 0 : t;
}

// ---------------------------------------------------------------- objetivos
static void setNewObjective(Game* g, int index)                 // ObjectivesBehaviour.setNewObjective (índice base 1)
{
    if (index >= 1 && index <= GAME_MAX_OBJ) g->objDone[index - 1] = true;
    bool all = true;
    for (int i = 0; i < LEVEL2_OBJECTIVE_COUNT; i++) if (!g->objDone[i]) all = false;   // CheckEndGame
    if (all) { g->result = GAME_WIN; }                                                   // Application.LoadLevel("YouWin")
}

// ---------------------------------------------------------------- interacción (SendMessage "Interact")
static void onInteract(void* ud)
{
    EntityLink* l = (EntityLink*)ud;
    if (!l || !l->g || !l->g->player || l->ent < 0 || l->ent >= LEVEL2_ENTITY_COUNT) return;
    Game* g = l->g; const int e = l->ent;
    const LevelEntity& E = level2_entities[e];
    Player& P = *g->player;
    if (g->entState[e] & (ST_USED | ST_OPEN)) return;
    switch (E.type)
    {
    case ENT_DOOR: {                                            // DoorBehaviour.OpenDoor
        const bool needKey = E.p[0] != 0;
        if ((needKey && P.haveKey) || !needKey) {
            g->entState[e] |= ST_OPEN; g->doorT[e] = 0.0f;
            disableCollider(g, e);
            playOn(g, g->sfx, E.clip);
            if (needKey) P.haveKey = false;
            // elige hacia qué lado gira: el que aleja la hoja del jugador
            float cx = 0, cz = 0; int n = 0;
            if (E.groupStart >= 0 && E.groupCount > 0 &&
                E.groupStart <= LEVEL2_GROUP_COUNT &&
                E.groupCount <= LEVEL2_GROUP_COUNT - E.groupStart) {
                for (int i = 0; i < E.groupCount; i++) {
                    const int inst = level2_group_idx[E.groupStart + i];
                    if (inst < 0 || inst >= LEVEL2_MESHINST_COUNT) continue;
                    cx += level2_meshinst[inst].center[0];
                    cz += level2_meshinst[inst].center[2];
                    ++n;
                }
            }
            if (n) { cx /= n; cz /= n; }
            const float dx = cx - E.pos[0], dz = cz - E.pos[2];
            float best = -1, sign = 1;
            for (int s = -1; s <= 1; s += 2) {
                const float a = s * 1.5708f, c = cosf(a), sn = sinf(a);
                const float nx = E.pos[0] + dx * c + dz * sn, nz = E.pos[2] - dx * sn + dz * c;
                const float d = (nx - P.cam.position.x) * (nx - P.cam.position.x) + (nz - P.cam.position.z) * (nz - P.cam.position.z);
                if (d > best) { best = d; sign = (float)s; }
            }
            g->doorSign[e] = sign;
        } else if (needKey && !P.haveKey) {
            gameSwitchEvent(g, EV_NOKEY);
        }
        break; }
    case ENT_BATTERY:                                           // BateryBehaviour.Interact
        if (P.handLanternaActive) {
            playOn(g, g->sfx, E.clip);
            setEntityVisible(g, e, false); disableCollider(g, e); g->entState[e] |= ST_USED;
            P.chargeFlashLight += E.p[0];
            if (P.chargeFlashLight > 100.0f) P.chargeFlashLight = 100.0f;
            P.hudFlashLight.SetValueBar(P.chargeFlashLight);
        }
        break;
    case ENT_KEY:                                               // KeyBehaviour.Interact
        playOn(g, g->sfx, E.clip);
        setEntityVisible(g, e, false); disableCollider(g, e); g->entState[e] |= ST_USED;
        P.haveKey = true;
        break;
    case ENT_INTERACT:                                          // InteractObjectBehaviour.Interact
        playOn(g, g->sfx, E.clip);
        setEntityVisible(g, e, false); disableCollider(g, e); g->entState[e] |= ST_USED;
        setNewObjective(g, (int)E.p[0]);
        break;
    case ENT_FLASHLIGHT:                                        // FlashLightBehaviour.Interact
        playOn(g, g->sfx, E.clip);
        P.handLanternaActive = true;
        setEntityVisible(g, e, false); disableCollider(g, e); g->entState[e] |= ST_USED;
        P.hudFlashLight.SetValueBar(P.chargeFlashLight);
        setNewObjective(g, 1);
        gameSwitchEvent(g, EV_FLASHLIGHT);
        break;
    default: break;                                             // ENT_DRAGGABLE: solo muestra la manito (sin física)
    }
}

static Interactable* hookRaycast(const Vec3& o, const Vec3& d, float maxDist)
{
    Game* g = s_game; if (!g) return 0;
    const float org[3] = { o.x, o.y, o.z }, dir[3] = { d.x, d.y, d.z };
    int best = -1; float bt = maxDist;
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        const LevelEntity& E = level2_entities[e];
        if (E.type != ENT_DOOR && E.type != ENT_BATTERY && E.type != ENT_KEY && E.type != ENT_INTERACT &&
            E.type != ENT_FLASHLIGHT && E.type != ENT_DRAGGABLE) continue;
        if (g->entState[e] & (ST_USED | ST_OPEN)) continue;
        float t;
        if (E.collider >= 0 && E.collider < LEVEL2_COLLIDER_COUNT)
            t = rayBox(org, dir, g->colliders[E.collider].pos, g->colliders[E.collider].rot, g->colliders[E.collider].half);
        else
            t = raySphere(org, dir, E.pos, E.radius);
        if (t >= 0 && t < bt) { bt = t; best = e; }
    }
    if (best < 0) return 0;
    for (int c = 0; c < LEVEL2_COLLIDER_COUNT; c++) {                // una pared sólida delante tapa el objeto
        if (g->colliders[c].kind != 0 || c == level2_entities[best].collider) continue;
        const float t = rayBox(org, dir, g->colliders[c].pos, g->colliders[c].rot, g->colliders[c].half);
        if (t < 0 || t >= bt - 0.05f) continue;
        const float hit[3] = { org[0] + dir[0]*bt, org[1] + dir[1]*bt, org[2] + dir[2]*bt };
        LevelCollider b; b.kind = 0;
        for (int k = 0; k < 3; k++) { b.pos[k] = g->colliders[c].pos[k]; b.half[k] = g->colliders[c].half[k]; }
        for (int k = 0; k < 4; k++) b.rot[k] = g->colliders[c].rot[k];
        if (!insideBox(hit, b, 0.15f)) return 0;       // si el objeto apoya dentro de la caja aproximada de un mueble, no cuenta como pared
    }
    return &g->inter[best];
}
static void hookLoadLevel(const char* name)
{
    if (!s_game) return;
    if (!strcmp(name, "YouWin")) s_game->result = GAME_WIN;
    else if (!strcmp(name, "YouLose")) s_game->result = GAME_LOSE;
}
static int  hookCountLights() { int n = 0; for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) n += level2_entities[e].type == ENT_WIN_LIGHT; return n; }
static void hookQuit() { if (s_game) gameSwitchEvent(s_game, EV_QUIT); }

// ---------------------------------------------------------------- init
void gameInit(Game* g, Player* p, PcmClip* clips, int nclips)
{
    s_game = g;
    memset(g->hidden, 0, sizeof g->hidden); memset(g->entState, 0, sizeof g->entState);
    memset(g->objDone, 0, sizeof g->objDone); memset(g->doorT, 0, sizeof g->doorT);
    for (int e = 0; e < GAME_MAX_ENT; ++e) g->doorAnim[e] = -1;
    for (int i = 0; i < LEVEL2_DOOR_ANIM_COUNT; ++i) {
        const int e = level2_door_anims[i].entity;
        if (e >= 0 && e < LEVEL2_ENTITY_COUNT) g->doorAnim[e] = i;
    }
    g->player = p; g->clips = clips; g->nclips = nclips;
    g->currentEvent = EV_START; g->tStart = g->tBack = g->fog = g->heartTimer = 0;
    g->message = ""; g->wantQuit = false; g->result = GAME_PLAYING; g->nEnemy = 0; g->nTimed = 0;
    for (int i = 0; i < LEVEL2_MESHINST_COUNT; i++) {
        for (int k = 0; k < 3; k++) g->ipos[i][k] = level2_meshinst[i].pos[k];
        for (int k = 0; k < 4; k++) g->irot[i][k] = level2_meshinst[i].rot[k];
        for (int k = 0; k < 3; k++) g->icenter[i][k] = level2_meshinst[i].center[k];
        g->hidden[i] = level2_meshinst[i].flags & 1;
    }
    for (int c = 0; c < LEVEL2_COLLIDER_COUNT; c++) {
        g->colliders[c].kind = level2_colliders[c].kind;
        for (int k = 0; k < 3; k++) { g->colliders[c].pos[k] = level2_colliders[c].pos[k]; g->colliders[c].half[k] = level2_colliders[c].half[k]; }
        for (int k = 0; k < 4; k++) g->colliders[c].rot[k] = level2_colliders[c].rot[k];
    }
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        g->links[e].g = g; g->links[e].ent = e;
        g->inter[e].isDraggable = level2_entities[e].type == ENT_DRAGGABLE;
        g->inter[e].onInteract = onInteract; g->inter[e].userData = &g->links[e];
        if (level2_entities[e].type == ENT_ENEMY && g->nEnemy < GAME_MAX_ENEMY) {
            EnemyRt& r = g->enemy[g->nEnemy++]; r = EnemyRt();
            r.ent = e; for (int k = 0; k < 3; k++) r.pos[k] = level2_entities[e].pos[k];
            { const float* q = level2_entities[e].rot; r.yaw0 = r.yaw = atan2f(2*(q[0]*q[2] + q[3]*q[1]), 1 - 2*(q[0]*q[0] + q[1]*q[1])); }   // hacia dónde mira en la escena
            r.snd.loop = true; r.snd.mute = true; audioRegister(&r.snd);
        }
    }
    // EventsBehaviour.Start: todo lo de los sustos empieza oculto/desactivado
    for (int r = 0; r < REF_COUNT; r++) if (r != REF_TRIGGER_MADRUGA) setGroup(g, level2_refs[r].groupStart, level2_refs[r].groupCount, false);
    if (level2_refs[REF_TRIGGER_MADRUGA].entity >= 0) g->entState[level2_refs[REF_TRIGGER_MADRUGA].entity] |= ST_OFF;
    p->heart.timeToHit = LEVEL2_HEART_TIME_TO_HIT;
    p->hooks.raycastInteract = hookRaycast; p->hooks.loadLevel = hookLoadLevel;
    p->hooks.countLights = hookCountLights;  p->hooks.switchEventQuit = hookQuit;
    audioRegister(&g->voice); audioRegister(&g->heartSrc); audioRegister(&g->sfx);
}

void gameSwitchEvent(Game* g, int ev) { g->currentEvent = ev; }
bool gameInstVisible(const Game* g, int i) { return g && i >= 0 && i < LEVEL2_MESHINST_COUNT && !g->hidden[i]; }
float gameBrightness(const Game* g) { const float b = 1.0f - g->fog; return b < 0.02f ? 0.02f : b; }

// ---------------------------------------------------------------- EventsBehaviour.EventMachine
static void scare(Game* g, int ref, float heart)                // activa un objeto 2 s (DestroyAfterTime) + sonido + latido
{
    setGroup(g, level2_refs[ref].groupStart, level2_refs[ref].groupCount, true);
    if (g->nTimed < GAME_MAX_TIMED) { g->timed[g->nTimed].refIdx = ref; g->timed[g->nTimed].t = 2.0f; g->nTimed++; }
    playOn(g, g->voice, LEVEL2_CLIP_SUSTO);
    g->player->heart.timeToHit -= heart;
    gameSwitchEvent(g, EV_NONE);
}

// Mueve y gira las piezas del modelo del enemigo (están horneadas en la pose de la escena) con el enemigo.
static void applyEnemyTransform(Game* g, const EnemyRt& r)
{
    if (!g || r.ent < 0 || r.ent >= LEVEL2_ENTITY_COUNT) return;
    const LevelEntity& E = level2_entities[r.ent];
    if (E.groupStart < 0 || E.groupCount <= 0 ||
        E.groupStart > LEVEL2_GROUP_COUNT ||
        E.groupCount > LEVEL2_GROUP_COUNT - E.groupStart) return;
    const float d = r.yaw - r.yaw0, c = cosf(d), s = sinf(d);
    const float qy[4] = { 0, sinf(d * 0.5f), 0, cosf(d * 0.5f) };
    for (int i = 0; i < E.groupCount; i++) {
        const int m = level2_group_idx[E.groupStart + i];
        if (m < 0 || m >= LEVEL2_MESHINST_COUNT) continue;
        const LevelMeshInst& L = level2_meshinst[m];
        float rx = L.pos[0] - E.pos[0], rz = L.pos[2] - E.pos[2];
        g->ipos[m][0] = r.pos[0] + rx * c + rz * s; g->ipos[m][2] = r.pos[2] - rx * s + rz * c; g->ipos[m][1] = L.pos[1];
        rx = L.center[0] - E.pos[0]; rz = L.center[2] - E.pos[2];
        g->icenter[m][0] = r.pos[0] + rx * c + rz * s; g->icenter[m][2] = r.pos[2] - rx * s + rz * c; g->icenter[m][1] = L.center[1];
        const float* q = L.rot;
        g->irot[m][0] = qy[3]*q[0] + qy[0]*q[3] + qy[1]*q[2] - qy[2]*q[1];
        g->irot[m][1] = qy[3]*q[1] - qy[0]*q[2] + qy[1]*q[3] + qy[2]*q[0];
        g->irot[m][2] = qy[3]*q[2] + qy[0]*q[1] - qy[1]*q[0] + qy[2]*q[3];
        g->irot[m][3] = qy[3]*q[3] - qy[0]*q[0] - qy[1]*q[1] - qy[2]*q[2];
    }
}

static void activateEnemy(Game* g, int ref)
{
    const int ent = level2_refs[ref].entity;
    for (int i = 0; i < g->nEnemy; i++) if (g->enemy[i].ent == ent && !g->enemy[i].dead) {
        g->enemy[i].active = true;
        setEntityVisible(g, ent, true); applyEnemyTransform(g, g->enemy[i]);      // SetActiveRecursively(true)
    }
    gameSwitchEvent(g, EV_NONE);
}
static void eventMachine(Game* g, float dt, const PadInput& in)
{
    Player& P = *g->player;
    switch (g->currentEvent) {
    case EV_START:
        P.enabled = false; P.footsteps.mute = true;
        if (in.skipIntro) { P.enabled = true; P.footsteps.mute = false; gameSwitchEvent(g, EV_NONE); break; }
        g->tStart += dt;
        if (g->tStart > LEVEL2_TIME_TO_START) { gameSwitchEvent(g, EV_OBJECTIVE); playOn(g, g->voice, LEVEL2_CLIP_SPEAK_OBJECTIVE); }
        break;
    case EV_OBJECTIVE:
        if (in.skipIntro) { P.enabled = true; P.footsteps.mute = false; gameSwitchEvent(g, EV_NONE); }
        else if (!g->voice.isPlaying()) gameSwitchEvent(g, EV_SHOW_OBJECTIVES);
        break;
    case EV_SHOW_OBJECTIVES:
        g->message = "Aperte SELECT para mostrar os objetivos!";
        if (in.objectives || in.skipIntro) { P.enabled = true; P.footsteps.mute = false; gameSwitchEvent(g, EV_NONE); }
        break;
    case EV_CLOTILDE:  playOn(g, g->voice, LEVEL2_CLIP_CLOTILDE); gameSwitchEvent(g, EV_NONE); break;
    case EV_FLASHLIGHT:
        g->message = "Aperte QUADRADO para ligar a lanterna"; gameSwitchEvent(g, EV_RETURNFLASHLIGHT); break;
    case EV_RETURNFLASHLIGHT:
        if (in.flashlight) { gameSwitchEvent(g, EV_NONE); playOn(g, g->voice, LEVEL2_CLIP_LANTERNA); }
        break;
    case EV_TRAPSKULL:
        playOn(g, g->voice, LEVEL2_CLIP_SUSTO); P.heart.timeToHit -= 0.2f; gameSwitchEvent(g, EV_NONE); break;
    case EV_BACK_DARK:                                          // la escena se va a negro y el jugador queda mirando a 90 grados
        g->tBack += dt; g->fog = lerpf(g->fog, 1.0f, g->tBack);
        if (g->tBack > LEVEL2_TIME_TO_BACK) { P.yaw = 1.5708f; g->tBack = 0; gameSwitchEvent(g, EV_BACK_DARK_END); }
        break;
    case EV_BACK_DARK_END:
        g->tBack += dt; g->fog = lerpf(g->fog, 0.0f, g->tBack);
        if (g->tBack > LEVEL2_TIME_TO_BACK) { g->tBack = 0; gameSwitchEvent(g, EV_NONE); }
        break;
    case EV_MONSTER1: activateEnemy(g, REF_MONSTER1); break;
    case EV_MONSTER2: activateEnemy(g, REF_MONSTER2); break;
    case EV_TRIGGERMADRUGA:
        if (level2_refs[REF_TRIGGER_MADRUGA].entity >= 0) g->entState[level2_refs[REF_TRIGGER_MADRUGA].entity] &= ~ST_OFF;
        gameSwitchEvent(g, EV_NONE); break;
    case EV_MADRUGA: scare(g, REF_MADRUGA, 0.3f); break;
    case EV_SKULL1:  scare(g, REF_SKULL1, 0.2f);  break;
    case EV_SKULL2:  scare(g, REF_SKULL2, 0.2f);  break;
    case EV_KIKO:    scare(g, REF_KIKO, 0.3f);    break;
    case EV_CHAVES:  scare(g, REF_CHAVES, 0.3f);  break;
    case EV_BOXS:    playOn(g, g->voice, LEVEL2_CLIP_SPEAK_GATE); gameSwitchEvent(g, EV_NONE); break;
    case EV_NOKEY:
        if (!g->voice.isPlaying()) { playOn(g, g->voice, LEVEL2_CLIP_SPEAK_NOKEY); gameSwitchEvent(g, EV_NONE); }
        break;
    case EV_QUIT:
        g->message = "Deseja sair? X = sim / O = nao";
        if (in.confirm) g->wantQuit = true; else if (in.cancel) gameSwitchEvent(g, EV_NONE);
        break;
    case EV_NONE: g->message = ""; break;
    }
}

// ---------------------------------------------------------------- TriggerEventBehaviour.OnTriggerEnter
static void updateTriggers(Game* g, const float pp[3])
{
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        const LevelEntity& E = level2_entities[e];
        if (E.type != ENT_TRIGGER_EVENT || (g->entState[e] & (ST_USED | ST_OFF)) ||
            E.collider < 0 || E.collider >= LEVEL2_COLLIDER_COUNT) continue;
        LevelCollider b; b.kind = 2;
        for (int k = 0; k < 3; k++) { b.pos[k] = g->colliders[E.collider].pos[k]; b.half[k] = g->colliders[E.collider].half[k]; }
        for (int k = 0; k < 4; k++) b.rot[k] = g->colliders[E.collider].rot[k];
        if (!insideBox(pp, b, 0.3f)) continue;
        gameSwitchEvent(g, (int)E.p[0]);
        g->entState[e] |= ST_USED;                                 // evento 6 destruye el objeto, los demás desactivan su collider: ambos son de un solo uso
    }
}

// ---------------------------------------------------------------- puertas (la animación de Unity se aproxima con un giro de 90 grados)
static void updateDoors(Game* g, float dt)
{
    for (int e = 0; e < LEVEL2_ENTITY_COUNT; e++) {
        const LevelEntity& E = level2_entities[e];
        if (E.type != ENT_DOOR || !(g->entState[e] & ST_OPEN)) continue;

        const int ai = g->doorAnim[e];
        if (ai >= 0 && ai < LEVEL2_DOOR_ANIM_COUNT) {
            const LevelDoorAnim& A = level2_door_anims[ai];
            if (!(A.duration > 0.0f) || !isfinite(A.duration) ||
                A.pivot[0] != A.pivot[0] || A.pivot[1] != A.pivot[1] || A.pivot[2] != A.pivot[2])
                continue;
            if (g->doorT[e] >= A.duration) continue;
            g->doorT[e] += dt;
            if (g->doorT[e] > A.duration) g->doorT[e] = A.duration;
            int frame = (int)(g->doorT[e] / A.duration * (LEVEL2_DOOR_FRAMES - 1) + 0.5f);
            if (frame < 0) frame = 0;
            if (frame >= LEVEL2_DOOR_FRAMES) frame = LEVEL2_DOOR_FRAMES - 1;

            const float angle = (float)level2_door_sign[ai] *
                                ((float)level2_door_angle[frame] * 0.0001f);
            const float cs = cosf(angle), sn = sinf(angle);
            const float qy[4] = { 0.0f, sinf(angle * 0.5f), 0.0f, cosf(angle * 0.5f) };
            if (E.groupStart < 0 || E.groupCount <= 0 ||
                E.groupStart > LEVEL2_GROUP_COUNT ||
                E.groupCount > LEVEL2_GROUP_COUNT - E.groupStart) continue;
            for (int i = 0; i < E.groupCount; i++) {
                const int m = level2_group_idx[E.groupStart + i];
                if (m < 0 || m >= LEVEL2_MESHINST_COUNT) continue;
                const LevelMeshInst& L = level2_meshinst[m];
                const float dx = L.pos[0] - A.pivot[0];
                const float dy = L.pos[1] - A.pivot[1];
                const float dz = L.pos[2] - A.pivot[2];
                g->ipos[m][0] = A.pivot[0] + dx * cs + dz * sn;
                g->ipos[m][1] = A.pivot[1] + dy;
                g->ipos[m][2] = A.pivot[2] - dx * sn + dz * cs;

                const float* q = L.rot;
                g->irot[m][0] = qy[3]*q[0] + qy[0]*q[3] + qy[1]*q[2] - qy[2]*q[1];
                g->irot[m][1] = qy[3]*q[1] - qy[0]*q[2] + qy[1]*q[3] + qy[2]*q[0];
                g->irot[m][2] = qy[3]*q[2] + qy[0]*q[1] - qy[1]*q[0] + qy[2]*q[3];
                g->irot[m][3] = qy[3]*q[3] - qy[0]*q[0] - qy[1]*q[1] - qy[2]*q[2];

                const float cx = L.center[0] - A.pivot[0];
                const float cy = L.center[1] - A.pivot[1];
                const float cz = L.center[2] - A.pivot[2];
                g->icenter[m][0] = A.pivot[0] + cx * cs + cz * sn;
                g->icenter[m][1] = A.pivot[1] + cy;
                g->icenter[m][2] = A.pivot[2] - cx * sn + cz * cs;
            }
            continue;
        }

        // Respaldo para puertas que no tengan una curva original.
        if (g->doorT[e] >= 1.0f) continue;
        g->doorT[e] += dt / 0.8f;
        if (g->doorT[e] > 1.0f) g->doorT[e] = 1.0f;
        const float t = g->doorT[e], ease = t * t * (3 - 2 * t);
        const float a = g->doorSign[e] * 1.5708f * ease, cs = cosf(a), sn = sinf(a);
        const float qy[4] = { 0, sinf(a * 0.5f), 0, cosf(a * 0.5f) };
        if (E.groupStart < 0 || E.groupCount <= 0 ||
            E.groupStart > LEVEL2_GROUP_COUNT ||
            E.groupCount > LEVEL2_GROUP_COUNT - E.groupStart) continue;
        for (int i = 0; i < E.groupCount; i++) {
            const int m = level2_group_idx[E.groupStart + i];
            if (m < 0 || m >= LEVEL2_MESHINST_COUNT) continue;
            const float dx = level2_meshinst[m].pos[0] - E.pos[0];
            const float dz = level2_meshinst[m].pos[2] - E.pos[2];
            g->ipos[m][0] = E.pos[0] + dx * cs + dz * sn;
            g->ipos[m][2] = E.pos[2] - dx * sn + dz * cs;
            g->ipos[m][1] = level2_meshinst[m].pos[1];
            const float cx = level2_meshinst[m].center[0] - E.pos[0];
            const float cz = level2_meshinst[m].center[2] - E.pos[2];
            g->icenter[m][0] = E.pos[0] + cx * cs + cz * sn;
            g->icenter[m][2] = E.pos[2] - cx * sn + cz * cs;
            const float* q = level2_meshinst[m].rot;
            g->irot[m][0] = qy[3]*q[0] + qy[0]*q[3] + qy[1]*q[2] - qy[2]*q[1];
            g->irot[m][1] = qy[3]*q[1] - qy[0]*q[2] + qy[1]*q[3] + qy[2]*q[0];
            g->irot[m][2] = qy[3]*q[2] + qy[0]*q[1] - qy[1]*q[0] + qy[2]*q[3];
            g->irot[m][3] = qy[3]*q[3] - qy[0]*q[0] - qy[1]*q[1] - qy[2]*q[2];
        }
    }
}

// ---------------------------------------------------------------- EnemyBehaviour.Update
static bool inCone(const float cam[3], const float fwd[3], const float p[3], float halfFov)
{
    const float v[3] = { p[0]-cam[0], p[1]-cam[1], p[2]-cam[2] };
    const float d = sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
    if (d < 1.0f) return true;
    return (v[0]*fwd[0] + v[1]*fwd[1] + v[2]*fwd[2]) / d > cosf(halfFov + 0.25f);
}
static void moveEnemy(Game* g, EnemyRt& r, float dx, float dz)
{
    // colisión simple contra las cajas sólidas (círculo de 0.5 m)
    float p[3] = { r.pos[0] + dx, r.pos[1], r.pos[2] + dz };
    for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < LEVEL2_COLLIDER_COUNT; i++) {
        const auto& b = g->colliders[i]; if (b.kind != 0) continue;
        const float qx = b.rot[0], qy = b.rot[1], qz = b.rot[2], qw = b.rot[3];
        const float R[9] = { 1-2*(qy*qy+qz*qz), 2*(qx*qy-qz*qw), 2*(qx*qz+qy*qw), 2*(qx*qy+qz*qw), 1-2*(qx*qx+qz*qz), 2*(qy*qz-qx*qw),
                             2*(qx*qz-qy*qw), 2*(qy*qz+qx*qw), 1-2*(qx*qx+qy*qy) };
        const float ey = fabsf(R[3])*b.half[0] + fabsf(R[4])*b.half[1] + fabsf(R[5])*b.half[2];
        if (b.pos[1] + ey <= p[1] - 0.9f + 0.5f || b.pos[1] - ey >= p[1] + 0.9f) continue;
        const float d0 = p[0]-b.pos[0], d1 = p[1]-b.pos[1], d2 = p[2]-b.pos[2];
        const float l[3] = { R[0]*d0+R[3]*d1+R[6]*d2, R[1]*d0+R[4]*d1+R[7]*d2, R[2]*d0+R[5]*d1+R[8]*d2 };
        float diff[3], dd = 0;
        for (int k = 0; k < 3; k++) { const float c = fmaxf(-b.half[k], fminf(b.half[k], l[k])); diff[k] = l[k]-c; dd += diff[k]*diff[k]; }
        if (dd >= 0.25f || dd < 1e-8f) continue;
        const float d = sqrtf(dd), pen = 0.5f - d;
        const float nx = R[0]*diff[0]/d + R[1]*diff[1]/d + R[2]*diff[2]/d, nz = R[6]*diff[0]/d + R[7]*diff[1]/d + R[8]*diff[2]/d;
        const float h = sqrtf(nx*nx + nz*nz); if (h < 0.3f) continue;
        p[0] += nx / h * pen; p[2] += nz / h * pen;
    }
    r.pos[0] = p[0]; r.pos[2] = p[2];
}
static void updateEnemies(Game* g, float dt, const float pp[3], const float cam[3], const float fwd[3], float halfFov)
{
    Player& P = *g->player;
    for (int i = 0; i < g->nEnemy; i++) {
        EnemyRt& r = g->enemy[i];
        if (!r.active || r.dead) { r.snd.mute = true; continue; }
        const LevelEntity& E = level2_entities[r.ent];
        const float kill = E.p[0], attack = E.p[1], detect = E.p[2], mult = E.p[3], speed = E.p[4], waitAfter = E.p[6], lampOff = E.p[7];
        // OnBecameVisible / OnBecameInvisible
        if (inCone(cam, fwd, r.pos, halfFov)) r.canAttack = true; else if (!r.inRun) r.canAttack = false;
        if (!r.canAttack) { r.snd.mute = true; continue; }
        const float distOff = P.lightFlash.enabled ? 0.0f : lampOff;      // con la linterna apagada te "ven" desde menos distancia
        const float dx = pp[0] - r.pos[0], dy = pp[1] - r.pos[1], dz = pp[2] - r.pos[2];
        const float real = sqrtf(dx*dx + dy*dy + dz*dz), dist = real + distOff;
        if (real < kill && !r.waiting) {                                   // te alcanzó: susto y desaparece
            P.AddHorror(); r.waiting = true; r.dead = true; r.active = false; r.snd.mute = true;
            setEntityVisible(g, r.ent, false); continue;                       // Destroy(gameObject)
        }
        if (r.waiting) { r.waitT += dt; if (r.waitT > waitAfter) { r.waiting = false; r.waitT = 0; } }
        float dirWalk = 0;
        if (dist <= detect && !r.waiting) { r.yaw = atan2f(dx, dz); dirWalk = 1; }   // LookAt(player)
        float v = speed;
        if (dist < attack && !r.waiting) { v = speed * mult; r.inRun = true; } else r.inRun = false;
        if (dirWalk > 0) moveEnemy(g, r, sinf(r.yaw) * v * dt, cosf(r.yaw) * v * dt);
        applyEnemyTransform(g, r);
        // sonido de pasos del monstruo (la versión "caminar" puede faltar: se usa la de correr)
        PcmClip* c = clipOf(g, r.inRun ? LEVEL2_CLIP_MONSTER_RUN : (LEVEL2_CLIP_MONSTER_WALK >= 0 ? LEVEL2_CLIP_MONSTER_WALK : LEVEL2_CLIP_MONSTER_RUN));
        if (c && r.snd.clip != c) { r.snd.SetClip(c); r.snd.Play(); }
        r.snd.mute = dirWalk == 0;
        float vol = 1.0f - real / 30.0f; r.snd.volume = vol < 0 ? 0 : vol;
    }
}

// ---------------------------------------------------------------- frame
void gameUpdate(Game* g, float dt, const PadInput& in, const float pp[3], const float cam[3], const float fwd[3], float halfFov)
{
    eventMachine(g, dt, in);
    if (g->player->enabled || g->currentEvent != EV_START) {
        updateTriggers(g, pp);
        updateDoors(g, dt);
        updateEnemies(g, dt, pp, cam, fwd, halfFov);
    }
    for (int i = 0; i < g->nTimed; i++) {                              // DestroyAfterTimeBehaviour
        g->timed[i].t -= dt;
        if (g->timed[i].t <= 0) {
            const int r = g->timed[i].refIdx; setGroup(g, level2_refs[r].groupStart, level2_refs[r].groupCount, false);
            g->timed[i] = g->timed[--g->nTimed]; i--;
        }
    }
    g->heartTimer += dt;                                               // HeartHudBehaviour: latido cada timeToHit segundos
    if (g->heartTimer > g->player->heart.timeToHit) { g->heartTimer = 0; playOn(g, g->heartSrc, LEVEL2_CLIP_HEART, 0.7f); }
}

#ifdef _EE
void gameHud(Game* g, GSGLOBAL* gs, GSFONTM* font)
{
    const u64 white = GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x00), red = GS_SETREG_RGBAQ(0xFF, 0x30, 0x30, 0x80, 0x00);
    char buf[64];
    if (g->message[0]) gsKit_fontm_print_scaled(gs, font, 40.0f, (float)(gs->Height - 60), 3, 0.8f, white, g->message);
    if (g->player->handLanternaActive) {
        snprintf(buf, sizeof buf, "Bateria: %d%%", (int)g->player->chargeFlashLight);
        gsKit_fontm_print_scaled(gs, font, 20.0f, 10.0f, 3, 0.7f, white, buf);
    }
    if (g->player->haveKey) gsKit_fontm_print_scaled(gs, font, 20.0f, 34.0f, 3, 0.7f, white, "Chave");
    if (g->player->objectives.visible) {                                // papel de objetivos
        int done = 0; for (int i = 0; i < LEVEL2_OBJECTIVE_COUNT; i++) done += g->objDone[i];
        snprintf(buf, sizeof buf, "OBJETIVOS %d/%d", done, LEVEL2_OBJECTIVE_COUNT);
        gsKit_fontm_print_scaled(gs, font, 200.0f, 120.0f, 3, 0.9f, white, buf);
        for (int i = 0; i < LEVEL2_OBJECTIVE_COUNT; i++) {
            snprintf(buf, sizeof buf, "[%c] objetivo %d", g->objDone[i] ? 'x' : ' ', i + 1);
            gsKit_fontm_print_scaled(gs, font, 200.0f, 150.0f + 26.0f * i, 3, 0.8f, white, buf);
        }
    }
    if (g->result == GAME_WIN)  gsKit_fontm_print_scaled(gs, font, 180.0f, 200.0f, 4, 1.2f, white, "VOCE VENCEU - START");
    if (g->result == GAME_LOSE) gsKit_fontm_print_scaled(gs, font, 180.0f, 200.0f, 4, 1.2f, red, "VOCE PERDEU - START");
}
#endif
