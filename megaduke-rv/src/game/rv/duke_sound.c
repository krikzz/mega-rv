#include "board.h"
#include "dukenukem3d-master/source/DUKE3D.H"

int32 NumVoices=PCM_CHANNELS, FXDevice, SoundToggle=1, VoiceToggle=1, AmbienceToggle=1, MusicToggle=1;
int32 FXVolume, MusicVolume;
char lumplockbyte[11];

typedef struct {
    int handle, id, looping, level, priority;
    int block; // The first handle stays valid for Duke throughout the sound.
    unsigned next,end;
} Voice;
static Voice voices[PCM_CHANNELS];
static uint8_t sample[SAMPLE_LIMIT];

static unsigned wordAt(const uint8_t *p)
{
    return p[0]|((unsigned)p[1]<<8);
}
static unsigned dwordAt(const uint8_t *p)
{
    return wordAt(p)|(wordAt(p+2)<<16);
}

// One input stream may span several VOC records. Neither a record
// boundary nor the hardware slot size resets the resampling phase.
typedef struct {
    unsigned rate,stride,count;
    uint64_t phase;
} Decoder;

static int appendPcm(Decoder *d,const uint8_t *src,unsigned bytes,uint8_t *dst,unsigned limit)
{
    unsigned frames=bytes/d->stride;
    uint64_t end=(uint64_t)frames*11025;
    if (d->phase<end) {
        unsigned base=d->phase/11025,frac=d->phase%11025;
        unsigned n=0;
        while (d->count<limit) {
            unsigned pos=base+(frac+n*d->rate)/11025;
            if (pos>=frames) break;
            dst[d->count++]=d->stride==1 ? src[pos] : (src[pos*2+1]^0x80);
            n++;
        }
        d->phase+=n*d->rate;
        if (d->phase<end) return 1;
    }
    d->phase-=end;
    return 0;
}

static unsigned decodeClip(int id,unsigned *next,uint8_t *dst,unsigned limit)
{
    const uint8_t *data=(const uint8_t *)Sound[id].ptr;
    unsigned size=soundsiz[id],rate=0,length=0,stride=1;
    const uint8_t *src=NULL;
    Decoder d={0};
    int more=0;
    if (size<26 || !data) return 0;
    if (!memcmp(data,"Creative Voice File",19)) {
        unsigned off=wordAt(data+20);
        if (off<26) return 0;
        while (off<size && data[off]) {
            if (size-off<4) return 0;
            unsigned type=data[off],n=dwordAt(data+off)>>8;
            off+=4;
            if (n>size-off) return 0;
            const uint8_t *p=data+off;
            off+=n;
            if (type==1 && n>=2 && p[1]==0) {
                rate=1000000/(256-p[0]);
                stride=1;
                p+=2; n-=2;
            } else if (type==9 && n>=12 && p[5]==1) {
                if (p[4]==16 && wordAt(p+6)==4) stride=2;
                else if (p[4]==8 && wordAt(p+6)==0) stride=1;
                else return 0;
                rate=dwordAt(p);
                p+=12; n-=12;
            } else if (type==4 || type==5) {
                continue; // marker or text
            } else if (type!=2 || !d.rate) return 0;
            if (rate<4000 || rate>48000 || n%stride) return 0;
            if (!d.rate) d=(Decoder){rate,stride,0,(uint64_t)*next*rate};
            if (d.rate!=rate || d.stride!=stride) return 0;
            more=appendPcm(&d,p,n,dst,limit);
            if (more) break;
        }
    } else if (!memcmp(data,"RIFF",4) && !memcmp(data+8,"WAVE",4)) {
        for (unsigned i=12;i+8<=size;) {
            unsigned n=dwordAt(data+i+4);
            if (n>size-i-8) return 0;
            const uint8_t *p=data+i+8;
            if (!memcmp(data+i,"fmt ",4) && n>=16 && wordAt(p)==1 &&
                wordAt(p+2)==1 && (wordAt(p+14)==8 || wordAt(p+14)==16)) {
                rate=dwordAt(p+4);
                stride=wordAt(p+14)/8;
            }
            if (!memcmp(data+i,"data",4)) { src=p; length=n; break; }
            i+=8+n+(n&1);
        }
        if (!length || rate<4000 || rate>48000) return 0;
        d=(Decoder){rate,stride,0,(uint64_t)*next*rate};
        more=appendPcm(&d,src,length,dst,limit);
    }
    *next=more ? *next+d.count : 0;
    return d.count;
}

