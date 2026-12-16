#include "board.h"
#include "dukenukem3d-master/source/DUKE3D.H"

// Keep the original MDK1 layout for native single-player slots.
#define FIELDS(X) \
 X(numwalls) X(numsectors) X(wall) X(sector) X(sprite) \
 X(headspritesect) X(prevspritesect) X(nextspritesect) \
 X(headspritestat) X(prevspritestat) X(nextspritestat) \
 X(numcyclers) X(cyclers) X(po) X(numanimwalls) X(animwall) X(msx) X(msy) \
 X(spriteqloc) X(spriteqamount) X(spriteq) X(mirrorcnt) X(mirrorwall) X(mirrorsector) \
 X(show2dsector) X(show2dwall) X(show2dsprite) X(numclouds) X(clouds) X(cloudx) X(cloudy) \
 X(hittype) X(lockclock) X(pskybits) X(pskyoff) X(animatecnt) \
 X(animatesect) X(animategoal) X(animatevel) X(earthquaketime) X(ud) X(camsprite) \
 X(numplayersprites) X(randomseed) X(global_random) X(parallaxyscale) X(tempwallptr) \
 X(cloudtotalclock) X(ototalclock) X(fricxv) X(fricyv) X(everyothertime) X(numinterpolations) X(startofdynamicinterpolations)

typedef struct {
    uint32_t magic,hash,clockTicks;
    uint8_t episode,level,skill,edition; // Last byte was padding in unmarked MDK1.
} Header;
_Static_assert(sizeof(Header)==16,"MDK1 preview offset");
typedef struct {
    Header info;
    uint8_t image[82][132];
} Preview;
static Preview preview;
static uint8_t picture[82][132];

void slotPicture(const uint8_t *dst)
{
    for (int y=0;y<82;y++)
        for (int x=0;x<132;x++)
            picture[y][x]=dst[(4+y*192/82)*320+16+x*288/132];
}

typedef struct {
    Preview preview;
    struct player_struct player;
    uint8_t refs[MAXSPRITES];
    uint32_t moving[MAXANIMATES],interp[MAXINTERPOLATIONS];
#define MEMBER(n) __typeof__(n) n;
    FIELDS(MEMBER)
} Snapshot;
typedef char fitsCache[sizeof(Snapshot)<=DUKE_SAVE_SIZE?1:-1];

#define SAVE_MAGIC 0x314b444d
static unsigned saveEdition(void)
{
    return duke13Con?13:15;
}

static int validHeader(const Header *h)
{
    return h->magic==SAVE_MAGIC && h->episode<(duke13Con?3:4) && h->level<11 && h->skill<=4 &&
           (!h->edition || h->edition==saveEdition());
}

#include "dos_save.inc"

static int readSlotHeader(int slot,int image)
{
    unsigned bytes=image?17000:128;
    if (slotReadPrefix(slot,dosFile,&bytes) || bytes<4) return 0;
    char *name=ud.savegame[slot];
    if (!memcmp(dosFile,"MDK1",4)) {
        unsigned n=image?sizeof preview:sizeof preview.info;
        if (bytes<n) return 0;
        memcpy(&preview,dosFile,n);
        Header *h=&preview.info;
        if (h->edition && h->edition!=saveEdition()) return -1;
        if (!validHeader(h)) return 0;
        snprintf(name,sizeof ud.savegame[slot],"%.20s",level_names[h->episode*11+h->level]);
        return 1;
    }
    DosStream io={dosFile,0,bytes,0};
    DosHeader *h=(DosHeader*)(platform_assets()+PLATFORM_ASSET_SIZE-DUKE_SAVE_SIZE);
    if (!dosHeader(&io,h,image)) return 0;
    if (!duke13Con) return -1;
    preview.info=(Header){SAVE_MAGIC,0,0,h->episode,h->level,h->skill,13};
    unsigned i=0;
    for (;i<sizeof h->name && h->name[i];i++) {
        unsigned char c=h->name[i];
        name[i]=(c>=32 && c<127)?c:'?';
    }
    name[i]=0;
    if (image)
        for (int y=0;y<82;y++)
            for (int x=0;x<132;x++)
                preview.image[y][x]=h->thumbnail[y*100/82*160+x*160/132];
    return 1;
}

