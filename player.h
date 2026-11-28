// player.h
// Port de PlayerBehaviour (Unity) a C++ para PS2 usando PS2SDK + gsKit + libpad + audsrv.
//
// En PS2 no existe MonoBehaviour, GameObject, Physics, AudioSource, etc.
// Por eso acá hay "mini-versiones" de esas cosas (structs simples) y una tabla de
// "hooks" (punteros a funciones) para que el resto de tu motor se conecte con el jugador.

#ifndef PLAYER_H
#define PLAYER_H

#include <tamtypes.h>
#include <math.h>
#include <gsKit.h>
#include <gsFontM.h>   // si tu versión del SDK no lo encuentra, probá <gsToolkit.h> o <gsFont.h>
#include <audsrv.h>

// ---------------------------------------------------------------------------
// Tipos básicos (reemplazan a Vector3 de Unity)
// ---------------------------------------------------------------------------
struct Vec3 {
    float x, y, z;
    Vec3() : x(0.0f), y(0.0f), z(0.0f) {}
    Vec3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
    float magnitude() const { return sqrtf(x * x + y * y + z * z); }
    bool  isZero() const { return x == 0.0f && y == 0.0f && z == 0.0f; }
};

// ---------------------------------------------------------------------------
// Audio (reemplaza a AudioClip / AudioSource con audsrv)
// ---------------------------------------------------------------------------
struct Clip {
    audsrv_adpcm_t adpcm;   // sonido ya cargado con audsrv_load_adpcm()
    float          length;  // duración en segundos (para repetir el loop)
    Clip() : length(0.0f) {}
};

struct AudioSource {
    Clip* clip;
    bool  mute;
    bool  loop;
    float volume;
    bool  started;
    float timer;

    AudioSource() : clip(0), mute(false), loop(true), volume(1.0f), started(false), timer(0.0f) {}

    void SetClip(Clip* c);    // cambia el clip
    void Play();              // reproduce el clip actual ahora mismo
    void Tick(float dt);      // mantiene el loop (se llama una vez por frame)
};

// ---------------------------------------------------------------------------
// Mini-componentes que Unity daba gratis
// ---------------------------------------------------------------------------
struct Camera {
    Vec3  position;
    Vec3  forward;
    float fieldOfView;
    Camera() : forward(0.0f, 0.0f, 1.0f), fieldOfView(60.0f) {}
};

struct Light      { bool enabled; Light() : enabled(false) {} };
struct Renderer   { bool enabled; Renderer() : enabled(false) {} };

struct Animation {
    bool playing;
    Animation() : playing(false) {}
    void Play() { playing = true; }
    void Stop() { playing = false; }
    bool isPlaying() const { return playing; }
};

struct HudBar {                       // HudFLashLightBehaviour
    bool  active;
    float value;
    HudBar() : active(false), value(0.0f) {}
    void SetValueBar(float v) { value = v; }
};

struct HeartHud { float timeToHit; HeartHud() : timeToHit(3.0f) {} };  // ajustá al valor de tu escena

struct ObjectivesUI {                 // ObjectivesBehaviour
    bool visible;
    ObjectivesUI() : visible(false) {}
    void ShowObjectives() { visible = true; }
    void HideObjectives() { visible = false; }
};

struct Rigidbody {                    // la linterna que se cae al morir
    bool detachedFromParent;
    bool isTrigger;
    bool isKinematic;
    bool useGravity;
    Rigidbody() : detachedFromParent(false), isTrigger(true), isKinematic(true), useGravity(false) {}
};

struct CharacterMotor {
    struct { float maxForwardSpeed; } movement;
    Vec3 inputMoveDirection;
    bool inputJump;
    bool canControl;
    CharacterMotor() : inputJump(false), canControl(true) { movement.maxForwardSpeed = 3.0f; }
};

// Objeto con el que se puede interactuar (los que tenían tag "Interact")
struct Interactable {
    bool  isDraggable;                // equivalente a tener DragRigidbody
    void (*onInteract)(void* userData);
    void* userData;
    Interactable() : isDraggable(false), onInteract(0), userData(0) {}
};

