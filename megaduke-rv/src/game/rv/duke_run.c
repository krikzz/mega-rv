#include "board.h"
#include "dukenukem3d-master/source/DUKE3D.H"

short numplayers=1, myconnectindex, connecthead, connectpoint2[MAXPLAYERS];
extern void build_fatal(const char *);
void gameexit(char *msg) { build_fatal(msg); }

int dukeCrashContext(char *out,size_t capacity)
{
    // Use fixed storage only. A corrupted sprite or sector index may have caused the trap.
    return snprintf(out,capacity,"E%dL%d skill=%d tick=%ld sector=%d pos=%ld,%ld,%ld angle=%d weapon=%d\r\n",
                    (int)ud.volume_number+1,(int)ud.level_number+1,(int)ud.player_skill,(long)movefifoplc,
                    (int)ps[0].cursectnum,(long)ps[0].posx,(long)ps[0].posy,(long)ps[0].posz,
                    (int)ps[0].ang,(int)ps[0].curr_weapon);
}

void syncCamera(Camera *cam)
{
    struct player_struct *p=&ps[0];
    cam->x=p->posx; cam->y=p->posy; cam->z=p->posz;
    cam->ang=p->ang; cam->sect=p->cursectnum;
    cam->health=sprite[p->i].extra;
    cam->ammo=p->ammo_amount[PISTOL_WEAPON];
    board.totalSecrets=p->max_secret_rooms;
    board.secrets=p->secret_rooms;
}

int startDuke(Camera *cam)
{
#ifdef __riscv
    extern unsigned char _duke_start[],_duke_end[];
    memset(_duke_start,0,(uintptr_t)_duke_end-(uintptr_t)_duke_start);
#endif
    connectpoint2[0]=-1;
    loadfromgrouponly=1;
    labelcode=(long *)sector;
    label=(char *)sprite;
    mymembuf=(char *)hittype;
#ifdef __riscv
    debug_line("GAME.CON");
#endif
    loadefs("GAME.CON",mymembuf);
#ifdef __riscv
    char info[128];
    snprintf(info,sizeof info,"CON bytes=%ld labels=%ld errors=%d",4L*(scriptptr-script),labelcnt,error);
    debug_line(info);
#endif
    if (error || max_player_health<=0) return -1;
    strcpy(fta_quotes[13],"PRESS A TO RESTART LEVEL");
    strcpy(fta_quotes[40],"PRESS START THEN SELECT HELP");
    genspriteremaps();
    ud.multimode=1;
    ud.player_skill=ud.m_player_skill=2;
    ud.last_level=-1;
    ud.fta_on=1;
    int configStatus=loadOptions();
#ifdef __riscv
    snprintf(info,sizeof info,"CFG=%s SIZE=%ld CROSSHAIR=%ld SHADOWS=%ld SOUND=%d MUSIC=%d FXVOL=%d MUSVOL=%d",
             configStatus<0?"DEFAULT":configStatus?"NEW":"SD",(long)ud.screen_size,(long)ud.crosshair,(long)ud.shadows,
             (int)SoundToggle,(int)MusicToggle,(int)FXVolume,(int)MusicVolume);
    debug_line(info);
#else
    (void)configStatus;
#endif
    static const int order[]={3,4,5,7,8,6,0,2,9,1};
    for (int i=0;i<10;i++) ud.wchoice[0][i]=order[i];
    ud.detail=1;
    // Prepare ART and the first map for the frontend without starting its song.
    int music=MusicToggle;
    MusicToggle=0;
    int result=enterDukeLevel(cam,0,0,0);
    MusicToggle=music;
    return result;
}