// A loop boundary can occur anywhere inside an SRAM half. Keep the
// decoder position in output samples, independent of the ring cursor.
static unsigned fillBuffer(int id,unsigned *next,int looping,unsigned limit)
{
    unsigned count=0;
    do {
        unsigned start=*next;
        unsigned n=decodeClip(id,next,sample+count,limit-count);
        if (!n) return 0;
        count+=n;
        if (!looping || *next || count==limit) break;
        // Repeat complete short loops without re-parsing the file each time.
        if (!start) {
            unsigned base=count-n;
            while (count<limit) {
                unsigned size=count-base;
                if (size>limit-count) size=limit-count;
                memcpy(sample+count,sample+base,size);
                count+=size;
            }
            *next=(count-base)%n;
        }
    } while (count<limit);
    return count;
}

int FX_StopSound(int handle)
{
    for (int i=0;i<PCM_CHANNELS;i++) {
        Voice *v=&voices[i];
        if (!handle || handle!=v->handle) continue;
        pcm_stop(v->block);
        v->handle=0;
        // Match the exact instance. A menu sound may share its ID with
        // a positional voice, and a priority eviction can finish out of order.
        SAMPLE *s=&Sound[v->id];
        SOUNDOWNER *owners=SoundOwner[v->id];
        for (int j=0;j<s->num;j++) if (owners[j].voice==handle) {
            unsigned actor=owners[j].i;
            if (!(soundm[v->id]&16) && actor<MAXSPRITES &&
                sprite[actor].picnum==MUSICANDSFX &&
                (unsigned)sprite[actor].sectnum<MAXSECTORS &&
                sector[sprite[actor].sectnum].lotag<3 && sprite[actor].lotag<999)
                hittype[actor].temp_data[0]=0;
            owners[j]=owners[--s->num];
            owners[s->num]=(SOUNDOWNER){-1,0};
            break;
        }
        if (s->lock>=200) s->lock--;
        return FX_Ok;
    }
    return FX_Error;
}

int FX_StopAllSounds(void)
{
    for (int i=0;i<PCM_CHANNELS;i++) if (voices[i].handle) FX_StopSound(voices[i].handle);
    return FX_Ok;
}

int logoSoundPlaying(void)
{
    for (int i=0;i<PCM_CHANNELS;i++)
        if (voices[i].handle && voices[i].id==PIPEBOMB_EXPLODE) return 1;
    return 0;
}

void pollVoices(void)
{
    for (int i=0;i<PCM_CHANNELS;i++) {
        Voice *v=&voices[i];
        if (!v->handle) continue;
        int cursor=pcm_cursor(v->block);
        if (v->next || v->looping) {
            // The reader is one half behind the producer once a half is free.
            if (cursor>=0 && (unsigned)cursor!=(((v->end>>13)-1)&3)) continue;
            unsigned count=fillBuffer(v->id,&v->next,v->looping,cursor<0?SAMPLE_LIMIT:SAMPLE_LIMIT/2);
            if (count && cursor>=0) {
                pcm_append(v->block,v->end,sample,count);
                v->end=(v->end+count)&32767;
                continue;
            }
            if (count) {
                // A long stall exhausted both halves. Resume at the next sample.
                v->block=pcm_play(sample,count,v->level);
                v->end=count;
                if (v->block>0) continue;
            }
        } else if (cursor>=0) continue;
        FX_StopSound(v->handle);
    }
}
// Priorities in USER.CON are bytes (e.g. 254), even on signed-char hosts.
static int selectVoice(int priority)
{
    int slot=-1,lowest=(uint8_t)priority;
    for (int i=0;i<PCM_CHANNELS;i++) {
        if (!voices[i].handle) return i;
        if (voices[i].priority<lowest) {
            lowest=voices[i].priority;
            slot=i;
        }
    }
    return slot;
}

