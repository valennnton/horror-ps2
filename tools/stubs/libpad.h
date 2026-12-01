#pragma once
#include "tamtypes.h"
struct padButtonStatus { u16 btns; u8 ljoy_h, ljoy_v, rjoy_h, rjoy_v; };
enum { PAD_STATE_STABLE = 6, PAD_STATE_FINDCTP1 = 2, PAD_MMODE_DUALSHOCK = 1, PAD_MMODE_LOCK = 3 };
#define PAD_CROSS 0x4000
#define PAD_SQUARE 0x8000
#define PAD_CIRCLE 0x2000
#define PAD_START 0x0008
#define PAD_SELECT 0x0001
#define PAD_R1 0x0800
inline int padInit(int){return 1;} inline int padPortOpen(int,int,void*){return 1;} inline int padGetState(int,int){return 6;}
inline int padSetMainMode(int,int,int,int){return 1;} inline int padRead(int,int,padButtonStatus*){return 0;}