void slotNames(void)
{
    for (int i=0;i<10;i++) {
        int result=readSlotHeader(i,0);
        if (result<=0) strcpy(ud.savegame[i],result?"OTHER VERSION":"EMPTY");
    }
    lastprobey=-1;
}

void slotPreview(int slot,uint8_t *dst)
{
    if (slot!=lastprobey) {
        if (readSlotHeader(slot,1)<=0) preview.info.magic=0;
        lastprobey=slot;
    }
    Header *h=&preview.info;
    if (!validHeader(h)) {
        menutext(69,96,0,0,!strcmp(ud.savegame[slot],"OTHER VERSION")?"N/A":"EMPTY");
        return;
    }
    for (int y=0;y<82;y++)
        memcpy(dst+(56+y)*320+42,preview.image[y],132);
    char text[48];
    snprintf(text,sizeof text,"EPISODE %d   LEVEL %d   SKILL %d",1+h->episode,1+h->level,h->skill);
    gametext(160,170,text,0,10);
}

static uint32_t snapshotHash(Snapshot *s)
{
    const uint8_t *p=(const uint8_t*)s;
    uint32_t h=2166136261u;
    for (unsigned i=8;i<sizeof *s;i++) h=(h^p[i])*16777619u;
    return h;
}

DukeOptions currentOptions(void)
{
    return (DukeOptions){ud.screen_size,ud.crosshair,ud.shadows,SoundToggle,MusicToggle,ud.auto_run,FXVolume,MusicVolume};
}

void applyOptions(DukeOptions o)
{
    ud.screen_size=o.screenSize;
    ud.crosshair=o.crosshair;
    ud.shadows=o.shadows;
    SoundToggle=o.sound;
    MusicToggle=o.music;
    ud.auto_run=o.alwaysRun;
    FXVolume=o.fxVolume;
    MusicVolume=o.musicVolume;
    mixer_volume(o.fxVolume,o.musicVolume);
}

static uint32_t encode(long *p)
{
#define OFFSET(a,id) if ((uintptr_t)p-(uintptr_t)a<sizeof a) return (id<<24)|((uintptr_t)p-(uintptr_t)a);
    OFFSET(sector,1)
    OFFSET(wall,2)
    OFFSET(sprite,3)
#undef OFFSET
    return 0;
}

static int saveSnapshot(Snapshot *s,int slot)
{
    if ((unsigned)ps[0].i>=MAXSPRITES || ps[0].cursectnum<0 || sprite[ps[0].i].extra<=0 ||
        (unsigned)animatecnt>MAXANIMATES || (unsigned)numinterpolations>MAXINTERPOLATIONS) return -1;
    memset(s,0,sizeof *s);
#define SAVE(n) memcpy(&s->n,&n,sizeof n);
    FIELDS(SAVE)
#undef SAVE
    s->preview.info=(Header){SAVE_MAGIC,0,totalclock,ud.volume_number,ud.level_number,ud.player_skill,saveEdition()};
    memcpy(s->preview.image,picture,sizeof picture);
    s->player=ps[0];
    s->player.palette=NULL;
    s->player.scream_voice=-1;
    s->player.gm=MODE_GAME;
    for (int i=0;i<MAXSPRITES;i++) {
        for (int k=1;k<=5;k+=k==1?3:1) {
            long *v=&s->hittype[i].temp_data[k];
            uint32_t off=(uint32_t)*v-(uint32_t)(uintptr_t)script;
            if (off<sizeof script) {
                s->refs[i]|=1<<k;
                *v=off;
            }
        }
    }
    for (int i=0;i<animatecnt;i++)
        if (!(s->moving[i]=encode(animateptr[i]))) return -1;
    for (int i=0;i<numinterpolations;i++)
        if (!(s->interp[i]=encode(curipos[i]))) return -1;
    s->preview.info.hash=snapshotHash(s);
    unsigned bytes=sizeof *s;
    return slotTransfer(slot,1,s,&bytes);
}

static long *decode(uint32_t ref)
{
    unsigned n=ref&0xffffff;
#define ADDRESS(a,id) if (ref>>24==id && n<=sizeof a-sizeof(long)) return (long*)((char*)a+n);
    ADDRESS(sector,1)
    ADDRESS(wall,2)
    ADDRESS(sprite,3)
    return NULL;
}

