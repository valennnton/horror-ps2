#pragma once
#define MAX_VOLUME 100
struct audsrv_fmt_t { int bits, freq, channels; };
inline int audsrv_init(){return 0;} inline int audsrv_set_format(audsrv_fmt_t*){return 0;} inline int audsrv_set_volume(int){return 0;}
inline int audsrv_wait_audio(int){return 0;} inline int audsrv_play_audio(const char*,int){return 0;}
