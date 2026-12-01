#pragma once
#include "tamtypes.h"
#include <stdlib.h>
struct GSTEXTURE { int Width, Height, Filter; void* Mem; u32 Vram; };
struct GSGLOBAL { int Width, Height, PSM, PSMZ, ZBuffering, DoubleBuffering; };
struct GSFONTM { float Spacing; };
#define GS_SETREG_RGBAQ(r,g,b,a,q) ((u64)(r)|((u64)(g)<<8)|((u64)(b)<<16)|((u64)(a)<<24))
enum { GS_PSM_CT16, GS_PSMZ_16S, GS_SETTING_ON, GS_ONESHOT, GS_ZTEST_ON, GS_CMODE_REPEAT, GS_FILTER_NEAREST };
inline GSGLOBAL* gsKit_init_global(){ return (GSGLOBAL*)calloc(1,sizeof(GSGLOBAL)); }
inline void gsKit_init_screen(GSGLOBAL*){} inline void gsKit_mode_switch(GSGLOBAL*,int){} inline void gsKit_set_test(GSGLOBAL*,int){}
inline void gsKit_set_clamp(GSGLOBAL*,int){} inline int gsKit_texture_png(GSGLOBAL*,GSTEXTURE*,const char*){return 0;}
inline void gsKit_texture_upload(GSGLOBAL*,GSTEXTURE*){} inline void gsKit_clear(GSGLOBAL*,u64){} inline void gsKit_queue_exec(GSGLOBAL*){}
inline void gsKit_sync_flip(GSGLOBAL*){} inline GSFONTM* gsKit_init_fontm(){return (GSFONTM*)calloc(1,sizeof(GSFONTM));}
inline void gsKit_fontm_upload(GSGLOBAL*,GSFONTM*){}
inline void gsKit_fontm_print_scaled(GSGLOBAL*,GSFONTM*,float,float,int,float,u64,const char*){}
inline void gsKit_prim_sprite_texture(GSGLOBAL*,GSTEXTURE*,float,float,float,float,float,float,float,float,int,u64){}
inline void gsKit_prim_triangle_3d(GSGLOBAL*,float,float,int,float,float,int,float,float,int,u64){}
inline void gsKit_prim_triangle_texture_3d(GSGLOBAL*,GSTEXTURE*,float,float,int,float,float,float,float,int,float,float,float,float,int,float,float,u64){}
