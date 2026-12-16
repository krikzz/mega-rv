// This file has been modified from Ken Silverman's original release
/* Build v7 loadboard/inside and CACHE1D group access adapted for Mega-RV.
 * Build Engine & Tools copyright (c) 1993-1997 Ken Silverman.
 * See dukenukem3d-master/SRC/ENGINE.C, BUILD.H and CACHE1D.C. */
#include "board.h"
#include "dukenukem3d-master/source/NAMES.H"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(sizeof(sectortype)==40 && sizeof(walltype)==32 &&
               sizeof(spritetype)==44, "Build requires 32-bit long");
Board board;
static uint8_t needed[MAXTILES];

static unsigned word(const uint8_t *p)
{
    return p[0] | p[1]<<8;
}

static uint32_t dword(const uint8_t *p)
{
    return word(p) | (uint32_t)word(p+2)<<16;
}

static int markTile(int id)
{
    if ((unsigned)id>=MAXTILES) return 0;
    needed[id]=1;
    return 1;
}

static int parseMap(uint8_t *p,unsigned length)
{
    if (length<26 || dword(p)!=7) return 0;
    Camera *c=&board.start;
    *c=(Camera){.x=(int)dword(p+4),.y=(int)dword(p+8),.z=(int)dword(p+12),
                .ang=word(p+16)&2047,.sect=(short)word(p+18),.health=100,.ammo=48};
    board.sectors=word(p+20);
    unsigned off=22+40*board.sectors;
    if (!board.sectors || board.sectors>MAXSECTORS || off+4>length) return 0;
    const sectortype *sectors=(sectortype *)(p+22);
    board.walls=word(p+off);
    const walltype *walls=(walltype *)(p+off+2);
    off+=2+32*board.walls;
    if (board.walls>MAXWALLS || off+2>length) return 0;
    board.sprites=word(p+off);
    if (board.sprites>MAXSPRITES || off+2+44*board.sprites>length) return 0;
    const spritetype *sprites=(spritetype *)(p+off+2);
    for (int i=FANSPRITE;i<=FANSPRITEBROKE;i++) needed[i]=1;
    int end=0;
    for (int i=0;i<board.sectors;i++) {
        const sectortype *s=sectors+i;
        // E3L4 sector 183 is a valid two-wall loop.
        if (s->wallptr!=end || s->wallnum<2 || (end+=s->wallnum)>board.walls ||
            !markTile(s->ceilingpicnum) || !markTile(s->floorpicnum)) return 0;
        for (int j=s->wallptr;j<end;j++) {
            const walltype *w=walls+j;
            if (w->point2<s->wallptr || w->point2>=end ||
                w->nextsector < -1 || w->nextsector>=board.sectors ||
                w->x < -524288 || w->x>524288 || w->y < -524288 || w->y>524288 ||
                !markTile(w->picnum)) return 0;
        }
    }
    if (end!=board.walls || c->x < -524288 || c->x>524288 ||
        c->y < -524288 || c->y>524288) return 0;
    for (int i=0;i<board.sprites;i++) {
        const spritetype *sp=sprites+i;
        if ((unsigned)sp->sectnum>=(unsigned)board.sectors ||
            (unsigned)sp->statnum>=MAXSTATUS || (unsigned)sp->picnum>=MAXTILES) return 0;
        if (sp->picnum>FOF && sp->picnum!=APLAYER && !(sp->cstat&0x8000))
            markTile(sp->picnum);
    }
    for (int i=0;i<board.walls;i++) {
        const walltype *w=walls+i;
        if (w->nextwall < -1 || w->nextwall>=board.walls) return 0;
        if ((w->cstat&48) && w->nextsector>=0 && !markTile(w->overpicnum)) return 0;
    }
    return c->sect>=0 && c->sect<board.sectors;
}

typedef struct {
    ReadAt read;
    void *ctx;
    uint8_t *dir;
    unsigned count;
} Group;
typedef struct { unsigned pos,len; } Entry;

static Entry findEntry(const Group *g,const char *name)
{
    unsigned pos=16+16*g->count;
    for (unsigned i=0;i<g->count;i++) {
        const uint8_t *p=g->dir+16*i;
        unsigned len=dword(p+12);
        int j=0;
        while (j<12 && name[j] && (p[j]>='a' && p[j]<='z' ? p[j]-32 : p[j])==name[j]) j++;
        if (!name[j] && (j==12 || !p[j])) return (Entry){pos,len};
        pos+=len;
    }
    return (Entry){0,0};
}

static Group archive;
static uint8_t *mapData;
static unsigned mapOffset,mapBytes,mapCapacity;
static uint8_t *pool,*poolEnd;
static int ioError;

void build_fatal(const char *msg)
{
#ifdef __riscv
    platform_error(msg,0);
#else
    fprintf(stderr,"%s\n",msg);
    abort();
#endif
}

void *build_alloc(size_t bytes)
{
    bytes=(bytes+15)&~(size_t)15;
    if (bytes>(size_t)(poolEnd-pool)) build_fatal("Build arena full");
    pool+=bytes;
    return pool-bytes;
}

