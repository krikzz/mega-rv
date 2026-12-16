#include <stdio.h>
#include <string.h>
#include "platform.h"
#include "everdrive.h"
#include "font.h"

#define KEY(k) (1u << PAD_##k)

enum { BG, PANEL, WHITE, MINT, INK, AMBER, RED, BLUE };
static const uint8_t colors[256][3] = {
    {0,0,36}, {36,36,73}, {255,255,255}, {73,255,182},
    {0,36,36}, {255,182,36}, {255,73,73}, {73,146,255}
};
static uint8_t *screen;

static void rect(int x, int y, int w, int h, int color)
{
    while (h--) memset(screen + y++ * VIDEO_WIDTH + x, color, w);
}

static void label(int x, int y, int color, const char *s)
{
    while (*s && x <= 280) {
        unsigned ch = (unsigned char)*s++;
        if (ch >= 32 && ch < 128) {
            const uint8_t *tile = font + (ch - 32) * 32;
            for (int i = 0; i < 64; i++) {
                if ((tile[i/2] >> ((i & 1) ? 0 : 4)) & 15)
                    screen[(y + i/8) * VIDEO_WIDTH + x + i%8] = color;
            }
        }
        x += 8;
    }
}

static int checkCard(void)
{
    char path[MAX_STRING_LEN], header[16];
    int rc = ed_dev_get_path(path, PATH_TYPE_ROM, sizeof path);
    if (rc) return rc;
    rc = ed_fs_file_open(path, FA_READ);
    if (rc) return rc;
    rc = ed_fs_file_read_at(NULL, 256, header, sizeof header);
    int end = ed_fs_file_close();
    if (rc || end) return rc ? rc : end;
    return memcmp(header, "SEGA MEGA DRIVE ", sizeof header) ? -10 : 0;
}

static uint8_t wave[2200];

static void initPcm(void)
{
    for (int i = 0; i < 2200; i++) {
        int x = i % 32;
        int v = (x < 16 ? x : 32-x) - 8;
        wave[i] = 128 + v * (2200-i) / 220;
    }
    // Keep the startup tone on the last channel while exercising every slot.
    for (unsigned i = 0; i < PCM_CHANNELS; i++)
        pcm_play(wave, sizeof wave, i == PCM_CHANNELS - 1 ? 8 : 0);
}

static void playFm(void)
{
    music_stop();
    music_volume(10);
    opl_write(0x20, 1);
    opl_write(0x23, 1);
    opl_write(0x40, 0x24);
    opl_write(0x43, 4);
    opl_write(0x60, 0xf4);
    opl_write(0x63, 0xf4);
    opl_write(0x80, 0x47);
    opl_write(0x83, 0x47);
    opl_delay(32);
    opl_write(0xa0, 0x44);
    opl_write(0xb0, 0x32);
    opl_delay(24);
    opl_write(0xb0, 0x12);
    music_start(0);
}

static void drawClock(int rtc, const RtcTime *t, unsigned frame)
{
    rect(100, 61, 64, 8, PANEL);
    char time[24] = "NO DATA";
    if (!rtc) snprintf(time, sizeof time, "%02u:%02u:%02u", t->hur, t->min, t->sec);
    label(100, 61, rtc ? AMBER : MINT, time);
    if (frame < 128) {
        char line[48];
        snprintf(line, sizeof line, "CLOCK=%s AT=%u", time, frame);
        debug_line(line);
    }
}

static void drawFps(unsigned frame)
{
    static uint32_t start;
    static unsigned first;
    uint32_t now = platform_time_us();
    // The first submission has no preceding frame to wait for.
    if (frame <= 1) {
        start = now;
        first = frame;
        return;
    }
    uint32_t elapsed = now - start;
    if (elapsed < 1000000u) return;
    unsigned frames = frame - first;
    unsigned fps100 = (frames * 100000000ull + elapsed / 2) / elapsed;
    start = now;
    first = frame;

    char value[16];
    snprintf(value, sizeof value, "%u.%02u", fps100 / 100, fps100 % 100);
    rect(228, 92, 48, 8, BG);
    label(228, 92, MINT, value);
    if (frame < 128) {
        char line[64];
        snprintf(line, sizeof line, "FPS=%s AT=%u US=%u", value, frame, (unsigned)elapsed);
        debug_line(line);
    }
}

