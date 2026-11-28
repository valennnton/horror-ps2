#include "player.h"
#include <sifrpc.h>
#include <libpad.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <gsToolkit.h>

int main(int argc, char *argv[]) {
    SifInitRpc(0);
    SifInitIopHeap();

    GSGLOBAL* gs = gsKit_init_global();
    gs->Mode = GS_MODE_NTSC;
    gs->ZBuffering = GS_ZBUF_OFF;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    gs->Alpha[0].Enable = 1;
    gs->Alpha[0].A = 0;
    gs->Alpha[0].B = 1;
    gs->Alpha[0].C = 0;
    gs->Alpha[0].D = 1;
    gs->Alpha[0].Fix = 0x80;
    gs->PrimFogEnable = GS_SETTING_OFF;
    gsKit_init_screen(gs);

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STD_OFF, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);

    gsKit_font_init(gs);

    Player player;
    player.Init(gs);

    while(1) {
        gsKit_queue_reset(gs->Queue);
        player.Update();
        player.Draw(gs);
        gsKit_queue_exec(gs->Queue);
        gsKit_sync_flip(gs);
    }

    return 0;
}
