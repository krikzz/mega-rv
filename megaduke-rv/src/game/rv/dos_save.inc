// Registered DOS 1.3D, version 103. Later releases changed both the
// compression and the on-disk layout. Never cast DOS pointers to host pointers.
#include "dos_codec.h"
#include <stddef.h>

enum { DOS_CODE=20000, DOS_ACTORS=4096, DOS_HITS=2048, DOS_PLAYER=1362 };
static uint8_t dosFile[DOS_FILE_LIMIT] __attribute__((section(".dosfile")));
typedef struct {
    int32_t version;
    char name[19];
    int32_t episode,level,skill;
    uint8_t thumbnail[16000];
} DosHeader;

typedef struct {
    DosHeader h;
    int16_t walls;
    walltype w[8192];
    int16_t sectors;
    sectortype sec[1024];
    spritetype sp[4096];
    int16_t hs[1025],prevs[4096],nexts[4096],ht[1025],prevt[4096],nextt[4096];
    int16_t cycleCount,cycles[256][6];
    uint8_t players[16][DOS_PLAYER];
    struct player_orig starts[16];
    int16_t wallCount;
    uint8_t animated[512][6];
    int32_t mx[2048],my[2048];
    int16_t qpos,queue[64],mirrors,mw[64],ms[64];
    uint8_t automap[128],ptrs[DOS_CODE];
    uint32_t code[DOS_CODE],actors[DOS_ACTORS];
    uint8_t refs[DOS_HITS],hits[DOS_HITS][71];
    int32_t clock;
    int16_t skybits,sky[256];
    int32_t moving;
    int16_t movingSector[64];
    uint32_t offsets[64];
    int32_t goals[64],speeds[64];
    uint8_t quake;
    int16_t bonus,secret;
    int32_t monsters,items,inventory;
    uint8_t god;
    int32_t run,crosshair,noEnemies;
    int16_t last;
    uint8_t eog;
} DosState;

typedef char dosFits[sizeof(DosState)<=DUKE_SAVE_SIZE?1:-1];
typedef char dosAbi[sizeof(long)==4 && sizeof(struct player_orig)==16 &&
    sizeof(walltype)==32 && sizeof(sectortype)==40 && sizeof(spritetype)==44 &&
    offsetof(struct player_struct,aim_mode)==640?1:-1];

static int dosHeader(DosStream *io,DosHeader *h,int image)
{
    return dosRows(io,&h->version,4,1) && h->version==103 &&
        dosRows(io,h->name,19,1) && dosRows(io,&h->episode,4,1) &&
        dosRows(io,&h->level,4,1) && dosRows(io,&h->skill,4,1) &&
        (unsigned)h->episode<3 && (unsigned)h->level<11 && h->skill>=1 && h->skill<=4 &&
        (!image || dosRows(io,h->thumbnail,160,100));
}

static int dosRecords(DosStream *io,DosState *d)
{
    if (!dosHeader(io,&d->h,1)) return 0;
#define ROW(field,stride) if (!dosRows(io,&d->field,stride,sizeof d->field/(stride))) return 0
#define ONE(field) ROW(field,sizeof d->field)
    ONE(walls); ROW(w,32); ONE(sectors); ROW(sec,40); ROW(sp,44);
    ROW(hs,2); ROW(prevs,2); ROW(nexts,2); ROW(ht,2); ROW(prevt,2); ROW(nextt,2);
    ONE(cycleCount); ROW(cycles,12); ROW(players,DOS_PLAYER); ROW(starts,16);
    ONE(wallCount); ONE(animated); ROW(mx,4); ROW(my,4); ONE(qpos); ROW(queue,2);
    ONE(mirrors); ROW(mw,2); ROW(ms,2); ROW(automap,1);
    ROW(ptrs,1); ROW(code,4); ROW(actors,4); ROW(refs,1); ROW(hits,71);
    ONE(clock); ONE(skybits); ROW(sky,2); ONE(moving); ROW(movingSector,2);
    ROW(offsets,4); ROW(goals,4); ROW(speeds,4); ONE(quake); ONE(bonus); ONE(secret);
    ONE(monsters); ONE(items); ONE(inventory); ONE(god); ONE(run);
    ONE(crosshair); ONE(noEnemies); ONE(last); ONE(eog);
#undef ONE
#undef ROW
    return io->pos==io->limit;
}

// Packed Watcom 1.3D fields. The 1.5 source added aim_mode, subweapon,
// a twelfth weapon and longer names, and reduced the weapon history.
static void playerFields(const uint8_t *disk,struct player_struct *p)
{
#define PART(off,field,n) memcpy(&p->field,disk+(off),n)
    PART(0,zoom,640);
    PART(640,ang,12);
    PART(652,ammo_amount,22);
    PART(674,wackedbyactor,14);
    PART(688,holoduke_amount,50);
    PART(738,dummyplayersprite,14);
    PART(752,weaprecs,32);
    PART(1264,weapreccnt,4);
    PART(1268,rotscrnang,30);
    PART(1302,gm,7);
    PART(1309,name,13);
    PART(1322,inven_icon,10);
    PART(1333,gotweapon,11);
    PART(1344,refresh_inventory,1);
    PART(1349,toggle_key_flag,13);
#undef PART
    p->gm=MODE_GAME;
    p->wantweaponfire=-1;
    p->scream_voice=-1;
    p->palette=NULL;
    if ((unsigned)p->weapreccnt>16) p->weapreccnt=0;
}

