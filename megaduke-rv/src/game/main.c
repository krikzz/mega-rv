#include "board.h"
#include "everdrive.h"
#include <stdio.h>

static void report(const char *text)
{
    puts(text);
    debug_line(text);
}

static const char *loadGame(void)
{
    char sibling[MAX_STRING_LEN], msg[64];
    uint32_t size;
    int rc=openGameArchive(sibling,&size);
    if (rc) {
        snprintf(msg,sizeof msg,"GRP=ERROR %d",rc);
        debug_line(msg);
        if (rc==FR_NO_FILE || rc==FR_NO_PATH)
            return "DUKE3D.GRP NOT FOUND";
        if (rc==ERR_PATH) return "CANNOT LOCATE ROM FOLDER";
        return "CANNOT OPEN DUKE3D.GRP";
    }
    snprintf(msg,sizeof msg,"GRP=SD SIZE=%u",(unsigned)size);
    report(msg);
    debug_line(sibling);
    const char *error=loadBoard(ed_fs_file_read_at,NULL,size);
    if (error) ed_fs_file_close();
    return error;
}

int main(void)
{
    platform_init(APP_TITLE,dukeCrashContext);
    report(APP_TITLE "  " BUILD_STAMP);
    const char *error=loadGame();
    if (error) {
        report(error);
        report("PUT DUKE3D.GRP NEXT TO THE ROM");
        // Leave the boot console visible. Missing data is not a CPU crash.
        for (;;) {}
    }
    Camera cam={0};
    if (startDuke(&cam)) platform_error("Duke initialization",0);
    char log[100];
    snprintf(log,sizeof log,"E1L1.MAP SECTORS=%d WALLS=%d SPRITES=%d TILES=%d",
             board.sectors,board.walls,board.sprites,board.textures);
    puts(log);
    debug_line(log);
    snprintf(log,sizeof log,"DUKE HP=%d AMMO=%d SECRETS=%u",cam.health,cam.ammo,board.totalSecrets);
    debug_line(log);
    video_set_palette(board.rgb);
    uint8_t *screen=video_framebuffer();
    boot_finish();
#ifdef MEGADUKE_PCM_TEST
    extern void checkPcm(void);
    checkPcm();
#endif
    dukeIntro();
    unsigned phase=0,previous=(video_status()>>12)&8191,frame=0;
    for (;;) {
        unsigned status=video_status();
        unsigned pad=status&4095;
        unsigned now=(status>>12)&8191;
        unsigned elapsed=(now-previous)&8191;
        previous=now;
#ifdef MEGADUKE_MENU_BENCH
        static unsigned sample;
        if (dukeInDemo() || sample) {
            sample++;
            pad=sample==1 ? 1u<<PAD_START : 0;
            if (sample==81) benchmarkStaticTitle();
        }
#elif defined(MEGADUKE_BENCH)
        // Exercise the same three confirmations as the physical pad.
        static unsigned step;
        if (dukeInDemo() && !dukeAtTitle()) pad=1u<<PAD_START;
        else if (dukeAtTitle() && step<6) pad=(step++&1)?1u<<PAD_A:0;
#endif
        int ui=dukeUi(&cam,screen,pad,elapsed);
        if (ui<0) {
            ed_fs_file_close();
            platform_exit();
        }
        if (!ui) {
            phase+=(elapsed>250?250:elapsed)*30;
            while (phase>=1000 && dukePlaying()) { tickDuke(&cam,pad); phase-=1000; }
            if (dukePlaying()) renderDuke(screen);
            else { phase=0; dukeUi(&cam,screen,pad,0); }
        } else {
            phase=0;
            if (dukePlaying()) previous=(video_status()>>12)&8191;
        }
        nextpage();
        video_present(screen);
#ifdef MEGADUKE_MENU_BENCH
        if (sample && sample<=160 && !(sample&15) && dukeAtTitle()) {
            status=video_status();
            snprintf(log,sizeof log,"MENU=%u DEMO=%d MS=%u FLIP=%u",sample,dukeInDemo(),(status>>12)&8191,status>>25);
            debug_line(log);
        }
#endif
        if (ui) continue;
        status=video_status();
        if (frame==8 || !(frame&31)) {
            snprintf(log,sizeof log,"FRAME=%u SECT=%d X=%d Y=%d Z=%d ANG=%d MS=%u FLIP=%u",
                     frame,cam.sect,cam.x,cam.y,cam.z,cam.ang,(status>>12)&8191,status>>25);
            debug_line(log);
        }
        frame++;
    }
}