static int enterLevel(Camera *cam,int volume,int level,int mode)
{
    int carry=mode==MODE_EOL;
    int fresh=mode==MODE_GAME || mode==MODE_DEMO;
    int zoom=fresh?768:ps[0].zoom;
    if ((unsigned)volume>=4 || (unsigned)level>=11) return -1;
    FX_StopAllSounds();
    memset(Sound,0,sizeof Sound);
    memset(SoundOwner,0,sizeof SoundOwner);
    if (loadMap(level_file_names[11*volume+level])) return -1;
    ud.recstat=mode==MODE_DEMO?2:0;
    resetPadCheats();
    if (!carry) ud.god=0;
    memset(hittype,0,sizeof hittype);
    memset(sync,0,sizeof sync);
    if (!carry) memset(ps,0,sizeof ps);
    movefifoplc=0;
    everyothertime=0;
    global_random=0;
    ud.volume_number=ud.m_volume_number=volume;
    ud.level_number=ud.m_level_number=level;
    ud.last_level=level+1;
    ud.overhead_on=ud.scrollmode=0;
    lastvisinc=0;
    ps[0].posx=board.start.x; ps[0].posy=board.start.y;
    ps[0].posz=board.start.z; ps[0].ang=board.start.ang;
    ps[0].cursectnum=board.start.sect;
    // PREMAP.C newgame(): setupbackdrop can preserve a previous ocean sky.
    if (fresh) parallaxyscale=0;
    prelevel(mode);
    allignwarpelevators();
    resetpspritevars(mode);
    // prelevel marks tiles for precaching. Only actual visibility should
    // drive mirror and sector effects on the first frame (DOS docacheit).
    memset(gotpic,0,sizeof gotpic);
    ps[0].over_shoulder_on=0;
    ps[0].zoom=zoom;
    // PREMAP.C enterlevel(): use the final spawn sector, including on EOL.
    switch (sector[sprite[ps[0].i].sectnum].floorpicnum) {
    case HURTRAIL:
    case FLOORSLIME:
    case FLOORPLASMA:
        resetweapons(0);
        resetinventory(0);
        ps[0].gotweapon[PISTOL_WEAPON]=0;
        ps[0].ammo_amount[PISTOL_WEAPON]=0;
        ps[0].curr_weapon=KNEE_WEAPON;
        ps[0].kickback_pic=0;
        break;
    }
    resettimevars();
    vscrn();
#ifdef __riscv
    char viewport[64];
    snprintf(viewport,sizeof viewport,"VIEW=%ldx%ld SIZE=%ld",windowx2-windowx1+1L,windowy2-windowy1+1L,(long)ud.screen_size);
    debug_line(viewport);
#endif
    ps[0].gm=mode==MODE_DEMO?MODE_DEMO:MODE_GAME;
    setpal(&ps[0]);
    playerquitflag[0]=1;
    for (int i=0;i<numinterpolations;i++) bakipos[i]=*curipos[i];
    if (mode!=MODE_DEMO) dukeMusic(0);
    syncCamera(cam);
    return 0;
}

int enterDukeLevel(Camera *cam,int volume,int level,int carry)
{
    return enterLevel(cam,volume,level,carry?MODE_EOL:MODE_GAME);
}

int enterDukeDemo(Camera *cam,int volume,int level)
{
    return enterLevel(cam,volume,level,MODE_DEMO);
}

#define ACTION(k) ((unsigned)((actions>>ACT_##k)&1))
#define PRESSED(k) ((pressed>>ACT_##k)&1)
static void localActions(uint32_t pressed)
{
    if (PRESSED(MAP)) {
        ud.overhead_on=ud.overhead_on?0:2;
        ud.scrollmode=0;
    }
    int resize=(int)PRESSED(SHRINK_SCREEN)-(int)PRESSED(ENLARGE_SCREEN);
    int size=ud.screen_size+4*resize;
    if (resize && (unsigned)size<=64) {
        ud.screen_size=size;
        vscrn();
    }
    if (PRESSED(AUTORUN)) {
        ud.auto_run=!ud.auto_run;
        FTA(85+ud.auto_run,&ps[0]);
    }
    if (resize || PRESSED(AUTORUN)) saveOptions();
}

