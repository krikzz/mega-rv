#pragma once
#define ENGINE
#include "rv/build_api.h"
#include "rv/fixed.h"
#include "rv/raster.h"
#include <stdio.h>
#define FP_OFF(p) ((long)(uintptr_t)(p))
#define clearbufbyte(d,n,v) clearbufbyte((uintptr_t)(d),n,v)
#define copybufbyte(s,d,n) copybufbyte((uintptr_t)(s),(uintptr_t)(d),n)
#define swaplong(a,b) swaplong((uintptr_t)(a),(uintptr_t)(b))
#define qinterpolatedown16(a,n,x,d) qinterpolatedown16((uintptr_t)(a),n,x,d)
#define qinterpolatedown16short(a,n,x,d) qinterpolatedown16short((uintptr_t)(a),n,x,d)
static long bytesperline,frameplace;
static int origbuffermode,buffermode,permanentupdate;
static unsigned char *screen;
static inline void faketimerhandler(void) {}
static inline void setactivepage(int page) { (void)page; } // single framebuffer
static inline void setgotpic(int id)
{
    if ((uint8_t)walock[id]<200) walock[id]=(char)199;
    gotpic[id>>3]|=1u<<(id&7);
}
static uint32_t getkensmessagecrc(build_address p)
{
    uint32_t sum=0;
    int i;
    for (i=32;i>0;i--) {
        uint32_t v;
        memcpy(&v,(const uint8_t *)p+4*(i-1),4);
        if (i<32) v=(v>>i)|(v<<(32-i));
        sum=__builtin_bswap32(sum+v+(i<32?(v>>31):0));
    }
    return sum;
}
static inline int getclipmask(int a,int b,int c,int d)
{
    unsigned v=((a<0)<<3)|((b<0)<<2)|((c<0)<<1)|(d<0);
    return ((v^15)<<4)|v;
}
#include "platform.h"
#define kkmalloc build_alloc
#define swapchar(a,b) swapchar((uintptr_t)(a),(uintptr_t)(b))
#define swapchar2(a,b,n) swapchar2((uintptr_t)(a),(uintptr_t)(b),n)
#define swapshort(a,b) swapshort((uintptr_t)(a),(uintptr_t)(b))
#define copybufreverse(a,b,n) copybufreverse((uintptr_t)(a),(uintptr_t)(b),n)
#define clearbuf(a,n,v) clearbuf((uintptr_t)(a),n,v)
#define allocache(a,n,l) allocache((long *)(a),n,l)
void *build_alloc(size_t);
void build_palette(unsigned char *);
int initfastcolorlookup(long,long,long);
int getclosestcol(long,long,long);
int clippoly(long,long);
int fillpolygon(long);
static long imageSize=64000;
int scansector(short);
int drawmaskwall(short);
int animateoffs(short,short);
int dorotatesprite(long,long,long,short,short,signed char,char,char,long,long,long,long);
int wallmost(short *,long,long,char);
int grouscan(long,long,long,char);
int parascan(long,long,long,char,long);
int setaspect(long,long);
int dosetaspect(void);
int drawalls(long);
int bunchfront(long,long);
int ceilscan(long,long,long);
int florscan(long,long,long);
int prepwall(long,walltype *);
int wallscan(long,long,short *,short *,long *,long *);
int hline(long,long);
int slowhline(long,long);
int getpalookup(long,long);
int initspritelists(void);
int drawsprite(long);
int owallmost(short *,long,long);
int ceilspritescan(long,long);
int ceilspritehline(long,long);
int rintersect(long,long,long,long,long,long,long,long,long,long,long *,long *,long *);
int lintersect(long,long,long,long,long,long,long,long,long,long,long *,long *,long *);
int raytrace(long,long,long *,long *);
int keepaway(long *,long *,long);
int clippoly4(long,long,long,long);

int initksqrt(void);
int drawvox(long,long,long,long,long,long,int,signed char,char,long *,long *);
