// audio.h - Mezclador de audio por software para PS2 (audsrv, PCM 16 bits mono).
// Reemplaza a AudioClip/AudioSource de Unity. Los .pcm salen de tools/convert_audio.py
// (16 bits, mono, 22050 Hz). Cada AudioSource suena un solo clip a la vez, como en Unity.
//
// Uso:  audioInit(22050);  audioRegister(&src);  ...  cada frame: audioUpdate(dt);
// SIN PROBAR en hardware: los nombres de audsrv (audsrv_init, audsrv_set_format, audsrv_wait_audio,
// audsrv_play_audio) son los de la librería estándar; si tu versión difiere, solo cambia audioUpdate().
#ifndef AUDIO_H
#define AUDIO_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _EE
#include <audsrv.h>
#endif

struct PcmClip { short* data; unsigned frames; PcmClip() : data(0), frames(0) {} };

struct AudioSource {
    PcmClip* clip;
    bool     mute, loop, playing;
    float    volume;
    unsigned pos;
    AudioSource() : clip(0), mute(false), loop(false), playing(false), volume(1.0f), pos(0) {}
    void SetClip(PcmClip* c) { clip = c; pos = 0; playing = false; }   // asignar un clip lo detiene (como Unity)
    void Play()  { if (clip && clip->frames) { pos = 0; playing = true; } }
    void Stop()  { playing = false; }
    bool isPlaying() const { return playing; }
};

#define AUDIO_MAX_SOURCES 32
struct AudioMixer {
    AudioSource* src[AUDIO_MAX_SOURCES];
    int   n, rate;
    int   deviceReady;
    float master, carry;
    AudioMixer() : n(0), rate(22050), deviceReady(0), master(1.0f), carry(0.0f) {}
};
// Una única instancia compartida por todos los .cpp (inline + static local: ODR de C++11).
inline AudioMixer& audioMixer() { static AudioMixer m; return m; }
#define g_mixer (audioMixer())

inline void audioClearSources() { g_mixer.n = 0; }   // al reiniciar la partida

inline void audioRegister(AudioSource* s)
{
    if (g_mixer.n < AUDIO_MAX_SOURCES) g_mixer.src[g_mixer.n++] = s;
}

// Mezcla 'frames' muestras en out (16 bits mono). Un AudioSource silenciado (mute) sigue avanzando, como en Unity.
inline void audioMix(short* out, int frames)
{
    for (int i = 0; i < frames; i++) {
        int acc = 0;
        for (int k = 0; k < g_mixer.n; k++) {
            AudioSource* s = g_mixer.src[k];
            if (!s->playing || !s->clip) continue;
            if (!s->mute) acc += (int)(s->clip->data[s->pos] * s->volume * g_mixer.master);
            if (++s->pos >= s->clip->frames) { if (s->loop) s->pos = 0; else s->playing = false; }
        }
        out[i] = (short)(acc > 32767 ? 32767 : (acc < -32768 ? -32768 : acc));
    }
}

// Carga un .pcm (s16 mono) completo en RAM.
inline int audioLoadClip(PcmClip* c, const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    c->data = (short*)malloc(n + 2);
    if (!c->data || fread(c->data, 1, n, f) != (size_t)n) { fclose(f); free(c->data); c->data = 0; return 0; }
    fclose(f); c->frames = (unsigned)(n / 2);
    return 1;
}

inline void audioInit(int rate, int enableDevice = 0)
{
    g_mixer.rate = rate;
    g_mixer.deviceReady = 0;
#ifdef _EE
    if (enableDevice) {
        if (audsrv_init() < 0) return;
        struct audsrv_fmt_t fmt; fmt.bits = 16; fmt.freq = rate; fmt.channels = 1;
        if (audsrv_set_format(&fmt) < 0) return;
        audsrv_set_volume(MAX_VOLUME);
        g_mixer.deviceReady = 1;
    }
#endif
}

// Llamar una vez por frame con el tiempo real transcurrido (segundos).
inline void audioUpdate(float dt)
{
    // El mezclador debe avanzar también cuando el dispositivo está desactivado:
    // la lógica del juego consulta isPlaying() para terminar diálogos/eventos.
    g_mixer.carry += dt * g_mixer.rate;
    int frames = (int)g_mixer.carry;
    frames &= ~15;                                   // bloques múltiplos de 32 bytes
    g_mixer.carry -= frames;                         // conservar las muestras que no entraron en el bloque
    if (frames <= 0) return;
    static short buf[4096];
    if (frames > 4096) frames = 4096;
    audioMix(buf, frames);
#ifdef _EE
    if (g_mixer.deviceReady) {
        audsrv_wait_audio(frames * 2);
        audsrv_play_audio((const char*)buf, frames * 2);
    }
#endif
}

#endif
