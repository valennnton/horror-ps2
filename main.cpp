#include "player.h"
#include <tamtypes.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <kernel.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <gsFontM.h>
#include <audsrv.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static void loadIRX(const char* path) {
    int ret = SifLoadModule(path, 0, NULL);
    printf("Cargando %s -> %d\n", path, ret);
}

int main(int argc, char *argv[]) {
    SifInitRpc(0);
    SifInitIopHeap();
    SifLoadFileInit();
    SifLoadFileInit();

    loadIRX("rom0:SIO2MAN");
    loadIRX("rom0:PADMAN");
    loadIRX("rom0:AUDSRV");

    audsrv_init();
    srand(time(NULL));

    GSGLOBAL* gs = gsKit_init_global();
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_OFF, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);

    GSFONTM* font = gsKit_fontm_init();
    gsKit_fontm_upload(gs, font);

    Player player;
    player.Awake();
    player.Start();

    while(1) {
        float dt = 1.0f / 60.0f;
        player.Update(dt);
        gsKit_clear(gs, GS_SETREG_RGBAQ(0x00,0x00,0x00,0x80,0x00));
        player.OnGUI(gs, font, dt);
        gsKit_sync_flip(gs);
        gsKit_queue_exec(gs);
        gsKit_queue_reset(gs);
    }
    return 0;
}
