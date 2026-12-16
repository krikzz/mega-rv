#include "dos_codec.h"
#include <string.h>

// The 1.3D Build codec uses full-width codes, starting at 9 bits.
// Atomic uses CACHE1D's shorter codes for unambiguous low bits.
enum { BLOCK=16384, CODES=BLOCK+256 };
static uint8_t delta[BLOCK],suffix[CODES];
static uint16_t link[CODES];
static uint8_t stack[CODES];

static unsigned wordAt(const uint8_t *p) { return p[0]+256u*p[1]; }
static int expandBlock(DosStream *s,unsigned size)
{
    if (s->limit-s->pos<6) return 0;
    const uint8_t *p=s->data+s->pos;
    unsigned len=wordAt(p),codes=wordAt(p+4);
    if (len<4 || len>s->limit-s->pos-2 || wordAt(p+2)!=size) return 0;
    s->pos+=2+len;
    p+=6;
    len-=4;
    if (!codes) {
        if (len!=size) return 0;
        memcpy(delta,p,size);
        return 1;
    }
    if (codes<=256 || codes>CODES) return 0;
    unsigned used=0,pos=0,bits=0,buf=0,width=s->atomic?8:9;
    for (unsigned i=256;i<codes;i++) {
        if (i==(1u<<width)+s->atomic) width++;
        while (bits<width) {
            if (pos>=len) return 0;
            buf|=(unsigned)p[pos++]<<bits;
            bits+=8;
        }
        unsigned code=buf&((1u<<width)-1);
        unsigned take=width;
        if (s->atomic) {
            unsigned mask=(1u<<(width-1))-1;
            if ((code&mask)>((i-1)&mask)) {
                code&=mask;
                take--;
            }
        }
        buf>>=take;
        bits-=take;
        if (code>=i) return 0;
        link[i]=code;
        unsigned n=0;
        while (code>=256) {
            stack[n++]=suffix[code];
            code=link[code];
        }
        if (used+n>=size) return 0;
        delta[used++]=code;
        while (n) delta[used++]=stack[--n];
        suffix[i-1]=suffix[i]=code;
    }
    return used==size;
}

int dosRows(DosStream *s,void *data,unsigned stride,unsigned rows)
{
    uint8_t *base=data,*p=data;
    if (!stride || stride>BLOCK) return 0;
    while (rows) {
        unsigned n=BLOCK/stride;
        if (n>rows) n=rows;
        unsigned len=n*stride;
        unsigned first=p==base?stride:0;
        if (!expandBlock(s,len)) return 0;
        if (first) memcpy(p,delta,first);
        for (unsigned j=first;j<len;j++) p[j]=delta[j]+*(p+j-stride);
        rows-=n;
        p+=len;
    }
    return 1;
}
