// player.cpp
// Port de PlayerBehaviour (Unity) a C++ para PS2 (PS2SDK + gsKit + libpad + audsrv).
//
// Antes de usar esta clase, en tu main() tenés que:
//   - SifInitRpc(0) y cargar los IRX: SIO2MAN, PADMAN, AUDSRV (y sus dependencias).
//   - audsrv_init().
//   - gsKit_init_global() / dmaKit_init() para el video y la fuente (GSFONTM).
//   - srand(...) para que el timeToHorror sea aleatorio.

#include "player.h"

#include <libpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdio.h>

static char s_padBuf[256] __attribute__((aligned(64)));

static float RandomRange(float a, float b)
{
    return a + (b - a) * ((float)rand() / (float)RAND_MAX);
}

static float MinF(float a, float b) { return a < b ? a : b; }

// ===========================================================================
// AudioSource
// ===========================================================================

// Cambia el clip y reinicia el control del loop.
void AudioSource::SetClip(Clip* c)
{
    clip    = c;
    timer   = 0.0f;
    started = false;
}

// Dispara el sonido ahora mismo (audsrv reproduce ADPCM "one-shot").
void AudioSource::Play()
{
    if (!clip) return;
    audsrv_play_adpcm(&clip->adpcm);
    started = true;
    timer   = 0.0f;
}

// audsrv no tiene loop automático para ADPCM, así que lo simulamos:
// si el sonido está en loop y no está muteado, lo relanzamos cuando termina.
void AudioSource::Tick(float dt)
{
    if (mute || !loop || !clip) return;
    timer += dt;
    if (!started || timer >= clip->length) Play();
}

// ===========================================================================
// Player
// ===========================================================================

Player::Player()
    : yaw(0.0f),
      handTexture(0),
      walk(0), run(0), lastWords(0), voiceDeadWin(0), audioFear(0),
      minTimeToHorror(200.0f), maxTimeToHorror(300.0f),
      ligthFounded(0), life(4), haveKey(false),
      runVelocity(6.0f),               // en Unity venía del Inspector: ajustalo
      runView(30.0f), timeSprint(5.0f), decreaseSprint(0.5f),
      timeToDisplayMessage(3.0f), timeToRestar(4.0f), audioMusicIncrease(0.02f),
      canScary(false), selectedItem(0), handLanternaActive(false),
      chargeFlashLight(10.0f),
      startVelocity(0.0f), startView(0.0f), timeToHorror(0.0f), currentTimeToHorror(0.0f),
      totalLights(3), curretSprint(0.0f), currentTimeToRecoverSprint(0.0f),
      currentTimeToDisplayMessage(0.0f), showMessage(false), totalImagesToShow(1),
      currentTimeToRestart(0.0f), canRun(true), playSoundDie(false),
      findInten(false), isDead(false), controllerHeight(1.8f), prevPad(0)
{
}

// ---------------------------------------------------------------------------
// Awake: en Unity se ejecutaba primero y buscaba el CharacterMotor del objeto.
// Acá el motor ya es un miembro de la clase, así que solo lo dejamos listo y
// abrimos el joystick (puerto 0, slot 0).
// ---------------------------------------------------------------------------
void Player::Awake()
{
    motor = CharacterMotor();
    initPad();
}

// ---------------------------------------------------------------------------
// Start: se ejecuta una vez antes del primer frame (después de Awake).
// Guarda la velocidad y el FOV normales, sortea cuándo puede empezar el terror,
// cuenta cuántas luces hay en el mapa y apaga linterna, HUD y llave.
// (Screen.showCursor / lockCursor no existen en PS2, se omiten.)
// ---------------------------------------------------------------------------
void Player::Start()
{
    startVelocity = motor.movement.maxForwardSpeed;
    startView     = cam.fieldOfView;
    timeToHorror  = RandomRange(minTimeToHorror, maxTimeToHorror);

    if (hooks.countLights) totalLights = hooks.countLights();

    handLanternaActive    = false;
    hudFlashLight.active  = false;
    lightFlash.enabled    = false;
    key.enabled           = false;
}

// ---------------------------------------------------------------------------
// AddLight: el jugador recoge una luz. Suma al contador, si juntó todas carga
// el nivel "YouWin", muestra el cartel "Lights x/y" y sube el volumen de la música.
// ---------------------------------------------------------------------------
void Player::AddLight()
{
    ligthFounded++;
    if (ligthFounded == totalLights)
    {
        if (hooks.loadLevel) hooks.loadLevel("YouWin");
    }
    showMessage = true;
    music.volume += audioMusicIncrease;
    applyMusicVolume();
}

// ---------------------------------------------------------------------------
// AddHorror: evento de susto. El corazón late más rápido (timeToHit baja 0.5),
// se dispara la animación de susto y suena el sonido de miedo. Si la vida es
// menor a 1, el jugador muere. (Igual que el original, "life" nunca se descuenta
// acá; la muerte real llega por heart.timeToHit <= 0.3 en Update.)
// ---------------------------------------------------------------------------
void Player::AddHorror()
{
    heart.timeToHit -= 0.5f;
    horrorAnim.Play();
    totalImagesToShow--;
    if (life < 1)
    {
        killPlayer();
    }
    PlaySoundFear();
}