// ---------------------------------------------------------------------------
// Hooks: el jugador le pide cosas al resto del juego a través de estas funciones
// ---------------------------------------------------------------------------
struct PlayerHooks {
    // Lanza un rayo desde la cámara; devuelve el Interactable golpeado o NULL
    Interactable* (*raycastInteract)(const Vec3& origin, const Vec3& dir, float maxDist);
    void (*loadLevel)(const char* name);   // Application.LoadLevel
    int  (*countLights)();                 // FindObjectsOfType(WinGameBehaviour).Length
    void (*switchEventQuit)();             // events.SwitchEvent(Events.QUIT)
    PlayerHooks() : raycastInteract(0), loadLevel(0), countLights(0), switchEventQuit(0) {}
};

// Entrada del joystick ya "traducida" a lo que usaba el script original
struct PadInput {
    float horizontal;   // stick izquierdo X (-1..1)
    float vertical;     // stick izquierdo Y (-1..1, arriba = +1)
    bool  interact;     // X (Cruz)       -> tecla E
    bool  objectives;   // Select         -> tecla Tab
    bool  sprint;       // R1             -> Shift izquierdo
    bool  flashlight;   // Cuadrado (flanco) -> tecla F
    bool  jump;         // Círculo        -> Jump
    bool  quit;         // Start (flanco) -> Escape
    PadInput() : horizontal(0), vertical(0), interact(false), objectives(false),
                 sprint(false), flashlight(false), jump(false), quit(false) {}
};

// ---------------------------------------------------------------------------
// Player (reemplaza a PlayerBehaviour : MonoBehaviour)
// ---------------------------------------------------------------------------
class Player {
public:
    Player();

    void Awake();                       // inicialización previa (motor + joystick)
    void Start();                       // valores iniciales del juego
    void Update(float dt);              // lógica de cada frame (dt en segundos)
    void OnGUI(GSGLOBAL* gs, GSFONTM* font, float dt);  // HUD con gsKit

    void AddLight();                    // el jugador encontró una luz
    void AddHorror();                   // evento de susto
    void killPlayer();
    void PlaySoundFear();

    // --- Estado "de transform" ---
    float  yaw;                         // rotación horizontal del jugador (radianes)

    // --- Subsistemas (antes eran componentes de Unity) ---
    PlayerHooks    hooks;
    CharacterMotor motor;
    Camera         cam;
    AudioSource    footsteps;           // el AudioSource del propio jugador
    AudioSource    otherSounds;
    AudioSource    music;
    Animation      animationCam;
    Animation      horrorAnim;
    Light          lightFlash;
    Renderer       key;
    Renderer       blood;
    HudBar         hudFlashLight;
    HeartHud       heart;
    ObjectivesUI   objectives;
    Rigidbody      lanterna;
    GSTEXTURE*     handTexture;         // ya subida a la GS con gsKit_texture_upload

    // --- Clips ---
    Clip *walk, *run, *lastWords, *voiceDeadWin, *audioFear;

    // --- Parámetros públicos (valores por defecto del original) ---
    float minTimeToHorror;
    float maxTimeToHorror;
    int   ligthFounded;
    int   life;
    bool  haveKey;
    float runVelocity;
    float runView;
    float timeSprint;
    float decreaseSprint;
    float timeToDisplayMessage;
    float timeToRestar;
    float audioMusicIncrease;
    bool  canScary;
    Interactable* selectedItem;
    bool  handLanternaActive;
    float chargeFlashLight;

private:
    void readPad(PadInput& in);
    void initPad();
    void applyMusicVolume();

    float startVelocity;
    float startView;
    float timeToHorror;
    float currentTimeToHorror;
    int   totalLights;
    float curretSprint;
    float currentTimeToRecoverSprint;
    float currentTimeToDisplayMessage;
    bool  showMessage;
    int   totalImagesToShow;
    float currentTimeToRestart;
    bool  canRun;
    bool  playSoundDie;
    bool  findInten;
    bool  isDead;
    float controllerHeight;
    u32   prevPad;
};

#endif // PLAYER_H