int FX_VoiceAvailable(int priority)
{
    return selectVoice(priority)>=0;
}

static int startVoice(unsigned id,int volume,int looping,int priority)
{
    int i=selectVoice(priority);
    if (i<0 || id>=NUM_SOUNDS) return FX_Error;
    unsigned next=0,count=fillBuffer(id,&next,looping,SAMPLE_LIMIT);
    if (!count) return FX_Error;
    if (voices[i].handle) FX_StopSound(voices[i].handle);
    int level=volume<0?0:volume>255?15:volume>>4;
    int handle=pcm_play(sample,count,level);
    if (handle>0) voices[i]=(Voice){handle,id,looping,level,(uint8_t)priority,handle,next,count};
#ifdef __riscv
    if (!dukePlaying() && !dukeInDemo() && (id==FLY_BY || id==PIPEBOMB_EXPLODE)) {
        int active=0;
        for (int j=0;j<PCM_CHANNELS;j++)
            if (voices[j].handle && pcm_playing(voices[j].block)) active++;
        char msg[72];
        snprintf(msg,sizeof msg,"INTRO PCM %s playing=%d active=%d",sounds[id],!!pcm_playing(handle),active);
        debug_line(msg);
    }
#endif
    return handle;
}

#define PLAY_FORMAT(fmt) \
int FX_Play##fmt##3D(char *p,int pitch,int angle,int distance,int priority,unsigned long id) \
{ return startVoice(id,255-distance,0,priority); } \
int FX_PlayLooped##fmt(char *p,long from,long to,int pitch,int vol,int left,int right,int priority,unsigned long id) \
{ return startVoice(id,vol,1,priority); }
PLAY_FORMAT(VOC)
PLAY_FORMAT(WAV)

int FX_Pan3D(int handle,int angle,int distance)
{
    int level=distance>=255?0:distance<0?15:(255-distance)>>4;
    for (int i=0;i<PCM_CHANNELS;i++) if (voices[i].handle==handle) {
        voices[i].level=level;
        pcm_volume(voices[i].block,level);
    }
    return FX_Ok;
}
// The cartridge mixer has volume control but no reverb DSP.
void FX_SetReverb(int value) { (void)value; }
void FX_SetReverbDelay(int delay) { (void)delay; }
void MUSIC_Pause(void) { music_pause(); }
void MUSIC_Continue(void) { music_resume(); }

#ifdef MEGADUKE_PCM_TEST
#ifndef __riscv
#include <assert.h>
extern void advancePcm(unsigned ms);
#endif
static void waitPcm(unsigned ms)
{
#ifdef __riscv
    unsigned start=video_status()>>12;
    while ((((video_status()>>12)-start)&8191)<ms) {}
#else
    advancePcm(ms);
#endif
    pollVoices();
}

#ifdef __riscv
extern unsigned pcm_monitor(void);

// The monitor is the top 12 bits of the post-limiter DAC register.
// Distinct values expose aliasing between the two 64 KiB banks.
static int checkDac(void)
{
    int handles[8],ok=1;
    unsigned readings[8],expected=0;
    mixer_volume(64,0);
    for (int i=0;i<8;i++) {
        memset(sample,128+4*(i+1),2048);
        handles[i]=pcm_play(sample,2048,1);
        waitPcm(3);
        readings[i]=pcm_monitor();
        expected+=i+1;
        if (!pcm_playing(handles[i]) || readings[i]!=expected) ok=0;
    }
    if (pcm_play(sample,2048,1)>0) ok=0;
    pcm_volume(handles[7],2);
    waitPcm(3);
    unsigned volume=pcm_monitor();
    pcm_stop(handles[5]);
    waitPcm(3);
    unsigned stopped=pcm_monitor();
    for (int i=0;i<8;i++) pcm_stop(handles[i]);
    waitPcm(3);
    ok=ok && volume==44 && stopped==38 && pcm_monitor()==0;
    char msg[100];
    snprintf(msg,sizeof msg,"PCM DAC=%u,%u,%u,%u,%u,%u,%u,%u vol=%u stop=%u %s",
             readings[0],readings[1],readings[2],readings[3],readings[4],readings[5],
             readings[6],readings[7],volume,stopped,ok?"OK":"FAIL");
    debug_line(msg);
    mixer_volume(FXVolume,MusicVolume);
    return ok;
}
#endif