// ---------------------------------------------------------------------------
// Update: se llama una vez por frame con el delta time en segundos.
//   1) Raycast al centro de la pantalla para detectar objetos interactuables.
//   2) Interacción (X), objetivos (Select), llave, linterna y su batería.
//   3) Temporizador del susto.
//   4) Movimiento con el stick, correr con R1, stamina, FOV, pasos y cámara.
//   5) Muerte, reinicio, sonido de muerte, salir con Start y linterna con Cuadrado.
// ---------------------------------------------------------------------------
void Player::Update(float dt)
{
    PadInput in;
    readPad(in);

    // 1) Raycast de 3 unidades desde el centro de la cámara
    selectedItem = 0;
    if (hooks.raycastInteract)
    {
        Interactable* hit = hooks.raycastInteract(cam.position, cam.forward, 3.0f);
        if (hit)
        {
            findInten    = true;
            selectedItem = hit;
        }
    }

    // 2) Interacción, objetivos, llave
    if (in.interact && selectedItem && selectedItem->onInteract)
    {
        selectedItem->onInteract(selectedItem->userData);
    }

    if (in.objectives) objectives.ShowObjectives();
    else               objectives.HideObjectives();

    key.enabled = haveKey;

    // Batería de la linterna: se gasta mientras está prendida
    if (chargeFlashLight > 0.0f && lightFlash.enabled)
    {
        chargeFlashLight -= dt / 2.0f;
        hudFlashLight.SetValueBar(chargeFlashLight);
    }

    // 3) Temporizador del susto
    currentTimeToHorror += dt;
    if (currentTimeToHorror > timeToHorror) canScary = true;

    // 4) Movimiento
    Vec3 vector(in.horizontal, 0.0f, in.vertical);

    if (!vector.isZero() && !isDead)
    {
        float num = vector.magnitude();
        vector.x /= num; vector.y /= num; vector.z /= num;
        num = MinF(1.0f, num);
        num *= num;
        vector.x *= num; vector.y *= num; vector.z *= num;

        footsteps.mute = false;

        if (curretSprint > timeSprint) canRun = false;

        if (in.sprint && canRun)
        {
            motor.movement.maxForwardSpeed = runVelocity;
            curretSprint += dt;

            if (footsteps.clip == walk)
            {
                footsteps.SetClip(run);
                footsteps.Play();
            }
            if (cam.fieldOfView > runView) cam.fieldOfView -= 1.0f;
            currentTimeToRecoverSprint = 0.0f;
        }
        else
        {
            motor.movement.maxForwardSpeed = startVelocity;

            if (footsteps.clip == run)
            {
                footsteps.SetClip(walk);
                footsteps.Play();
            }
            if (cam.fieldOfView < startView) cam.fieldOfView += 1.0f;
        }

        if (!animationCam.isPlaying()) animationCam.Play();   // balanceo de cámara
    }
    else
    {
        footsteps.mute = true;
        animationCam.Stop();
    }

    // Recuperación de la stamina
    currentTimeToRecoverSprint += dt;
    if (!canRun) curretSprint -= dt * 2.0f;
    if (curretSprint <= 0.0f || currentTimeToRecoverSprint > timeSprint)
    {
        curretSprint = 0.0f;
        canRun = true;
    }

    // El corazón llegó al límite: muerte
    if ((double)heart.timeToHit <= 0.3) killPlayer();

    // transform.rotation * vector  (rotación sobre el eje Y, sistema de Unity)
    float c = cosf(yaw), s = sinf(yaw);
    motor.inputMoveDirection = Vec3(vector.x * c + vector.z * s, vector.y, -vector.x * s + vector.z * c);
    motor.inputJump = in.jump;

    // 5) Muerte
    if (isDead) currentTimeToRestart += dt;

    if (currentTimeToRestart > timeToRestar)
    {
        if (hooks.loadLevel) hooks.loadLevel("YouLose");
    }

    if (currentTimeToRestart > timeToRestar / 3.0f && !playSoundDie)
    {
        footsteps.mute = false;
        footsteps.SetClip(voiceDeadWin);
        footsteps.Play();
        playSoundDie = true;
    }

    if (in.quit && hooks.switchEventQuit) hooks.switchEventQuit();

    // Linterna: Cuadrado prende/apaga (solo si el jugador ya la tiene en la mano)
    if (in.flashlight && handLanternaActive)
    {
        lightFlash.enabled   = !lightFlash.enabled;
        hudFlashLight.active = lightFlash.enabled;
    }

    // Sin batería: se apaga sola
    if (chargeFlashLight <= 0.0f)
    {
        lightFlash.enabled   = false;
        hudFlashLight.active = false;
    }

    // Mantener los loops de audio vivos
    footsteps.Tick(dt);
    otherSounds.Tick(dt);
}