static int conTables(const DosState *d)
{
    // The 1.5 compiler emits two extra words before the 1.3D bytecode.
    // Reconstruct and compare the tables rather than executing file data.
    unsigned words=scriptptr-script;
    if (words<4 || words>DOS_CODE+2) return 0;
    for (unsigned i=0;i<DOS_CODE;i++) {
        unsigned v=i+2<words?(uint32_t)script[i+2]:0;
        uint32_t off=v-(uint32_t)(uintptr_t)script;
        int ref=off<sizeof script;
        if (ref) v=off-8;
        if (!i) { ref=1; v=(words-3)*4; }
        if (d->code[i]!=v || d->ptrs[i]!=ref) return 0;
    }
    for (int i=0;i<DOS_ACTORS;i++) {
        unsigned v=actorscrptr[i]?(unsigned)(actorscrptr[i]-script)*4-8:0;
        if (d->actors[i]!=v) return 0;
    }
    return 1;
}

static void worldFields(const DosState *d)
{
#define COPY(field,live) memcpy(&live,&d->field,sizeof d->field)
    COPY(walls,numwalls); COPY(w,wall); COPY(sectors,numsectors);
    COPY(sec,sector); COPY(sp,sprite); COPY(hs,headspritesect);
    COPY(prevs,prevspritesect); COPY(nexts,nextspritesect); COPY(ht,headspritestat);
    COPY(prevt,prevspritestat); COPY(nextt,nextspritestat);
    COPY(cycleCount,numcyclers); COPY(cycles,cyclers); COPY(starts,po);
    COPY(wallCount,numanimwalls); COPY(mx,msx); COPY(my,msy);
    COPY(qpos,spriteqloc); COPY(queue,spriteq);
    COPY(mirrors,mirrorcnt); COPY(mw,mirrorwall); COPY(ms,mirrorsector);
    COPY(automap,show2dsector); COPY(clock,lockclock); COPY(skybits,pskybits);
    COPY(sky,pskyoff); COPY(moving,animatecnt); COPY(movingSector,animatesect);
    COPY(goals,animategoal); COPY(speeds,animatevel); COPY(quake,earthquaketime);
    COPY(bonus,ud.from_bonus); COPY(secret,ud.secretlevel);
    COPY(monsters,ud.respawn_monsters); COPY(items,ud.respawn_items);
    COPY(inventory,ud.respawn_inventory); COPY(god,ud.god);
    // enterDukeLevel already derived last_level from the validated map header.
    COPY(noEnemies,ud.monsters_off); COPY(eog,ud.eog);
#undef COPY
    for (int i=0;i<512;i++) {
        memcpy(&animwall[i].wallnum,d->animated[i],2);
        memcpy(&animwall[i].tag,d->animated[i]+2,4);
    }
    for (int i=0;i<DOS_HITS;i++) {
        struct weaponhit *hit=&hittype[i];
        memcpy(&hit->cgg,d->hits[i],1);
        memcpy(&hit->picnum,d->hits[i]+1,18);
        memcpy(&hit->floorz,d->hits[i]+19,52);
        static const int index[]={1,4,5};
        for (int j=0;j<3;j++) {
            int k=index[j];
            if (d->refs[i]&(1<<j)) {
                hit->temp_data[k]+=(long)(uintptr_t)(script+2);
            }
        }
    }
}

static int validLists(DosState *d,int status)
{
    uint8_t seen[4096]={0};
    int16_t *head=status?d->ht:d->hs,*next=status?d->nextt:d->nexts,*prev=status?d->prevt:d->prevs;
    for (int j=0;j<=1024;j++) {
        int prior=-1;
        for (int i=head[j];i!=-1;i=next[i]) {
            if ((unsigned)i>=4096 || seen[i] || prev[i]!=prior ||
                (status?d->sp[i].statnum:d->sp[i].sectnum)!=j) return 0;
            seen[i]=1;
            prior=i;
        }
    }
    for (int i=0;i<4096;i++) if (!seen[i]) return 0;
    return 1;
}

