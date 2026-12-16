#include <stdint.h>
#include <string.h>
#include "platform.h"
#include "doomdef.h"
#include "doomstat.h"
#include "i_sound.h"
#include "w_wad.h"

extern unsigned char *lump_address(int lump);

void I_SetChannels(void) {}
int I_GetSfxLumpNum(sfxinfo_t *s)
{
    char name[9]="DS";
    if(s->link) s=s->link;
    strncpy(name+2,s->name,6);
    return W_CheckNumForName(name);
}
int I_StartSound(int id,int vol,int sep,int pitch,int priority)
{
    int n=I_GetSfxLumpNum(&S_sfx[id]);
    if(n<0 || W_LumpLength(n)<9) return -1;
    const byte *p=lump_address(n);
    if(p[0]!=3 || p[1]!=0) return -1;
    unsigned len=W_LumpLength(n)-8;
    return pcm_play(p+8,len,vol);
}
int I_SoundIsPlaying(int h) {return pcm_playing(h);}
void I_StopSound(int h) {pcm_stop(h);}
void I_UpdateSoundParams(int h,int vol,int sep,int pitch) {pcm_volume(h,vol);}
void I_SetMusicVolume(int n) {music_volume(n);}
void I_PauseSong(int h) {music_pause();}
void I_ResumeSong(int h) {music_resume();}
