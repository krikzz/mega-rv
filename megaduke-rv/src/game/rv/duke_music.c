#include "board.h"
#include "dukenukem3d-master/source/DUKE3D.H"

// Merge SMF tracks by absolute tick. Mega-RV consumes timed OPL2 writes at 140 Hz.
typedef struct {
    const uint8_t *p,*end;
    unsigned tick,status;
} Track;
typedef struct { int channel,key,note,age,velocity,patch; } FmVoice;
static Track tracks[64];
static FmVoice fm[9];
static uint8_t bank[256][13],program[16],volume[16];
static int bend[16],serial,active,bankReady;
static unsigned count,division,tempo,position,length;
static uint64_t fraction;
static const unsigned op[9]={0,1,2,8,9,10,16,17,18};

static unsigned be(const uint8_t *p,int n)
{
    unsigned v=0;
    while (n--) v=v*256+*p++;
    return v;
}

static int variable(Track *t)
{
    int n=0;
    for (int i=0;i<4 && t->p<t->end;i++) {
        unsigned v=*t->p++;
        n=n*128+(v&127);
        if (v<128) return n;
    }
    return -1;
}

static void silence(int i)
{
    opl_write(0xb0+i,0);
    fm[i].age=0;
}

static void pitch(int i)
{
    static const int freq[]={343,363,385,408,432,458,485,514,544,577,611,647,686};
    int note=(fm[i].note-12)*4096+bend[fm[i].channel];
    if (note<0) note=0;
    if (note>95*4096) note=95*4096;
    int k=(note>>12)%12;
    int f=freq[k]+(((freq[k+1]-freq[k])*(note&4095))>>12);
    opl_write(0xa0+i,f&255);
    opl_write(0xb0+i,32|(note/(12*4096)<<2)|(f>>8));
}

static void levels(int i)
{
    FmVoice *v=&fm[i];
    const uint8_t *b=bank[v->patch];
    int vel=v->velocity+(int8_t)b[12];
    if (vel<0) vel=0;
    if (vel>127) vel=127;
    for (int j=0;j<2;j++) {
        int n=b[2+j];
        if (j || (b[10]&1)) {
            int gain=(63-(n&63))*(128+vel)*volume[v->channel]/(255*127);
            n=(n&192)|(63-gain);
        }
        opl_write(0x40+op[i]+3*j,n);
    }
}

static void channelEvent(int status,int a,int b)
{
    int c=status&15,type=status>>4;
    if (type==12) program[c]=a;
    if (type==14) bend[c]=(b<<7)+a-8192;
    if (type==11 && a==7) volume[c]=b;
    for (int i=0;i<9;i++) if (fm[i].age && fm[i].channel==c) {
        if ((type==8 || (type==9 && !b)) && fm[i].key==a) { silence(i); return; }
        if (type==11 && (a==120 || a==123)) silence(i);
        if (type==11 && a==7) levels(i);
        if (type==14) pitch(i);
    }
    if (type!=9 || !b) return;
    int i=0;
    for (int j=1;j<9;j++) if (fm[j].age<fm[i].age) i=j;
    silence(i);
    int patch=c==9?128+a:program[c];
    const uint8_t *p=bank[patch];
    fm[i]=(FmVoice){c,a,(c==9?0:a)+(int8_t)p[11],++serial,b,patch};
    // Apogee AL_RegisterTimbreBank: operator pairs, feedback, transpose, velocity.
    for (int j=0;j<2;j++) {
        int o=op[i]+3*j;
        opl_write(0x20+o,p[j]);
        opl_write(0x60+o,p[4+j]);
        opl_write(0x80+o,p[6+j]);
        opl_write(0xe0+o,p[8+j]);
    }
    opl_write(0xc0+i,p[10]);
    levels(i);
    pitch(i);
}

static int rewindSong(void)
{
    const uint8_t *p=(uint8_t*)MusicPtr,*end=p+length;
    if (length<14 || memcmp(p,"MThd",4) || be(p+4,4)!=6 || be(p+8,2)>1) return 0;
    count=be(p+10,2);
    division=be(p+12,2);
    if (!count || count>64 || !division || division>=32768) return 0;
    p+=14;
    for (unsigned i=0;i<count;i++) {
        if (end-p<8 || memcmp(p,"MTrk",4)) return 0;
        unsigned n=be(p+4,4);
        p+=8;
        if (n>(unsigned)(end-p)) return 0;
        tracks[i]=(Track){p,p+n,0,0};
        int delta=variable(&tracks[i]);
        if (delta<0) return 0;
        tracks[i].tick=delta;
        p+=n;
    }
    memset(program,0,sizeof program);
    memset(volume,100,sizeof volume);
    memset(bend,0,sizeof bend);
    for (int i=0;i<9;i++) silence(i);
    serial=position=fraction=0;
    tempo=500000;
    return 1;
}

static int event(void)
{
    Track *t=NULL;
    for (unsigned i=0;i<count;i++)
        if (tracks[i].p<tracks[i].end && (!t || tracks[i].tick<t->tick)) t=&tracks[i];
    if (!t) return position && rewindSong();
    if (t->tick>position) {
        uint64_t unit=(uint64_t)division*1000000;
        fraction+=(uint64_t)(t->tick-position)*tempo*140;
        uint64_t wait=fraction/unit;
        fraction%=unit;
        if (wait>131071) return 0;
        if (wait) opl_delay(wait);
        position=t->tick;
    }
    if (*t->p>=128) t->status=*t->p++;
    unsigned st=t->status;
    if (st==255 || st==240 || st==247) {
        if (t->p==t->end) return 0;
        int meta=st==255?*t->p++:-1;
        int n=variable(t);
        if (n<0 || n>t->end-t->p) return 0;
        if (meta==81 && n==3) tempo=be(t->p,3);
        t->p=meta==47?t->end:t->p+n;
        t->status=0;
    } else {
        int size=(st&0xe0)==0xc0?1:2;
        if (st<128 || st>=240 || t->end-t->p<size) return 0;
        int a=*t->p++,b=size==2?*t->p++:0;
        if (a>=128 || b>=128) return 0;
        channelEvent(st,a,b);
    }
    if (t->p<t->end) {
        int delta=variable(t);
        if (delta<0 || (unsigned)delta>0xffffffffu-t->tick) return 0;
        t->tick+=delta;
    }
    return 1;
}

int pumpMusic(void)
{
    for (int i=0;active && i<192 && opl_pending()<720;i++)
        if (!event()) { active=0; music_stop(); }
    return active;
}

static int resource(const char *name,void *buf,int maxBytes)
{
    int h=kopen4load(name,1);
    if (h<0) return 0;
    int n=kfilelength(h);
    if (n<=0 || n>maxBytes || kread(h,buf,n)!=n) n=0;
    kclose(h);
    return n;
}

void dukeMusic(int title)
{
    active=0;
    music_stop();
    if (!MusicToggle || title<0) return;
    if (!bankReady) bankReady=resource("D3DTIMBR.TMB",bank,sizeof bank)==sizeof bank;
    if (!bankReady) return;
    char *name=title?env_music_fn[0]:music_fn[ud.volume_number][ud.level_number];
    length=resource(name,MusicPtr,sizeof MusicPtr);
    if (!rewindSong()) return;
    opl_write(1,32);
    opl_write(0xbd,0);
    active=1;
    if (pumpMusic()) {
        music_start(0);
#ifdef __riscv
        debug_line(name);
#endif
    }
}