int build_read(unsigned pos,void *dst,unsigned len)
{
    if (pos>=mapOffset && pos-mapOffset<=mapBytes && len<=mapBytes-(pos-mapOffset)) {
        memcpy(dst,mapData+(pos-mapOffset),len);
        return 0;
    }
    int rc=archive.read(archive.ctx,pos,dst,len);
    if (rc) ioError=1;
    return rc;
}

void build_palette(unsigned char *bgr)
{
    for (int i=0;i<256;i++)
        for (int j=0;j<3;j++) board.rgb[3*i+j]=4*bgr[4*i+2-j];
#ifdef __riscv
    video_set_palette(board.rgb);
#endif
}

static const char *preloadArt(void)
{
    if (loadpics("TILES000.ART") || ioError) return "Invalid ART";
    // GAME.C marks mirrors after loadpics. wallscan still sets gotpic, but
    // must leave the reflected view intact instead of painting tile 560.
    tilesizx[MIRROR]=tilesizy[MIRROR]=0;
    for (int id=0;id<MAXTILES;id++) {
        int flags=picanm[id]&255;
        if (needed[id]!=1 || !(flags&192)) continue;
        int delta=(flags&192)==192 ? -1 : 1;
        for (int j=1;j<=(flags&63);j++) {
            int frame=id+j*delta;
            if ((unsigned)frame>=MAXTILES) return "ART animation range";
            if (!needed[frame]) needed[frame]=2;
        }
    }
    for (int id=0;id<MAXTILES;id++) {
        if (!needed[id] || !tilesizx[id] || !tilesizy[id]) continue;
        if (loadtile(id) || ioError) return "ART pixels";
        board.textures++;
    }
    return board.textures ? NULL : "No wall or floor textures";
}

int loadMap(const char *name)
{
    char path[13];
    size_t n=strlen(name);
    if (!n || n>12) return -1;
    for (unsigned i=0;i<=n;i++)
        path[i]=(name[i]>='a' && name[i]<='z')?name[i]-32:name[i];
    Entry e=findEntry(&archive,path);
    if (!e.len || e.len>mapCapacity) return -1;
    mapBytes=0;
    ioError=0;
    memset(needed,0,sizeof needed);
    board.textures=0;
    if (archive.read(archive.ctx,e.pos,mapData,e.len) || !parseMap(mapData,e.len)) return -1;
    mapOffset=e.pos;
    mapBytes=e.len;
    long x,y,z;
    short angle,sec;
    if (loadboard(path,&x,&y,&z,&angle,&sec) || sec<0 || ioError) return -1;
    board.start=(Camera){.x=x,.y=y,.z=z,.ang=angle&2047,.sect=sec};
    return preloadArt() ? -1 : 0;
}

const char *loadBoard(ReadAt read,void *ctx,uint32_t size)
{
    int capacity;
    uint8_t *arena=platform_arena(&capacity);
    memset(&board,0,sizeof board);
    memset(needed,0,sizeof needed);
    if (size<16 || read(ctx,0,arena,16) || memcmp(arena,"KenSilverman",12)) return "GRP header";
    Group g={read,ctx,arena,dword(arena+12)};
    if (!g.count || g.count>4096 || 16*g.count>size-16 ||
        read(ctx,16,arena,16*g.count)) return "GRP directory";
    unsigned left=size-16-16*g.count;
    for (unsigned i=0;i<g.count;i++) {
        unsigned len=dword(arena+16*i+12);
        if (len>left) return "GRP truncated";
        left-=len;
    }
    if (findEntry(&g,"TABLES.DAT").len<8448 || findEntry(&g,"LOOKUP.DAT").len<1)
        return "Build tables";
    archive=g;
    ioError=0;
    mapBytes=0;
    pool=arena+16*g.count;
    poolEnd=arena+capacity;
    long *offsets=build_alloc((g.count+1)*sizeof(long));
    // CACHE1D also lives in the NOLOAD region. Clear it before mounting.
#ifdef __riscv
    extern unsigned char _build_start[],_build_end[];
    extern unsigned char _scratch_start[],_scratch_end[];
    memset(_scratch_start,0,(uintptr_t)_scratch_end-(uintptr_t)_scratch_start);
    memset(_build_start,0,(uintptr_t)_build_end-(uintptr_t)_build_start);
#endif
    build_mount((char *)arena,g.count,offsets);
    if (build_init() || ioError) return "Build tables";
    int lookup=kopen4load("LOOKUP.DAT",0);
    uint8_t count;
    if (lookup<0 || kread(lookup,&count,1)!=1 || kfilelength(lookup)<1+257*count+5*768 ||
        256u*numpalookups*count+262144u>(unsigned)(poolEnd-pool)) return "LOOKUP.DAT";
    kclose(lookup);
    mapCapacity=262144;
    mapData=build_alloc(mapCapacity);
    for (int i=0;i<768;i++) board.rgb[i]=palette[i]*4;
    return NULL;
}
