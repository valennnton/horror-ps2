// game.h - Lógica de juego del nivel (portada de DoorBehaviour, KeyBehaviour, BateryBehaviour, FlashLightBehaviour,
// InteractObjectBehaviour, TriggerEventBehaviour, EventsBehaviour, EnemyBehaviour y ObjectivesBehaviour de Unity).
#ifndef GAME_H
#define GAME_H

#include "player.h"
#include "engine/audio.h"

#ifdef _EE
#include <gsKit.h>
#include <gsFontM.h>
#endif

enum GameEvent {   // = enum Events de Unity (mismo orden)
    EV_START, EV_OBJECTIVE, EV_SHOW_OBJECTIVES, EV_CLOTILDE, EV_FLASHLIGHT, EV_RETURNFLASHLIGHT, EV_TRAPSKULL,
    EV_BACK_DARK, EV_BACK_DARK_END, EV_MONSTER1, EV_MONSTER2, EV_SKULL1, EV_SKULL2, EV_TRIGGERMADRUGA, EV_MADRUGA,
    EV_BOXS, EV_NOKEY, EV_KIKO, EV_CHAVES, EV_NONE, EV_QUIT
};
enum GameResult { GAME_PLAYING = 0, GAME_WIN = 1, GAME_LOSE = 2 };

#define GAME_MAX_ENT   128
#define GAME_MAX_INST  768
#define GAME_MAX_COLL  512
#define GAME_MAX_OBJ   16
#define GAME_MAX_ENEMY 4
#define GAME_MAX_TIMED 8

struct Game;
struct EntityLink { Game* g; int ent; };

struct EnemyRt {
    int   ent;                        // entidad del nivel (ENT_ENEMY)
    bool  active, waiting, canAttack, inRun, dead;
    float pos[3], yaw, yaw0, waitT;
    AudioSource snd;
    EnemyRt() : ent(-1), active(false), waiting(false), canAttack(false), inRun(false), dead(false), yaw(0), yaw0(0), waitT(0) { pos[0] = pos[1] = pos[2] = 0; }
};

struct Game {
    Player*  player;
    PcmClip* clips; int nclips;

    // eventos
    int   currentEvent;
    float tStart, tBack, fog, heartTimer;      // fog: 0 normal .. 1 oscuridad total
    const char* message;
    bool  wantQuit;
    int   result;
    AudioSource voice, heartSrc, sfx;

    // objetivos (ObjectivesBehaviour)
    bool objDone[GAME_MAX_OBJ];

    // estado por instancia / entidad / collider
    unsigned char hidden[GAME_MAX_INST];
    float ipos[GAME_MAX_INST][3], irot[GAME_MAX_INST][4];   // transform actual (las puertas y los enemigos se mueven)
    float icenter[GAME_MAX_INST][3];                         // centro de culling actual
    unsigned char entState[GAME_MAX_ENT];                    // ver ST_*
    float doorT[GAME_MAX_ENT], doorSign[GAME_MAX_ENT];
    int   doorAnim[GAME_MAX_ENT];             // animación original de Unity por puerta (-1 = giro genérico)
    struct { int kind; float pos[3], rot[4], half[3]; } colliders[GAME_MAX_COLL];

    Interactable inter[GAME_MAX_ENT];
    EntityLink   links[GAME_MAX_ENT];
    EnemyRt      enemy[GAME_MAX_ENEMY]; int nEnemy;
    struct { int refIdx; float t; } timed[GAME_MAX_TIMED]; int nTimed;
};

enum { ST_USED = 1, ST_OPEN = 2, ST_OFF = 4 };   // usado/oculto, puerta abierta, trigger desactivado

void gameInit(Game* g, Player* p, PcmClip* clips, int nclips);
// camPos/camFwd/halfFov: cámara del jugador (para "OnBecameVisible" de los enemigos)
void gameUpdate(Game* g, float dt, const PadInput& in, const float playerPos[3],
                const float camPos[3], const float camFwd[3], float halfFov);
void gameSwitchEvent(Game* g, int ev);
bool gameInstVisible(const Game* g, int inst);
float gameBrightness(const Game* g);                 // 1 normal, 0 oscuridad total (evento BACK_DARK)
#ifdef _EE
void gameHud(Game* g, GSGLOBAL* gs, GSFONTM* font);
#endif
#endif
