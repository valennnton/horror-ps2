#include <sifrpc.h>
#include <libpad.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <gsToolkit.h>

int main(int argc, char *argv[]) {
    SifInitRpc(0);

    GSGLOBAL* gs = gsKit_init_global();
    gs->Mode = GS_MODE_NTSC;
    gs->ZBuffering = GS_ZBUF_1;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    gs->PrimFogEnable = GS_SETTING_OFF;
    gsKit_init_screen(gs);

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STD_OFF, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);

    while(1) {
        gsKit_queue_reset(gs->CurQueue);
        gsKit_queue_exec(gs->CurQueue);
        gsKit_sync_flip(gs);
    }

    return 0;
}
