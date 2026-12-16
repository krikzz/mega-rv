// This file has been modified from Ken Silverman's original release
/* Build Engine & Tools, Ken Silverman. C implementation of the SRC/A.ASM
 * interface called by ENGINE.C. Setup calls replace self-modifying immediates.
 * Watcom passes 32-bit addresses in long, including addresses with bit 31 set. */
#include "raster.h"
#include <string.h>

#define PTR(v) ((uint8_t *)(uintptr_t)(uint32_t)(v))
typedef uint32_t u32;
enum { SOLID, MASK, BLEND };
static long pitch;
static unsigned shifts[3];
static uint8_t *blend,*dual[2];
static int reverse;

long setvlinebpl(long n) { pitch=n; return 0; }
long setupvlineasm(long n) { shifts[SOLID]=n; return 0; }
long setupmvlineasm(long n) { shifts[MASK]=n; return 0; }
long setuptvlineasm(long n) { shifts[BLEND]=n; return 0; }
long fixtransluscence(long p) { blend=PTR(p); return 0; }
long settransnormal(void) { reverse=0; return 0; }
long settransreverse(void) { reverse=1; return 0; }

static inline void plot(uint8_t *dst,const uint8_t *pal,unsigned texel,int mode)
{
    if (mode!=SOLID && texel==255) return;
    unsigned src=pal[texel];
    if (mode==BLEND)
        src=blend[reverse ? (src<<8)|*dst : (*dst<<8)|src];
    *dst=(uint8_t)src;
}

static inline u32 highBits(u32 value,unsigned bits)
{
    // Build packs texture dimensions into nibbles (0..15). Splitting
    // the shift handles a one-texel axis without branching or shifting by 32.
    return (value>>1)>>(31-bits);
}

static inline u32 vertical(int mode,u32 step,const uint8_t *pal,long last,
                           u32 pos,const uint8_t *tex,uint8_t *dst,unsigned shift)
{
    const long stride=pitch;
    for (;last>=0;--last) {
        plot(dst,pal,shift>=32?tex[0]:tex[pos>>shift],mode);
        pos+=step;
        dst+=stride;
    }
    return pos;
}

#define COLUMN(name,mode) \
long name(long step,long pal,long last,long pos,long tex,long dst) \
{ return vertical(mode,step,PTR(pal),last,pos,PTR(tex),PTR(dst),shifts[mode]); }
COLUMN(vlineasm1,SOLID)
COLUMN(prevlineasm1,SOLID)
COLUMN(mvlineasm1,MASK)
COLUMN(tvlineasm1,BLEND)

static inline long fourColumns(int mode,long rows,long dst)
{
    for (int i=0;i<4;i++)
        vplce[i]=vertical(mode,vince[i],PTR(palookupoffse[i]),rows-1,
                          vplce[i],PTR(bufplce[i]),PTR(dst)+i,shifts[mode]);
    return 0;
}
/* The framebuffer is uncached. Write adjacent opaque pixels together
 * so each PSRAM halfword needs just one bus transaction. */
static inline __attribute__((always_inline)) long pairedColumns(int mode,long n,long p)
{
    const long stride=pitch;
    unsigned shift=shifts[mode];
    if (((p|pitch)&1) || shift>=32)
        return fourColumns(mode,n,p);
    for (int i=0;i<4;i+=2) {
        const uint8_t *t0=PTR(bufplce[i]),*t1=PTR(bufplce[i+1]);
        const uint8_t *a=PTR(palookupoffse[i]),*b=PTR(palookupoffse[i+1]);
        u32 x=vplce[i],y=vplce[i+1],dx=vince[i],dy=vince[i+1];
        uint8_t *dst=PTR(p)+i;
        for (long j=0;j<n;j++) {
            unsigned left=t0[x>>shift],right=t1[y>>shift];
            if (mode==MASK && left==255) {
                if (right!=255) dst[1]=b[right];
            } else if (mode==MASK && right==255) {
                dst[0]=a[left];
            } else {
                uint16_t pixels=a[left] | (b[right]<<8);
                memcpy(__builtin_assume_aligned(dst,2),&pixels,sizeof pixels);
            }
            x+=dx; y+=dy; dst+=stride;
        }
        vplce[i]=x;
        vplce[i+1]=y;
    }
    return 0;
}
long vlineasm4(long n,long p)
{
    // Sky and front-facing walls often share one vertical coordinate
    // and palette. One 32-bit store spans all four aligned columns.
    const long stride=pitch;
    const unsigned shift=shifts[SOLID];
    if (((p|stride)&3) || shift>=32 ||
        vince[0]!=vince[1] || vince[0]!=vince[2] || vince[0]!=vince[3] ||
        vplce[0]!=vplce[1] || vplce[0]!=vplce[2] || vplce[0]!=vplce[3] ||
        palookupoffse[0]!=palookupoffse[1] || palookupoffse[0]!=palookupoffse[2] ||
        palookupoffse[0]!=palookupoffse[3])
        return pairedColumns(SOLID,n,p);
    const uint8_t *a=PTR(bufplce[0]),*b=PTR(bufplce[1]);
    const uint8_t *c=PTR(bufplce[2]),*d=PTR(bufplce[3]);
    const uint8_t *pal=PTR(palookupoffse[0]);
    uint8_t *dst=PTR(p);
    u32 pos=vplce[0],step=vince[0];
    for (long j=0;j<n;j++,pos+=step,dst+=stride) {
        u32 i=pos>>shift;
        u32 pixels=pal[a[i]] | (pal[b[i]]<<8) | (pal[c[i]]<<16) | ((u32)pal[d[i]]<<24);
        memcpy(__builtin_assume_aligned(dst,4),&pixels,4);
    }
    for (int j=0;j<4;j++) vplce[j]=pos;
    return 0;
}
long mvlineasm4(long n,long p) { return pairedColumns(MASK,n,p); }