static unsigned commandBits(uint32_t actions,int running,int strafing)
{
    unsigned weapon=ACTION(NEXT_WEAPON)?12:ACTION(PREVIOUS_WEAPON)?11:0;
    return ACTION(JUMP)|(ACTION(CROUCH)<<1)|(ACTION(FIRE)<<2)|(running<<5)|
        (weapon<<8)|(ACTION(MEDKIT)<<16)|(ACTION(INVENTORY_LEFT)<<20)|
        (ACTION(QUICK_KICK)<<22)|(ACTION(INVENTORY_RIGHT)<<27)|
        ((ACTION(OPEN)&&!strafing)?1u<<29:0)|(ACTION(INVENTORY)<<30);
}

void tickDuke(Camera *cam,unsigned pad)
{
    if (ps[0].gm==MODE_MENU || (ps[0].gm&MODE_EOL)) return;
    // Do not trigger a single button while releasing a combination.
    static unsigned chord;
    unsigned active=padChords(pad);
    chord=(chord&pad)|active;
    pad&=~(chord&~active);
    uint32_t actions=gameActions(pad);
    uint32_t pressed=actions&~gameActions(cam->previous);
    cam->previous=pad;
    if (pressed) localActions(pressed);
    int turn=(int)ACTION(TURN_RIGHT)-(int)ACTION(TURN_LEFT);
    int running=ACTION(RUN)^!!ud.auto_run;
    int fwd=((int)ACTION(MOVE_FORWARD)-(int)ACTION(MOVE_BACKWARD))*(running?80:40);
    int side=ACTION(STRAFE)?turn*40:0;
    int a=ps[0].ang;
    input *cmd=&inputfifo[movefifoplc&(MOVEFIFOSIZ-1)][0];
    cmd->fvel=dmulscale9(fwd,sintable[(a+512)&2047],-side,sintable[a&2047]);
    cmd->svel=dmulscale9(fwd,sintable[a&2047],side,sintable[(a+512)&2047]);
    cmd->avel=ACTION(STRAFE)?0:turn*15;
    cmd->horz=0;
    cmd->bits=commandBits(actions,running,ACTION(STRAFE)&&turn);
    if (ud.overhead_on && ud.scrollmode) {
        ud.folfvel=fwd;
        ud.folavel=cmd->avel;
        cmd->fvel=cmd->svel=cmd->avel=0;
    }
    // GAME.CON uses ifhitspace (Open) for the death prompt, independent of bindings.
    if (sprite[ps[0].i].extra<=0) cmd->bits=(pad&(1u<<PAD_A))?1u<<29:0;
    totalclock+=TICSPERFRAME;
    pollVoices();
    domovethings();
    if (ps[0].gm&MODE_EOL) {
        if (ud.eog && !ud.from_bonus) dukeEnding();
        else dukeResults(0);
        return;
    }
    if (ps[0].gm&MODE_RESTART) {
        if (enterLevel(cam,ud.volume_number,ud.level_number,MODE_RESTART) &&
            enterDukeLevel(cam,0,0,0)) build_fatal("Cannot enter level");
    }
    syncCamera(cam);
}

void renderDuke(uint8_t *dst)
{
    build_set_frame(dst);
    displayrooms(0,65536);
    displayrest(65536);
}

volatile byte KB_KeyDown[MAXKEYBOARDSCAN];
short lastsavedpos=-1;
// MACT distance routines are only supplied as a DOS library.
int FindDistance2D(int dx,int dy)
{
    int x=klabs(dx),y=klabs(dy);
    if (y>x) { int tmp=x; x=y; y=tmp; }
    if (!y) return x;  // MACT386 returns the exact distance along either axis.
    int t=y+(y>>1);
    return x-(x>>5)-(x>>7)+(t>>2)+(t>>6);
}
int FindDistance3D(int dx,int dy,int dz)
{
    int x=klabs(dx),y=klabs(dy),z=klabs(dz);
    if (y>x) { int tmp=x; x=y; y=tmp; }
    if (z>x) { int tmp=x; x=z; z=tmp; }
    int t=y+z;
    return x-(x>>4)+(t>>2)+(t>>3);
}