static int countPlaying(const int *handles,int n)
{
    int count=0;
    for (int i=0;i<n;i++) if (handles[i]>0 && pcm_playing(handles[i])) count++;
    return count;
}

static const int extraClips[]={BOSSTALKTODUKE,SECRETLEVELSND,ENDSEQVOL2SND6,ENDSEQVOL3SND2};

static int checkBurst(int crowded)
{
    int p=ps[0].i;
    int background[7];
    background[0]=spritesound(crowded?PISTOL_FIRE:PRED_ATTACK,p);
    background[1]=spritesound(crowded?SHOTGUN_FIRE:PIG_ATTACK,p);
    background[2]=spritesound(DUKE_LONGTERM_PAIN,p);
    for (int i=0;i<4;i++) background[3+i]=spritesound(extraClips[i],p);
    int hits=0,previous=0;
    for (int k=0;k<4;k++) {
        if (k) waitPcm(100);
        int h=spritesound(CHAINGUN_FIRE,p);
        if (h>0 && pcm_playing(h) && !pcm_playing(previous) &&
            Sound[CHAINGUN_FIRE].num==1 && countPlaying(background,7)==7)
            hits++;
        previous=h;
    }
    waitPcm(100);
    FX_StopAllSounds();
    return hits;
}

// Exercise the original positional sound path with real GRP data. Read
// the cartridge's playback flags independently of Duke's owner counters.
void checkPcm(void)
{
    FX_StopAllSounds();
#ifdef __riscv
    int dac=checkDac();
#else
    int dac=1;
#endif
    int shot=spritesound(SHOTGUN_FIRE,ps[0].i);
    unsigned first=pcm_playing(shot)!=0;
    waitPcm(400);
    int reload=spritesound(SHOTGUN_COCK,ps[0].i);
    unsigned pair=!!pcm_playing(shot)+!!pcm_playing(reload);
    int third=spritesound(PISTOL_FIRE,ps[0].i);
    int fourth=spritesound(CHAINGUN_FIRE,ps[0].i);
    int clips[8]={shot,reload,third,fourth};
    for (int i=0;i<4;i++) clips[i+4]=spritesound(extraClips[i],ps[0].i);
    waitPcm(30);
    unsigned all=countPlaying(clips,8);
    FX_StopSound(third);
    unsigned left=countPlaying(clips,8);
    for (int i=4;i<8;i++) FX_StopSound(clips[i]);
    waitPcm(740);
    unsigned tail=!!pcm_playing(shot) && !pcm_playing(reload);
    for (int i=0;i<45;i++) waitPcm(10);
    int continuation=0;
    for (int i=0;i<PCM_CHANNELS;i++) if (voices[i].handle==shot && voices[i].end>SAMPLE_LIMIT)
        continuation=pcm_playing(shot);
    waitPcm(1000);
    int ok=dac && continuation && first && pair==2 && all==8 && left==7 && tail && !pcm_playing(shot)
        && !Sound[SHOTGUN_FIRE].num && !Sound[SHOTGUN_COCK].num && !Sound[PISTOL_FIRE].num;
    FX_StopAllSounds();
    int enemyHits=checkBurst(0),full=checkBurst(1);
    ok=ok && enemyHits==4 && full==4;
    char msg[110];
    snprintf(msg,sizeof msg,"PCM first=%u pair=%u all=%u left=%u tail=%u next=%d enemy=%d full=%d %s",
             first,pair,all,left,tail,continuation,enemyHits,full,ok?"OK":"FAIL");
#ifdef __riscv
    debug_line(msg);
#else
    puts(msg);
    assert(ok);
#endif
    FX_StopAllSounds();
}
#endif
