#include "board.h"
#include "dos_codec.h"
#include "dukenukem3d-master/source/DUKE3D.H"

// Both editions record 10-byte Watcom inputs in groups of 2520.
// Each group starts a new delta chain, even though it spans two LZW blocks.
enum { DOS_HEADER=24, ATOMIC_HEADER=675, ROW=10 };
static uint8_t recording[32768];
static DosStream stream;
static unsigned remaining,rows,indexInGroup,phase,number;

static int nextGroup(void)
{
    rows=remaining<RECSYNCBUFSIZ?remaining:RECSYNCBUFSIZ;
    indexInGroup=0;
    return rows && dosRows(&stream,recsync,ROW,rows);
}

static int openRecording(Camera *cam,unsigned n)
{
    unsigned size=sizeof recording;
    unsigned atomic=!duke13Con;
    char name[]="DEMO1.DMO";
    name[4]='0'+n;
    if (atomic) {
        int h=kopen4load(name,1);
        if (h<0) return 0;
        int len=kfilelength(h);
        int ok=len>ATOMIC_HEADER && (unsigned)len<=size && kread(h,recording,len)==len;
        kclose(h);
        if (!ok || (recording[4]!=116 && recording[4]!=117)) return 0;
        size=len;
    } else if (readDemo(n,recording,&size) || size<=DOS_HEADER) return 0;

    // Atomic inserts the version before the map and friendly fire before player count.
    const uint8_t *map=recording+4+atomic;
    const uint8_t *players=recording+8+2*atomic;
    unsigned episode=map[0],level=map[1],skill=map[2];
    if (episode>=3+atomic || level>=11 || skill<1 || skill>4 || players[0]!=1 || players[1]) return 0;
    memcpy(&remaining,recording,4);
    stream=(DosStream){recording,atomic?ATOMIC_HEADER:DOS_HEADER,size,atomic};
    if (!nextGroup()) return 0;

    ud.player_skill=ud.m_player_skill=skill;
    ud.m_monsters_off=ud.monsters_off=players[2]!=0;
    ud.respawn_monsters=ud.m_respawn_monsters=players[4]!=0;
    ud.respawn_items=ud.m_respawn_items=players[8]!=0;
    ud.respawn_inventory=ud.m_respawn_inventory=players[12]!=0;
    ud.from_bonus=ud.secretlevel=ud.eog=ud.pause_on=0;
    ud.last_level=lastsavedpos=-1;
    if (enterDukeDemo(cam,episode,level)) return 0;
    phase=0;
    number=n;
#ifdef __riscv
    debug_line(name);
#endif
    return 1;
}

static int nextRecording(Camera *cam,unsigned after)
{
    unsigned count=duke13Con?2:3;
    for (unsigned i=0;i<count;i++)
        if (openRecording(cam,1+(after+i)%count)) return 1;
    return 0;
}

int startDemo(Camera *cam)
{
    return nextRecording(cam,0);
}

int advanceDemo(Camera *cam,unsigned ms)
{
    phase+=(ms>250?250:ms)*30;
    while (phase>=1000) {
        phase-=1000;
        if (!remaining || (indexInGroup==rows && !nextGroup()))
            return nextRecording(cam,number);
        const uint8_t *r=(const uint8_t *)recsync+ROW*indexInGroup++;
        input *cmd=&inputfifo[movefifoplc&(MOVEFIFOSIZ-1)][0];
        cmd->avel=(signed char)r[0];
        cmd->horz=(signed char)r[1];
        memcpy(&cmd->fvel,r+2,2);
        memcpy(&cmd->svel,r+4,2);
        memcpy(&cmd->bits,r+6,4);
        totalclock+=TICSPERFRAME;
        domovethings();
        remaining--;
        // DOS records input before processinput handles a death. Play the
        // final death tick too. Only legacy demos can drift into a long wait.
        if ((duke13Con && sprite[ps[0].i].extra<=0) ||
            (ps[0].gm&(MODE_RESTART|MODE_EOL|MODE_MENU)))
            remaining=0;
    }
    syncCamera(cam);
    return 1;
}
