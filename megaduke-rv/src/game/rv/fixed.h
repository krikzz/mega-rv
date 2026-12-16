#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// The low 32 bits of the shifted sum are significant. Unsigned sums
// reproduce the carry and wrap of the original IMUL/ADC/SHRD sequences.
static inline int32_t mulscale(int32_t a,int32_t b,unsigned n)
{ return (uint64_t)((int64_t)a*b)>>(n&31); }
static inline int32_t dmulscale(int32_t a,int32_t b,int32_t c,int32_t d,unsigned n)
{ return ((uint64_t)((int64_t)a*b)+(int64_t)c*d)>>(n&31); }
static inline int32_t scale(int32_t a,int32_t b,int32_t c)
{ return (int64_t)a*b/c; }
static inline int32_t divscale(int32_t a,int32_t b,unsigned n)
{ return (int64_t)a*(1LL<<(n&31))/b; }
static inline int32_t boundmulscale(int32_t a,int32_t b,unsigned n)
{
    int64_t r=((int64_t)a*b)>>(n&31);
    return r>INT32_MAX?INT32_MAX:r<INT32_MIN?INT32_MIN:(int32_t)r;
}
#define FIXED(N) \
static inline int32_t mulscale##N(int32_t a,int32_t b) \
{ return (uint64_t)((int64_t)a*b)>>N; } \
static inline int32_t dmulscale##N(int32_t a,int32_t b,int32_t c,int32_t d) \
{ return ((uint64_t)((int64_t)a*b)+(int64_t)c*d)>>N; } \
static inline int32_t tmulscale##N(int32_t a,int32_t b,int32_t c,int32_t d,int32_t e,int32_t f) \
{ return ((uint64_t)((int64_t)a*b)+(int64_t)c*d+(int64_t)e*f)>>N; } \
static inline int32_t divscale##N(int32_t a,int32_t b) \
{ return ((int64_t)a*(1LL<<N))/b; }
FIXED(1) FIXED(2) FIXED(3) FIXED(4) FIXED(5) FIXED(6) FIXED(7) FIXED(8)
FIXED(9) FIXED(10) FIXED(11) FIXED(12) FIXED(13) FIXED(14) FIXED(15) FIXED(16)
FIXED(17) FIXED(18) FIXED(19) FIXED(20) FIXED(21) FIXED(22) FIXED(23) FIXED(24)
FIXED(25) FIXED(26) FIXED(27) FIXED(28) FIXED(29) FIXED(30) FIXED(31) FIXED(32)
#undef FIXED

static inline int32_t sqr(int32_t a) { return (uint32_t)a*a; }
static inline int32_t ksgn(int32_t a) { return (a>0)-(a<0); }
static inline int32_t klabs(int32_t a) { return a<0?0u-(uint32_t)a:(uint32_t)a; }
static inline int32_t kmin(int32_t a,int32_t b) { return a<b?a:b; }
static inline int32_t kmax(int32_t a,int32_t b) { return a>b?a:b; }
static inline uint32_t umin(uint32_t a,uint32_t b) { return a<b?a:b; }
static inline uint32_t umax(uint32_t a,uint32_t b) { return a>b?a:b; }
#define min kmin
#define max kmax
#define sgn ksgn
#define mul3(x) ((x)*3)
#define mul5(x) ((x)*5)
#define mul9(x) ((x)*9)
static inline uint32_t msqrtasm(uint32_t n)
{
    uint32_t bit=1u<<30,root=0;
    while (bit>n) bit>>=2;
    while (bit) {
        if (n>=root+bit) {
            n-=root+bit;
            root=(root>>1)+bit;
        } else root>>=1;
        bit>>=2;
    }
    return root;
}

typedef uintptr_t build_address;
static inline void clearbuf(build_address dst,int n,uint32_t value)
{
    uint8_t *p=(uint8_t *)dst;
    while (n-->0) { memcpy(p,&value,4); p+=4; }
}
static inline void clearbufbyte(build_address dst,int n,uint32_t value)
{
    if (n<=0) return;
    clearbuf(dst,n/4,value);
    memcpy((uint8_t *)dst+(n&~3),&value,n&3);
}
static inline void copybufbyte(build_address src,build_address dst,int n)
{
    const uint8_t *p=(const uint8_t *)src;
    uint8_t *q=(uint8_t *)dst;
    while (n-->0) *q++=*p++;
}
static inline void copybuf(build_address src,build_address dst,int n)
{ copybufbyte(src,dst,n*4); }
static inline void copybufreverse(build_address src,build_address dst,int n)
{
    while (n-->0) *(uint8_t *)dst++=*(const uint8_t *)src--;
}
static inline unsigned readpixel(build_address p) { return *(uint8_t *)p; }
static inline void drawpixel(build_address p,uint8_t v) { *(uint8_t *)p=v; }
static inline void drawpixels(build_address p,uint16_t v) { memcpy((void *)p,&v,2); }
static inline void drawpixelses(build_address p,uint32_t v) { memcpy((void *)p,&v,4); }
static inline void swapchar(build_address a,build_address b)
{
    uint8_t v=readpixel(a);
    drawpixel(a,readpixel(b)); drawpixel(b,v);
}
static inline void swapchar2(build_address a,build_address b,int delta)
{ swapchar(a,b); swapchar(a+1,b+delta); }
static inline void swapshort(build_address a,build_address b)
{ swapchar(a,b); swapchar(a+1,b+1); }
static inline void swaplong(build_address a,build_address b)
{ swapshort(a,b); swapshort(a+2,b+2); }
static inline void swapbuf4(build_address a,build_address b,int n)
{ while(n-->0) { swaplong(a,b); a+=4; b+=4; } }
static inline void swap64bit(build_address a,build_address b) { swapbuf4(a,b,2); }
static inline void qinterpolatedown16(build_address p,int n,uint32_t v,uint32_t inc)
{
    while (n-->0) { drawpixelses(p,(int32_t)v>>16); v+=inc; p+=4; }
}
static inline void qinterpolatedown16short(build_address p,int n,uint32_t v,uint32_t inc)
{
    while (n-->0) { drawpixels(p,v>>16); v+=inc; p+=2; }
}