static int validWorld(DosState *d,struct player_struct *p)
{
    if (d->sectors<1 || d->sectors>1024 || d->walls<3 || d->walls>8192 ||
        (unsigned)d->moving>64 || (unsigned)d->mirrors>64 ||
        (unsigned)d->wallCount>512 || (unsigned)d->cycleCount>256 ||
        (unsigned)d->qpos>=64 || (unsigned)d->skybits>8 ||
        (unsigned)p->i>=DOS_HITS || d->sp[p->i].picnum!=APLAYER ||
        (unsigned)p->cursectnum>=d->sectors || (unsigned)p->curr_weapon>=11) return 0;
    if (p->inven_icon<0 || p->inven_icon>7 || d->sp[p->i].statnum==MAXSTATUS ||
        p->newowner< -1 || p->newowner>=DOS_HITS || p->on_crane< -1 || p->on_crane>=DOS_HITS)
        return 0;
    for (int i=0;i<d->cycleCount;i++)
        if ((unsigned)d->cycles[i][0]>=d->sectors) return 0;
    for (int i=0;i<d->wallCount;i++) {
        uint16_t index;
        memcpy(&index,d->animated[i],2);
        if (index>=d->walls) return 0;
    }
    for (int i=0;i<d->mirrors;i++)
        if ((unsigned)d->mw[i]>=d->walls || (unsigned)d->ms[i]>=d->sectors) return 0;
    for (int i=0;i<64;i++)
        if (d->queue[i]< -1 || d->queue[i]>=4096) return 0;
    for (int i=0;i<d->sectors;i++) {
        sectortype *s=&d->sec[i];
        if (s->wallptr<0 || s->wallnum<2 || s->wallptr+s->wallnum>d->walls ||
            (unsigned)s->ceilingpicnum>=MAXTILES || (unsigned)s->floorpicnum>=MAXTILES) return 0;
    }
    for (int i=0;i<d->walls;i++) {
        walltype *w=&d->w[i];
        if ((unsigned)w->point2>=d->walls || w->nextwall>=d->walls ||
            w->nextsector>=d->sectors || w->nextwall< -1 || w->nextsector< -1 ||
            (unsigned)w->picnum>=MAXTILES) return 0;
    }
    for (int i=0;i<4096;i++) {
        spritetype *s=&d->sp[i];
        if (s->statnum!=MAXSTATUS && (i>=DOS_HITS || (unsigned)s->sectnum>=d->sectors ||
            (unsigned)s->picnum>=MAXTILES)) return 0;
        if (i>=DOS_HITS) continue;
        if (d->refs[i]&~7) return 0;
        static const int offsets[]={51,63,67};
        for (int j=0;j<3;j++) if (d->refs[i]&(1<<j)) {
            uint32_t v;
            memcpy(&v,d->hits[i]+offsets[j],4);
            if ((v&3) || v>=d->code[0]) return 0;
        }
    }
    for (int i=0;i<d->moving;i++) {
        unsigned off=d->offsets[i];
        if ((unsigned)d->movingSector[i]>=d->sectors || off/40>=(unsigned)d->sectors || (off%40!=4 && off%40!=8)) return 0;
    }
    return validLists(d,0) && validLists(d,1);
}

static void restoreInterpolation(void)
{
    numinterpolations=startofdynamicinterpolations=0;
    for (int i=headspritestat[3];i>=0;i=nextspritestat[i]) {
        sectortype *s=&sector[sprite[i].sectnum];
        switch (sprite[i].lotag) {
        case 31: setinterpolation(&s->floorz); break;
        case 32: setinterpolation(&s->ceilingz); break;
        case 17: case 25:
            setinterpolation(&s->floorz); setinterpolation(&s->ceilingz); break;
        case 0: case 5: case 6: case 11: case 14: case 15: case 16: case 26: case 30:
            setsectinterpolate(i); break;
        }
    }
    startofdynamicinterpolations=numinterpolations;
    for (int i=0;i<animatecnt;i++) setinterpolation(animateptr[i]);
    for (int i=0;i<numinterpolations;i++) bakipos[i]=*curipos[i];
}

static int loadDos(Camera *cam,DosState *d,unsigned bytes)
{
    DosStream io={dosFile,0,bytes,0};
    struct player_struct p={0};
    if (!dosRecords(&io,d) || !conTables(d)) return -1;
    playerFields(d->players[0],&p);
    if (!validWorld(d,&p)) return -1;
    int skill=ud.player_skill;
    ud.player_skill=ud.m_player_skill=d->h.skill;
    if (enterDukeLevel(cam,d->h.episode,d->h.level,0)) {
        ud.player_skill=ud.m_player_skill=skill;
        return -1;
    }
    worldFields(d);
    ps[0]=p;
    spriteqamount=64;
    ud.m_respawn_monsters=ud.respawn_monsters;
    ud.m_respawn_items=ud.respawn_items;
    ud.m_respawn_inventory=ud.respawn_inventory;
    ud.m_monsters_off=ud.monsters_off;
    totalclock=ototalclock=cloudtotalclock=lockclock;
    for (int i=0;i<animatecnt;i++) animateptr[i]=(long*)((uint8_t*)sector+d->offsets[i]);
    restoreInterpolation();
    setpal(&ps[0]);
    vscrn();
    syncCamera(cam);
    return 0;
}