int dukeSlot(Camera *camera,int slot,int write)
{
    Snapshot *s=(Snapshot*)(platform_assets()+PLATFORM_ASSET_SIZE-DUKE_SAVE_SIZE);
    if ((unsigned)slot>=10) return -1;
    if (write) return saveSnapshot(s,slot);
    unsigned bytes=4;
    if (slotReadPrefix(slot,dosFile,&bytes) || bytes<4) return -1;
    if (memcmp(dosFile,"MDK1",4)) {
        if (!duke13Con) return -1;
        bytes=sizeof dosFile;
        if (slotTransfer(slot,0,dosFile,&bytes)) return -1;
        return loadDos(camera,(DosState*)s,bytes);
    }
    bytes=sizeof *s;
    if (slotTransfer(slot,0,s,&bytes) || bytes!=sizeof *s || !validHeader(&s->preview.info) || s->preview.info.hash!=snapshotHash(s) ||
        s->ud.volume_number!=s->preview.info.episode || s->ud.level_number!=s->preview.info.level ||
        s->ud.player_skill!=s->preview.info.skill || s->ud.multimode!=1 ||
        (unsigned)s->animatecnt>MAXANIMATES || (unsigned)s->numinterpolations>MAXINTERPOLATIONS ||
        (unsigned)s->numwalls>MAXWALLS || (unsigned)s->numsectors>MAXSECTORS ||
        (unsigned)s->player.i>=MAXSPRITES || (unsigned)s->player.cursectnum>=s->numsectors) return -1;
    // Old MDK1 has no edition marker. A byte offset from the other CON can
    // be in bounds but point into an unrelated instruction. Check it against
    // the actual action, move and AI addresses in the compiled program.
    unsigned codeBytes=(unsigned)(scriptptr-script)*sizeof *script;
    if (codeBytes>sizeof script) return -1;
    if (!s->preview.info.edition) {
        memset(dosFile,0,MAXSCRIPTSIZE);
        for (long *word=script;word<scriptptr;word++) {
            uint32_t offset=(uint32_t)*word-(uint32_t)(uintptr_t)script;
            if (offset<codeBytes && !(offset&3)) dosFile[offset/4]=1;
        }
    }
    for (int i=0;i<s->animatecnt;i++) if (!decode(s->moving[i])) return -1;
    for (int i=0;i<s->numinterpolations;i++) if (!decode(s->interp[i])) return -1;
    for (int i=0;i<MAXSPRITES;i++)
        for (int k=1;k<=5;k+=k==1?3:1)
            if (s->refs[i]&(1<<k)) {
                long *v=&s->hittype[i].temp_data[k];
                if ((uint32_t)*v>=codeBytes || (*v&3) ||
                    (!s->preview.info.edition && !dosFile[*v/4])) return -1;
                *v=(long)((uintptr_t)script+*v);
            }
    DukeOptions options=currentOptions();
    if (enterDukeLevel(camera,s->ud.volume_number,s->ud.level_number,0)) return -1;
#define LOAD(n) memcpy(&n,&s->n,sizeof n);
    FIELDS(LOAD)
    // Older port saves did not initialize the one-based completed map index.
    ud.last_level=ud.level_number+1;
    // Earlier MDK1 saves put 1.3D flames in the active or sleeping actor lists.
    if (duke13Con) for (int i=0;i<MAXSPRITES;i++) {
        spritetype *sp=&sprite[i];
        if ((sp->statnum==1 || sp->statnum==2) && (sp->picnum==FIRE || sp->picnum==FIRE2)) {
            sp->clipdist=32;
            hittype[i].timetosleep=0;
            initFireEffect(i);
        }
    }
    // Keep the current configuration when restoring ud.
    applyOptions(options);
    totalclock=s->preview.info.clockTicks;
    ps[0]=s->player;
    for (int i=0;i<animatecnt;i++) animateptr[i]=decode(s->moving[i]);
    for (int i=0;i<numinterpolations;i++) {
        curipos[i]=decode(s->interp[i]);
        bakipos[i]=*curipos[i];
    }
    setpal(&ps[0]);
    vscrn();
    syncCamera(camera);
    return 0;
}