static unsigned dualShift;
long setuptvlineasm2(long shift,long pal0,long pal1)
{
    dualShift=shift;
    dual[0]=PTR(pal0); dual[1]=PTR(pal1);
    return 0;
}
long tvlineasm2(long v1,long inc0,long tex0,long tex1,long v0,long dst)
{
    long last=((u32)asm2-(u32)dst-1)/pitch;
    long inc1=asm1;
    asm1=vertical(BLEND,inc0,dual[0],last,v0,PTR(tex0),PTR(dst),dualShift);
    asm2=vertical(BLEND,inc1,dual[1],last,v1,PTR(tex1),PTR(dst)+1,dualShift);
    return 0;
}

typedef struct {
    unsigned xbits,ybits;
    u32 dx,dy;
    const uint8_t *tex,*pal;
} Span;
static Span span[3],slope;
static inline unsigned index2d(const Span *s,u32 x,u32 y)
{
    return (highBits(x,s->xbits)<<s->ybits)|highBits(y,s->ybits);
}
// The top x bits land immediately above y in Build's column-major index.
// A zero-width bit field has mask zero, including the 1x1 texture case.
static unsigned columnShift,columnMask;
static inline unsigned spanIndex(u32 x,u32 y,unsigned ybits)
{
    return ((x>>columnShift)&columnMask) | highBits(y,ybits);
}
long sethlinesizes(long x,long y,long tex)
{
    columnShift=(32-x-y)&31;
    columnMask=((1u<<x)-1)<<y;
    span[0].xbits=x; span[0].ybits=y; span[0].tex=PTR(tex);
    return 0;
}
long setpalookupaddress(char *pal) { span[0].pal=(uint8_t *)pal; return 0; }
long setuphlineasm4(long dx,long dy) { span[0].dx=dx; span[0].dy=dy; return 0; }
long hlineasm4(long last,long reuse,long shade,long by,long bx,long dst)
{
    const Span params=span[SOLID], *s=&params;
    u32 x=bx,y=by,dx=reuse?s->dx:(u32)asm1,dy=reuse?s->dy:(u32)asm2;
    const uint8_t *pal=s->pal+shade;
    uint8_t *restrict p=PTR(dst);
    if (last<0) return 0;
    // Build draws right to left. Start each pair at its high byte so
    // the little-endian halfword store is aligned even on clipped spans.
    if (!(dst&1)) {
        *p=pal[s->tex[spanIndex(x,y,s->ybits)]];
        if (!last) return 0;
        --last; --p; x-=dx; y-=dy;
    }
    unsigned count=(unsigned)last+1;
    ++p;
    for (unsigned pairs=count>>1; pairs; --pairs) {
        p-=2;
        uint16_t pixels=pal[s->tex[spanIndex(x,y,s->ybits)]]<<8;
        x-=dx; y-=dy;
        pixels|=pal[s->tex[spanIndex(x,y,s->ybits)]];
        memcpy(__builtin_assume_aligned(p,2),&pixels,sizeof pixels);
        x-=dx; y-=dy;
    }
    if (count&1) p[-1]=pal[s->tex[spanIndex(x,y,s->ybits)]];
    return 0;
}

static inline long horizontal(int mode,int setup,long tex,u32 x,u32 count,u32 y,long dst)
{
    Span *s=span+mode;
    if (setup) {
        s->dx=asm1; s->dy=asm2;
        s->pal=PTR(asm3); s->tex=PTR(tex);
    }
    uint8_t *restrict p=PTR(dst);
    for (unsigned i=0;i<=(count>>16);i++) {
        plot(p++,s->pal,s->tex[index2d(s,x,y)],mode);
        x+=s->dx; y+=s->dy;
    }
    return 0;
}
#define SPAN(prefix,mode) \
long prefix##sethlineshift(long x,long y) \
{ span[mode].xbits=x; span[mode].ybits=y; return 0; } \
long prefix##hline(long t,long x,long n,long unused,long y,long p) \
{ (void)unused; return horizontal(mode,1,t,x,n,y,p); } \
long prefix##hlineskipmodify(long t,long x,long n,long unused,long y,long p) \
{ (void)unused; return horizontal(mode,0,t,x,n,y,p); }
SPAN(m,MASK)
SPAN(t,BLEND)

