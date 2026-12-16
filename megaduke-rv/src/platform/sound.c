#include "platform.h"
#include <string.h>

#ifdef MEGA_L1
#define AUDIO_RAM 0x11000000u
#else
#define AUDIO_RAM 0x81000000u
#endif
#ifdef MEGA_OPL2
// Two 64 KiB banks straddle the emergency stack.
#define SAMPLES(ch) ((uint8_t*)(AUDIO_RAM+((ch)<4?0x60000:0x40000)+(((ch)&3)<<14)))
#else
#define SEQ ((volatile uint16_t*)(AUDIO_RAM+0x58000))
#define SAMPLES(ch) ((uint8_t*)(AUDIO_RAM+0x68000+((ch)<<14)))
#endif
#define SOUND (*(volatile uint32_t*)0x10000010)
#define MUSIC (*(volatile uint32_t*)0x10000014)
#define GAIN (*(volatile uint32_t*)0x10000018)
static int handles[PCM_CHANNELS];
static unsigned serial;

int pcm_play(const uint8_t *p,unsigned len,int vol)
{
    if (!len) return -1;
    if(len>16384) len=16384;
    unsigned playing=SOUND;
    unsigned ch=0;
    while(ch<PCM_CHANNELS && (playing&(1u<<ch))) ch++;
    if(ch==PCM_CHANNELS) return -1;
    SOUND=ch<<24;
    memcpy(SAMPLES(ch),p,len);
    serial=serial==0x0fffffffu?1:serial+1;
    handles[ch]=(serial<<3)|ch;
    SOUND=(ch<<24)|((vol&15)<<16)|len;
    return handles[ch];
}
int pcm_cursor(int h)
{
    unsigned ch=h&7;
    if (h<=0 || ch>=PCM_CHANNELS || handles[ch]!=h) return -1;
#ifdef MEGA_OPL2
    // Reading the music command port snapshots active, half and lap together.
    unsigned state=MUSIC>>ch;
    return (state&1) ? (int)(((state>>8)&1)|((state>>15)&2)) : -1;
#else
    return (SOUND&(1u<<ch)) ? 0 : -1;
#endif
}
int pcm_playing(int h) {return pcm_cursor(h)>=0;}

void pcm_append(int h,unsigned end,const uint8_t *p,unsigned count)
{
    unsigned ch=h&7;
    if (h<=0 || ch>=PCM_CHANNELS || handles[ch]!=h || (end&8191) || count>8192) return;
    memcpy(SAMPLES(ch)+(end&16383),p,count);
    // The SRAM controller orders the last store before this MMIO command.
    SOUND=0x40000000u|(ch<<24)|((end+count)&32767);
}
void pcm_stop(int h) {if(pcm_playing(h)) SOUND=(unsigned)(h&7)<<24;}
void pcm_volume(int h,int vol)
{
    if(pcm_playing(h)) SOUND=0x80000000u|((unsigned)(h&7)<<24)|((vol&15)<<16);
}

#ifdef MEGADUKE_PCM_TEST
unsigned pcm_monitor(void) { return (SOUND>>8)&4095; }
#endif

void mixer_volume(uint8_t fx,uint8_t music)
{
    GAIN=0x80000000u|((unsigned)fx<<8)|music;
}
void music_volume(int n) {GAIN=n>15?15:n;}
void music_pause(void) {MUSIC=4;}
void music_resume(void) {MUSIC=8;}
void music_stop(void) {MUSIC=0;}
void music_start(int loop) {MUSIC=loop?3:1;}
#ifdef MEGA_OPL2
void opl_write(unsigned addr,unsigned data) {MUSIC=0x80000000u|(addr<<8)|(data&255);}
void opl_delay(unsigned ticks) {MUSIC=0x80020000u|ticks;}
unsigned opl_pending(void) {return SOUND>>20;}
#else
volatile uint16_t *music_sequence(void) {return SEQ;}
#endif