static void drawPanel(int sd)
{
    memset(video_framebuffer(), BG, VIDEO_WIDTH * VIDEO_HEIGHT);
    screen = video_framebuffer() + 4 * VIDEO_WIDTH + 16;
    rect(12, 12, 4, 12, MINT);
    label(22, 14, WHITE, APP_TITLE);
    label(164, 14, MINT, "RV32IMC  85 MHz");
    rect(12, 34, 264, 44, PANEL);
    label(20, 41, WHITE, "SD / ROM");
    label(100, 41, sd ? RED : MINT, sd ? "FAIL" : "OK");
    label(20, 61, WHITE, "RTC");
    label(180, 41, WHITE, "VIDEO");
    label(180, 61, MINT, "288 x 192");
    label(12, 92, WHITE, "CONTROLLER");
    label(196, 92, WHITE, "FPS");
    label(228, 92, MINT, "--.--");
    label(12, 154, WHITE, "A  PCM    B  OPL2    C  COLORS");
    label(12, 170, MINT, "START  RETURN TO MENU");
}

static void drawFrame(unsigned frame, unsigned pad, unsigned theme)
{
    static const char *keys[] = {"U","D","L","R","B","C","A","ST","Z","Y","X","M"};
    static const int bars[] = {WHITE, AMBER, RED, BLUE, MINT, PANEL};
    for (int i = 0; i < PAD_COUNT; i++) {
        int on = pad & (1u << i);
        rect(12 + i*22, 106, 20, 18, on ? MINT : PANEL);
        label(12 + i*22 + (i == PAD_START ? 2 : 6), 111, on ? INK : WHITE, keys[i]);
    }
    for (unsigned i = 0; i < 6; i++)
        rect(12 + 44*i, 132, 44, 8, bars[(i+theme)%6]);
    rect(12, 142, 264, 2, BG);
    rect(12 + (frame % 64)*4, 142, 12, 2, MINT);
}

int main(void)
{
    platform_init(APP_TITLE, NULL);
    puts(APP_TITLE "  " BUILD_STAMP);
    debug_line(APP_TITLE "  " BUILD_STAMP);
    RtcTime clock = {0};
    int sd = checkCard();
    int rtc = ed_rtc_get(&clock);
    unsigned prev = boot_pad();
    char log[100];
    snprintf(log, sizeof log, "SD=%d RTC=%d PAD=%03X", sd, rtc, prev);
    puts(log);
    debug_line(log);
    video_set_palette(&colors[0][0]);
    drawPanel(sd);
    drawClock(rtc, &clock, 0);
    boot_finish();
    initPcm();
    playFm();
    unsigned theme = 0;
    for (unsigned frame = 0; ; frame++) {
        unsigned pad = input_read();
        unsigned pressed = pad & ~prev;
        prev = pad;
        if (pressed & KEY(START)) platform_exit();
        if (pressed & KEY(A)) pcm_play(wave, sizeof wave, 8);
        if (pressed & KEY(B)) playFm();
        if (pressed & KEY(C)) theme = (theme+1)%6;
        if (frame && frame % 8 == 0) {
            RtcTime next;
            int status = ed_rtc_get(&next);
            if (status != rtc || (!status && (next.sec != clock.sec ||
                next.min != clock.min || next.hur != clock.hur))) {
                rtc = status;
                if (!rtc) clock = next;
                drawClock(rtc, &clock, frame);
            }
        }
        drawFrame(frame, pad, theme);
        video_present(video_framebuffer());
        drawFps(frame);
        if (frame == 0 || frame == 30 || !(frame % 128)) {
            snprintf(log, sizeof log, "FRAME=%u PAD=%03X PCM=%X OPL=%u",
                     frame, pad, pcm_active_mask(), opl_pending());
            debug_line(log);
        }
    }
}