// Rotated sprites carry fractional texture coordinates separately from the
// integer pointer. X overflow crosses a column, Y overflow crosses a texel.
typedef struct { u32 dx,dy; long step,height; uint8_t *pal; } Rotation;
static Rotation columnState[3],rowState[2];
static inline long drawRotated(const Rotation *r,int mode,int down,long n,
                               long tex,u32 x,u32 y,long dst)
{
    uint8_t *restrict p=PTR(dst);
    const uint8_t *src=PTR(tex);
    while (n-->0) {
        if (!down) --p;
        plot(p,r->pal,*src,mode);
        if (down) {
            x+=r->dx; y+=r->dy;
            src+=r->step+(x<r->dx?r->height:0)+(y<r->dy);
            p+=pitch;
        } else {
            src-=r->step+(x<r->dx?r->height:0)+(y<r->dy);
            x-=r->dx; y-=r->dy;
        }
    }
    return 0;
}
#define ROTCOL(prefix,mode) \
void prefix##setupspritevline(long pal,long base,long dx,long height,long dv,long unused) \
{ (void)unused; columnState[mode]=(Rotation){dx,(u32)dv<<16,base+(dv>>16),height,PTR(pal)}; } \
void prefix##spritevline(long unused,long y,long n,long x,long tex,long dst) \
{ (void)unused; drawRotated(columnState+mode,mode,1,n-1,tex,x,y,dst); }
ROTCOL(,SOLID)
ROTCOL(m,MASK)
ROTCOL(t,BLEND)
#define ROTROW(prefix,mode) \
long setup##prefix##hlineasm4(long dx,long dy,long step,long pal,long height,long unused) \
{ (void)unused; rowState[mode]=(Rotation){dx,dy,step,height,PTR(pal)}; return 0; } \
long prefix##hlineasm4(long n,long tex,long unused,long x,long y,long dst) \
{ (void)unused; return drawRotated(rowState+mode,mode,0,n,tex,x,y,dst); }
ROTROW(r,SOLID)
ROTROW(qr,SOLID)
ROTROW(rm,MASK)

static long slabPitch;
static const uint8_t *slabPal;
long setupdrawslab(long stride,long pal)
{
    slabPitch=stride; slabPal=PTR(pal); return 0;
}
long drawslab(long width,long v,long rows,long step,long tex,long dst)
{
    uint8_t *p=PTR(dst);
    u32 pos=v;
    if (width<=0) return 0;
    for (;rows>0;--rows,p+=slabPitch,pos+=step)
        memset(p,slabPal[PTR(tex)[pos>>16]],width);
    return 0;
}

// Recover the exponent and upper 11 mantissa bits of x87 FILD/FSTP
// using integer normalization and round-to-nearest-even, without an FPU.
static inline __attribute__((always_inline)) int32_t reciprocalApprox(int32_t value)
{
    u32 n=value<0?0u-(u32)value:(u32)value;
    if (!n) return reciptable[0]>>1;
    unsigned exp=31-__builtin_clz(n);
    u32 bits=n<<(31-exp);
    bits+=127+((bits>>8)&1);
    if (!bits) exp++;
    return (reciptable[(bits>>20)&2047]>>(exp&31))^(value<0?-1:0);
}
int32_t krecipasm(int32_t value)
{
    return reciprocalApprox(value);
}

static long slopePitch,slopeStep;
long setupslopevlin(long size,long tex,long stride)
{
    slope.xbits=size&255; slope.ybits=(size>>8)&255;
    slope.tex=PTR(tex); slopePitch=stride; slopeStep=asm1;
    return 0;
}
long slopevlin(long dst,long reciprocal,long pals,long count,long bx,long by)
{
    u32 x=bx+(u32)globalx3*reciprocal*8;
    u32 y=by+(u32)globaly3*reciprocal*8;
    u32 z=asm3;
    uint8_t *restrict p=PTR(dst);
    const long *lut=(const long *)PTR(pals);
    while (count>0) {
        z+=slopeStep;
        long next=reciprocalApprox((int32_t)z>>3);
        u32 dx=(u32)globalx3*(next-reciprocal),dy=(u32)globaly3*(next-reciprocal);
        reciprocal=next;
        int n=count<8?count:8;
        count-=n;
        while (n-->0) {
            const uint8_t *pal=PTR(*lut);
            *p=pal[slope.tex[index2d(&slope,x,y)]];
            --lut; p+=slopePitch; x+=dx; y+=dy;
        }
    }
    asm1=reciprocal;
    return 0;
}