// ---------------------------------------------------------------------------
// killPlayer: mata al jugador una sola vez. Bloquea el control, "achica" el
// collider (queda tirado), reproduce las últimas palabras, muestra la sangre y
// suelta la linterna para que caiga al piso con física.
// ---------------------------------------------------------------------------
void Player::killPlayer()
{
    if (isDead) return;

    motor.canControl = false;
    controllerHeight = 0.1f;
    footsteps.mute   = false;

    otherSounds.SetClip(lastWords);
    otherSounds.Play();

    isDead         = true;
    blood.enabled  = true;

    lanterna.detachedFromParent = true;
    lanterna.isTrigger          = false;
    lanterna.isKinematic        = false;
    lanterna.useGravity         = true;
}

// ---------------------------------------------------------------------------
// PlaySoundFear: reproduce el sonido de miedo (el clip que tenga otherSounds).
// ---------------------------------------------------------------------------
void Player::PlaySoundFear()
{
    otherSounds.Play();
}

// ---------------------------------------------------------------------------
// OnGUI: dibuja el HUD con gsKit (llamalo entre gsKit_clear y gsKit_sync_flip).
//   - Cartel "Lights x/y" por timeToDisplayMessage segundos.
//   - Si estás mirando un objeto: una manito (si se puede arrastrar) o el texto
//     "Pressione X para interagir".
// ---------------------------------------------------------------------------
void Player::OnGUI(GSGLOBAL* gs, GSFONTM* font, float dt)
{
    const u64 white = GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0x00);
    const u64 tint  = GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00);

    if (showMessage)
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "Lights %d/%d", ligthFounded, totalLights);
        gsKit_fontm_print_scaled(gs, font, (float)(gs->Width / 2), 10.0f, 3, 0.8f, white, buf);

        currentTimeToDisplayMessage += dt;
        if (currentTimeToDisplayMessage > timeToDisplayMessage)
        {
            showMessage = false;
            currentTimeToDisplayMessage = 0.0f;
        }
    }

    if (selectedItem)
    {
        if (selectedItem->isDraggable)
        {
            if (handTexture)
            {
                float x = (float)(gs->Width / 2 - 25);
                float y = (float)(gs->Height / 2);
                gsKit_prim_sprite_texture(gs, handTexture,
                                          x, y, 0.0f, 0.0f,
                                          x + 50.0f, y + 50.0f,
                                          (float)handTexture->Width, (float)handTexture->Height,
                                          2, tint);
            }
        }
        else
        {
            gsKit_fontm_print_scaled(gs, font,
                                     (float)(gs->Width / 2 - 100), (float)(gs->Height / 2 - 30),
                                     3, 0.8f, white, "Pressione X para interagir");
        }
    }
}

// ---------------------------------------------------------------------------
// applyMusicVolume: sube/baja el volumen. Con audsrv el volumen es global (0-100).
// Si más adelante hacés streaming de música aparte, ajustá solo ese canal.
// ---------------------------------------------------------------------------
void Player::applyMusicVolume()
{
    if (music.volume > 1.0f) music.volume = 1.0f;
    if (music.volume < 0.0f) music.volume = 0.0f;
    audsrv_set_volume((int)(music.volume * 100.0f));
}

// ---------------------------------------------------------------------------
// initPad: abre el joystick 1 en modo analógico (DualShock).
// ---------------------------------------------------------------------------
void Player::initPad()
{
    padInit(0);
    padPortOpen(0, 0, s_padBuf);

    int state;
    do {
        state = padGetState(0, 0);
    } while (state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1);

    padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
}

// ---------------------------------------------------------------------------
// readPad: lee el joystick y lo traduce al "teclado" del original.
//   Stick izq = WASD | X = E | Select = Tab | R1 = Shift | Cuadrado = F
//   Círculo = Jump   | Start = Escape
// Las teclas GetKeyDown (F y Escape) se detectan por flanco (solo al apretar).
// ---------------------------------------------------------------------------
void Player::readPad(PadInput& in)
{
    in = PadInput();

    int state = padGetState(0, 0);
    if (state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1) return;

    struct padButtonStatus b;
    if (padRead(0, 0, &b) == 0) return;

    u32 pad     = 0xffff ^ b.btns;          // los botones vienen invertidos
    u32 pressed = pad & ~prevPad;
    prevPad     = pad;

    float h = ((int)b.ljoy_h - 128) / 128.0f;
    float v = (128 - (int)b.ljoy_v) / 128.0f;   // arriba = +1
    const float dead = 0.25f;
    if (fabsf(h) < dead) h = 0.0f;
    if (fabsf(v) < dead) v = 0.0f;

    in.horizontal = h;
    in.vertical   = v;
    in.interact   = (pad & PAD_CROSS)   != 0;
    in.objectives = (pad & PAD_SELECT)  != 0;
    in.sprint     = (pad & PAD_R1)      != 0;
    in.jump       = (pad & PAD_CIRCLE)  != 0;
    in.flashlight = (pressed & PAD_SQUARE) != 0;
    in.quit       = (pressed & PAD_START)  != 0;
}
