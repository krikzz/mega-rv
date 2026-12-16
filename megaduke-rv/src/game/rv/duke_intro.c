#include "board.h"
#include "dukenukem3d-master/source/DUKE3D.H"
#include "dukenukem3d-master/source/ANIMLIB.H"

extern void endanimsounds(long);
extern void logoanimsounds(long);
extern int suckcache(long *);
static long block;
static char locked=(char)200;
static int movie,frame;
static unsigned timeLeft;
static const char *names[]={"LOGO.ANM","CINEOV2.ANM","CINEOV3.ANM","DUKETEAM.ANM","RADLOGO.ANM"};
static const unsigned periods[]={75,150,83,2000,2000};

static unsigned readWord(const uint8_t *p) {return p[0]+256u*p[1];}

// Validate LPF page descriptors and all compressed spans before ANIMLIB
// follows untrusted offsets from the card.
static int validRecord(const uint8_t *p,unsigned size)
{
    if (size<4 || p[1]) return 0;
    const uint8_t *end=p+size;
    p+=4;
    unsigned left=64000;
    while (p<end) {
        unsigned n=*p++,bytes=n;
        if (!n) {
            if (p==end) return 0;
            n=*p++;
            bytes=1;
        } else if (n==128) {
            if (end-p<2) return 0;
            n=readWord(p);
            p+=2;
            if (!n) return 1;
            bytes=n<32768?0:n<49152?n-32768:1;
            if (n>=32768) n&=16383;
        } else if (n>128) {
            n-=128;
            bytes=0;
        }
        if (!n || n>left || bytes>(unsigned)(end-p)) return 0;
        left-=n;
        p+=bytes;
    }
    return 0;
}

static int validMovie(const uint8_t *a,unsigned size)
{
    if (size<2816 || memcmp(a,"LPF ",4) || memcmp(a+16,"ANIM",4) ||
        readWord(a+20)!=320 || readWord(a+22)!=200 || readWord(a+6)>256 ||
        readWord(a+10) || readWord(a+8)<2 || readWord(a+8)>512) return 0;
    uint8_t seen[512]={0};
    for (unsigned i=0;i<readWord(a+6);i++) {
        unsigned off=2816+65536*i;
        if (off+8>size) return 0;
        const uint8_t *page=a+off;
        unsigned base=readWord(page),n=readWord(page+2),len=readWord(page+4);
        if (memcmp(page,a+1280+i*6,6) || base+n>readWord(a+8) ||
            len+n*2>65536 || off+8+n*2+len>size) return 0;
        const uint8_t *record=page+8+2*n;
        for (unsigned j=0;j<n;j++) {
            unsigned bytes=readWord(page+8+j*2);
            if (bytes>len || seen[base+j]++) return 0;
            if (bytes && base+j+1<readWord(a+8) && !validRecord(record,bytes)) return 0;
            len-=bytes;
            record+=bytes;
        }
    }
    return !memchr(seen,0,readWord(a+8)-1);
}

static void closeMovie(void)
{
    ANIM_FreeAnim();
    anim=NULL;
    if (block) suckcache((long*)(uintptr_t)block);
    block=0;
    video_set_palette(board.rgb);
}

int openMovie(int id)
{
    if ((unsigned)id>=5 || block) return 0;
    int h=kopen4load(names[id],1);
    if (h<0) return 0;
    int n=kfilelength(h);
    if (n<2816 || n>1600000) { kclose(h); return 0; }
    allocache(&block,sizeof(anim_t)+n,&locked);
    anim=(anim_t*)(uintptr_t)block;
    uint8_t *data=(uint8_t*)(anim+1);
    int got=kread(h,data,n);
    kclose(h);
    if (got!=n || !validMovie(data,n)) { closeMovie(); return 0; }
    memset(anim,0,sizeof *anim);
    ANIM_LoadAnim((char*)data);
    video_set_palette(ANIM_GetPalette());
    frame=0;
    movie=id;
    timeLeft=0;
#ifdef __riscv
    debug_line(names[id]);
#endif
    return 1;
}

int movieFrame(uint8_t *dst,unsigned ms,int skip)
{
    if (!block) return 0;
    if (skip || (timeLeft<=ms && frame+1>=ANIM_NumFrames())) {
        closeMovie();
        return 0;
    }
    if (timeLeft>ms) { timeLeft-=ms; return 1; }
    // Carry frame overshoot instead of accumulating an extra refresh on
    // every frame. Preserve the sound cues even when rendering runs late.
    unsigned late=frame ? ms-timeLeft : 0;
    timeLeft=late<periods[movie] ? periods[movie]-late : 0;
    const uint8_t *src=ANIM_DrawFrame(++frame);
    if (!movie) logoanimsounds(frame);
    else if (movie<=2) endanimsounds(frame);
    for (int y=0;y<192;y++)
        for (int x=0;x<288;x++)
            dst[(y+4)*320+16+x]=src[(y*200/192)*320+x*320/288];
    return 1;
}

