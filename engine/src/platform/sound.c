#include "platform.h"
#include <string.h>

#ifdef MEGA_L1
#define SEQ ((volatile uint16_t*)0x11058000)
#define SAMPLES ((uint8_t*)0x11068000)
#else
#define SEQ ((volatile uint16_t*)0x81058000)
#define SAMPLES ((uint8_t*)0x81068000)
#endif
#define SOUND (*(volatile uint32_t*)0x10000010)
#define MUSIC (*(volatile uint32_t*)0x10000014)
#define GAIN (*(volatile uint32_t*)0x10000018)
static int handles[PCM_CHANNELS],serial;

unsigned pcm_active_mask(void)
{
    return SOUND & ((1u << PCM_CHANNELS) - 1);
}

int pcm_play(const uint8_t *p,unsigned len,int vol)
{
    if (!len) return -1;
    if(len>16384) len=16384;
    unsigned playing=pcm_active_mask();
    unsigned ch=0;
    while(ch<PCM_CHANNELS && (playing&(1u<<ch))) ch++;
    if(ch==PCM_CHANNELS) ch=0;
    SOUND=ch<<24;
    memcpy(SAMPLES+(ch<<14),p,len);
    handles[ch]=(++serial<<2)|ch;
    SOUND=(ch<<24)|((vol&15)<<16)|len;
    return handles[ch];
}
int pcm_playing(int h)
{
    return h>0 && handles[h&3]==h && (SOUND&(1<<(h&3)));
}
void pcm_stop(int h) {if(pcm_playing(h)) SOUND=(unsigned)(h&3)<<24;}
void pcm_volume(int h,int vol)
{
    if(pcm_playing(h)) SOUND=0x80000000u|((unsigned)(h&3)<<24)|((vol&15)<<16);
}

void music_volume(int n) {GAIN=n>15?15:n;}
void music_pause(void) {MUSIC=4;}
void music_resume(void) {MUSIC=8;}
void music_stop(void) {MUSIC=0;}
void music_start(int loop) {MUSIC=loop?3:1;}
#ifdef MEGA_OPL2
void opl_write(unsigned addr,unsigned data) {MUSIC=0x80000000u|(addr<<8)|(data&255);}
void opl_delay(unsigned ticks) {MUSIC=0x80020000u|ticks;}
unsigned opl_pending(void) {return SOUND>>16;}
#else
volatile uint16_t *music_sequence(void) {return SEQ;}
#endif
