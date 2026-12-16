#include "board.h"
#include "dukenukem3d-master/source/DUKE3D.H"

extern short sh,last_zero,last_fifty;
static unsigned previous,age,logoCue;
extern short victoryFrame(long,short);
static short bonus;
static int mode,title,volume,slot,episodes;
static char *message;
enum { PLAY,INTRO,LOGOS,DEMO,MENU,ENDING,ENDCARD,RESULTS,TEAM,CREDITS };
#define PRESS(key) (edge&(1u<<PAD_##key))

static void picture(int tile)
{
    rotatesprite(0,0,65536,0,tile,0,0,2+8+16+64,0,0,xdim-1,ydim-1);
}

// BETASCREEN uses LOOKUP.DAT's title palette. The font, icons and save
// previews use the game palette. Translate only the background at shade 0.
static char titleMap[256];

static void titleBackground(void)
{
    char *normal=palookup[0];
    palookup[0]=titleMap;
    picture(BETASCREEN);
    palookup[0]=normal;
}

static void heading(char *text)
{
    rotatesprite(160<<16,19<<16,65536,0,MENUBAR,16,0,10,0,0,xdim-1,ydim-1);
    menutext(160,24,0,0,text);
}

static int controlWidth(const char *text)
{
    int width=0;
    while (*text) {
        width+=*text==' '?5:tilesizx[STARTALPHANUM+*text-'!'];
        text++;
    }
    return width;
}

static void drawControls(void)
{
    extern int gametextpal(int,int,char *,char,char);
    static const struct { int action; char *label; unsigned implicit; } controls[]={
        {ACT_MOVE_FORWARD,"FORWARD",1u<<PAD_UP}, {ACT_MOVE_BACKWARD,"BACK",1u<<PAD_DOWN},
        {ACT_TURN_LEFT,"TURN LEFT",1u<<PAD_LEFT}, {ACT_TURN_RIGHT,"TURN RIGHT",1u<<PAD_RIGHT},
        {ACT_OPEN,"USE"}, {ACT_STRAFE,"STRAFE"}, {ACT_FIRE,"FIRE"},
        {ACT_JUMP,"JUMP"}, {ACT_INVENTORY,"USE ITEM"}, {ACT_RUN,"RUN/WALK"},
        {ACT_NEXT_WEAPON,"NEXT WEAPON"}, {ACT_QUICK_KICK,"KICK"},
        {ACT_CROUCH,"CROUCH"}, {ACT_INVENTORY_RIGHT,"NEXT ITEM"},
        {ACT_MAP,"MAP"}, {ACT_PREVIOUS_WEAPON,"PREV WEAPON"},
        {ACT_INVENTORY_LEFT,"PREV ITEM"}, {ACT_MEDKIT,"MEDKIT"},
        {ACT_AUTORUN,"AUTO RUN"}, {ACT_SHRINK_SCREEN,"SHRINK"},
        {ACT_ENLARGE_SCREEN,"ENLARGE"}
    };
    struct { char key[PAD_NAME_SIZE]; char *label; } entries[ACT_COUNT];
    int count=0;
    int shared=actionBinding(ACT_OPEN)==actionBinding(ACT_STRAFE);
    for (unsigned i=0;i<sizeof controls/sizeof controls[0];i++) {
        int action=controls[i].action;
        unsigned mask=actionBinding(action);
        if (!mask || mask==controls[i].implicit || (shared && action==ACT_STRAFE)) continue;
        bindingName(action,entries[count].key);
        entries[count++].label=shared && action==ACT_OPEN?"USE/STRAFE":controls[i].label;
    }
    heading("CONTROLS");
    if (!count) return;
    int rows=(count+1)/2;
    int gap=rows>7?120/(rows-1):18;
    int y=95-(rows-1)*gap/2;
    // Let the combo column use more space when the left keys are short.
    int widths[2]={0,0};
    for (int i=0;i<count;i++) {
        int w=controlWidth(entries[i].key);
        if (w>54) w=4*strlen(entries[i].key);
        if (w>widths[i/rows]) widths[i/rows]=w;
    }
    int left=widths[0]>13?12:18;
    int right=widths[0]>13?166:148;
    if (count==1) left=90;
    for (int col=0;col<2;col++) {
        int start=col*rows,stop=start+rows;
        if (stop>count) stop=count;
        int x=col?right:left;
        int textX=x+widths[col]+8;
        for (int i=start;i<stop;i++) {
            int top=y+(i-start)*gap;
            char *key=entries[i].key,*label=entries[i].label;
            if (controlWidth(key)>54) minitext(x,top+2,key,2,26);
            else gametextpal(x,top,key,0,2);
            if (textX+controlWidth(label)>(col?310:right-10)) {
                if (!strcmp(label,"PREV WEAPON")) label="PREV WPN";
                else if (!strcmp(label,"NEXT WEAPON")) label="NEXT WPN";
                else if (!strcmp(label,"USE/STRAFE")) label="USE/STRF";
            }
            gametext(textX,top,label,0,26);
        }
    }
}

static void rootMenu(void)
{
    mode=MENU;
    cmenu(title?0:50);
}

static void toTitle(void)
{
    ud.recstat=0;
    FX_StopAllSounds();
    title=1;
    setbrightness(0,palette);
    rootMenu();
    dukeMusic(1);
#ifdef __riscv
    debug_line("TITLE");
#endif
}

#ifdef MEGADUKE_MENU_BENCH
void benchmarkStaticTitle(void) { toTitle(); }
#endif

int dukeInDemo(void) { return title && ud.recstat==2; }

static void afterIntro(Camera *cam,unsigned edge)
{
    title=1;
    setbrightness(0,palette);
    if (mode==INTRO) dukeMusic(1);
    if (startDemo(cam)) {
        mode=DEMO;
        if (PRESS(START)) rootMenu();
#ifdef __riscv
        debug_line("TITLE DEMO");
#endif
    } else toTitle();
}

void dukeIntro(void)
{
    ud.recstat=0;
    title=0;
    last_zero=0;
    // The 1.3D CON predates definevolumename and defineskillname.
    static const char *vols[]={"L.A. MELTDOWN","LUNAR APOCALYPSE","SHRAPNEL CITY"};
    static const char *skills[]={"PIECE OF CAKE","LET'S ROCK","COME GET SOME","DAMN I'M GOOD"};
    for (int i=0;i<3;i++) if (!volume_names[i][0]) strcpy(volume_names[i],vols[i]);
    for (int i=0;i<4;i++) if (!skill_names[i][0]) strcpy(skill_names[i],skills[i]);
    for (int i=0;i<256;i++) {
        const unsigned char *rgb=(const unsigned char*)titlepal+3*i;
        titleMap[i]=(char)getclosestcol(rgb[0],rgb[1],rgb[2]);
    }
    episodes=0;
    for (int i=0;i<4;i++) {
        if (!volume_names[i][0]) break;
        int h=kopen4load(level_file_names[11*i],1);
        if (h<0) break;
        kclose(h);
        episodes++;
    }
    dukeMusic(-1);
    mode=INTRO;
    openMovie(0);
}

void dukeEnding(void)
{
    dukeMusic(-1);
    FX_StopAllSounds();
    mode=ENDING;
    bonus=0;
    setview(0,0,xdim-1,ydim-1);
    setbrightness(0,ud.volume_number?palette:endingpal);
    age=0;
    if (ud.volume_number==1 || ud.volume_number==2) openMovie(ud.volume_number);
    ud.eog=0;
}

static void resumeGame(void)
{
    mode=PLAY;
    title=0;
    ps[0].gm=MODE_GAME;
    pus=pub=1;
    vscrn();
    memset((void*)KB_KeyDown,0,sizeof KB_KeyDown);
}

// Single-player dobonus() from GAME.C, advanced by the frontend clock.
// The exit already changed ud.level_number. Keep the old player until dismissal.
static int resultMap,resultFinal,resultStage,resultExit;

void dukeResults(int final)
{
    mode=RESULTS;
    resultMap=ud.volume_number*11+ud.last_level-1;
    resultFinal=final;
    resultStage=resultExit=age=0;
    dukeMusic(-1);
    FX_StopAllSounds();
    setview(0,0,xdim-1,ydim-1);
    setbrightness(0,palette);
    if (MusicToggle) sound(BONUSMUSIC);
}

static void resultTime(int y,long ticks)
{
    char text[16];
    snprintf(text,sizeof text,"%02ld:%02ld",ticks/(26*60)%60,ticks/26%60);
    gametext(151,y,text,0,26);
}

static void resultCount(int y,int count)
{
    char text[16];
    snprintf(text,sizeof text,"%d",count);
    gametext(150,y,text,0,26);
}

static void resultFrame(Camera *cam,unsigned edge)
{
    static const short speech[]={BONUS_SPEECH1,BONUS_SPEECH2,BONUS_SPEECH3,BONUS_SPEECH4};
    static const int idle[]={0,1,2,1};
    int tile=BONUSSCREEN+(ud.volume_number==1?5:0);
    struct player_struct *p=&ps[0];
    unsigned t=age*TICRATE/1000;
    if (!resultExit && t>10240) { age=1024*1000/TICRATE; t=1024; }
    if (!resultExit && edge && t>120) {
        if (t<780) { age=6500; t=780; }
        else { resultExit=1; age=t=0; }
    }
    if (resultExit && t>=320) {
        if (resultFinal) toTitle();
        else {
            if (enterDukeLevel(cam,ud.volume_number,ud.level_number,1) &&
                enterDukeLevel(cam,0,0,0)) gameexit("Cannot enter level");
            resumeGame();
        }
        return;
    }
    picture(tile);
    int pose=idle[(t>>5)&3];
    if (resultExit) {
        // Original exit animation starts at tick 1000000000 (phase 10).
        int frame=(10+(t>>4))%15;
        if (resultExit==1 && t>=80) {
            resultExit=2;
            sound(SHOTGUN_COCK);
            sound(speech[rand()&3]);
        }
        pose=frame>=6?0:(frame==2 || frame==3)?4:3;
        t=780;
    }
    if (pose) rotatesprite(199<<16,31<<16,65536,0,tile+pose,0,0,2+8+16+64,0,0,xdim-1,ydim-1);
    menutext(160,14,0,0,level_names[resultMap]);
    menutext(160,30,0,0,"COMPLETED");
    gametext(160,192,"PRESS ANY BUTTON TO CONTINUE",16,26);
    if (t>180) {
        gametext(10,68,"Your Time:",0,26);
        gametext(10,78,"Par time:",0,26);
        gametext(10,87,"3D Realms' Time:",0,26);
    }
    if (t>240) {
        if (resultStage<1) { resultStage=1; sound(PIPEBOMB_EXPLODE); }
        resultTime(69,p->player_par);
        resultTime(78,partime[resultMap]);
        resultTime(87,designertime[resultMap]);
    }
    if (t>360) {
        if (resultStage<2) { resultStage=2; sound(FLY_BY); }
        gametext(10,103,"Enemies Killed:",0,26);
        gametext(10,112,"Enemies Left:",0,26);
    }
    if (t>420) {
        if (resultStage<3) { resultStage=3; sound(PIPEBOMB_EXPLODE); }
        resultCount(102,p->actors_killed);
        int left=p->max_actors_killed-p->actors_killed;
        if (ud.player_skill>3) gametext(150,112,"N/A",0,26);
        else resultCount(112,left<0?0:left);
    }
    if (t>540) {
        gametext(10,129,"Secrets Found:",0,26);
        gametext(10,139,"Secrets Missed:",0,26);
    }
    if (t>600) {
        if (resultStage<4) { resultStage=4; sound(PIPEBOMB_EXPLODE); }
        resultCount(129,p->secret_rooms);
        resultCount(139,p->max_secret_rooms-p->secret_rooms);
    }
}

static void useSlot(Camera *cam,int write)
{
    if (dukeSlot(cam,slot,write)) {
        message=write?"SAVE FAILED":"EMPTY OR INVALID SAVE";
        cmenu(write?350:300);
    } else {
        lastsavedpos=slot;
        resumeGame();
    }
}

static int choose(int y,int step,int count,char **names)
{
    int x=probe(160,y,step,count);
    for (int i=0;i<count;i++) menutext(160,y+i*step,probey==i?sh:0,0,names[i]);
    return x;
}

int dukeAtTitle(void) { return title && mode==MENU; }
int dukePlaying(void) { return mode==PLAY; }

static int menuInput(Camera *cam,uint8_t *dst,unsigned edge)
{
    static char *mainItems[]={"NEW GAME","OPTIONS","LOAD GAME","HELP","CREDITS","QUIT GAME"};
    static char *pauseItems[]={"NEW GAME","SAVE GAME","LOAD GAME","OPTIONS","HELP","QUIT TO TITLE","QUIT GAME"};
    static const int mainIds[]={100,200,300,400,990,500};
    static const int pauseIds[]={1500,350,300,200,400,501,500};
    static char *options[]={"SCREEN SIZE","CROSSHAIR","SHADOWS","SOUND","MUSIC","ALWAYS RUN"};
    static int speech[]={JIBBED_ACTOR6,BONUS_SPEECH1,DUKE_GETWEAPON2,JIBBED_ACTOR5};
    char *items[5];
    short size;
    int x;
    memset((void*)KB_KeyDown,0,sizeof KB_KeyDown);
    KB_KeyDown[sc_UpArrow]=!!PRESS(UP);
    KB_KeyDown[sc_DownArrow]=!!PRESS(DOWN);
    KB_KeyDown[sc_LeftArrow]=!!PRESS(LEFT);
    KB_KeyDown[sc_RightArrow]=!!PRESS(RIGHT);
    KB_KeyDown[sc_Enter]=!!(PRESS(A)||PRESS(C));
    KB_KeyDown[sc_Escape]=!!PRESS(B);
    if (edge) message=NULL;
    switch (current_menu) {
    case 0:
    case 50:
        rotatesprite(160<<16,(title?28:32)<<16,65536,0,INGAMEDUKETHREEDEE,0,0,10,0,0,xdim-1,ydim-1);
        x=choose(67,16,title?6:7,title?mainItems:pauseItems);
        if (x==-1 && !title) resumeGame();
        else if (x==-1 && dukeInDemo()) mode=DEMO;
        if (x>=0) {
            if (title) last_zero=x;
            else last_fifty=x;
            cmenu(title?mainIds[x]:pauseIds[x]);
            if (current_menu==350 || current_menu==300) slotNames();
        }
        break;
    case 100:
        heading("SELECT EPISODE");
        for (int i=0;i<episodes;i++) items[i]=volume_names[i];
        x=choose(60,20,episodes,items);
        if (x>=0 && x<episodes) { volume=x; cmenu(110); }
        if (x==-1) rootMenu();
        break;
    case 110:
        heading("SELECT SKILL");
        for (int i=0;i<4;i++) items[i]=skill_names[i];
        x=choose(70,19,4,items);
        if (x==-1) cmenu(100);
        if (x>=0) {
            ud.player_skill=ud.m_player_skill=x+1;
            ud.respawn_monsters=ud.m_respawn_monsters=x==3;
            ud.m_monsters_off=ud.monsters_off=0;
            ud.respawn_items=ud.m_respawn_items=0;
            ud.respawn_inventory=ud.m_respawn_inventory=0;
            ud.from_bonus=ud.secretlevel=ud.eog=0;
            ud.last_level=-1;
            lastsavedpos=-1;
            if (enterDukeLevel(cam,volume,0,0)) { message="MAP NOT FOUND"; break; }
            resumeGame();
            globalskillsound=speech[x];
            sound(globalskillsound);
        }
        break;
    case 200:
        heading("OPTIONS");
        x=probe(46,46,19,6);
        if (x==-1) { rootMenu(); break; }
        if (PRESS(LEFT)||PRESS(RIGHT)) x=probey;
        size=ud.screen_size;
        bar(224,46,&size,-4,x==0,0,0);
        int changed=size!=ud.screen_size || (x>=1 && x<=5);
        if (size!=ud.screen_size) { ud.screen_size=size; vscrn(); }
        if (x==1) ud.crosshair^=1;
        if (x==2) ud.shadows^=1;
        if (x==3) { SoundToggle^=1; if (!SoundToggle) FX_StopAllSounds(); }
        if (x==4) { MusicToggle^=1; dukeMusic(title); }
        if (x==5) ud.auto_run^=1;
        if (changed && saveOptions()) message="SETTINGS NOT SAVED";
        for (int i=0;i<6;i++) {
            int on=i==1?ud.crosshair:i==2?ud.shadows:i==3?SoundToggle:i==4?MusicToggle:ud.auto_run;
            menutext(50,46+19*i,i==probey?sh:0,0,options[i]);
            if (i) menutext(236,46+19*i,0,0,on?"ON":"OFF");
        }
        break;
    case 300:
    case 350:
        picture(MENUSCREEN);
        heading(current_menu==300?"LOAD GAME":"SAVE GAME");
        x=probe(228,54,12,10);
        dispnames();
        slotPreview(probey,dst);
        if (x==-1) rootMenu();
        if (x>=0) {
            slot=last_threehundred=x;
            if (current_menu==300) useSlot(cam,0);
            else cmenu(1000+x);
        }
        break;
    case 400:
        drawControls();
        if (edge) rootMenu();
        break;
    case 990:
        if (openMovie(3)) mode=TEAM;
        else rootMenu();
        break;
    default:
        gametext(160,88,current_menu==500?"QUIT GAME?":current_menu==501?"QUIT TO TITLE?":
            current_menu==1500?"START NEW GAME?":current_menu==15000?"LOAD LAST GAME?":"SAVE TO THIS SLOT?",0,10);
        gametext(160,112,"A YES     B NO",0,10);
        if (KB_KeyDown[sc_Escape]) {
            if (current_menu==15000) { resumeGame(); ps[0].gm=MODE_RESTART; }
            else if (current_menu>=1000 && current_menu<1010) cmenu(350);
            else rootMenu();
        } else if (KB_KeyDown[sc_Enter]) {
            if (current_menu==500) return -1;
            if (current_menu==501) toTitle();
            else if (current_menu==1500) cmenu(100);
            else if (current_menu==15000) { slot=lastsavedpos; useSlot(cam,0); }
            else useSlot(cam,1);
        }
    }
    if (message) gametext(160,182,message,0,10);
    return 1;
}

// Track physical button edges once per frame, independently of simulation ticks.
#define KEY(k) (1u<<PAD_##k)
static const uint16_t stuffCode[]={KEY(A),KEY(C),KEY(UP),KEY(B),KEY(UP),KEY(B),KEY(A),KEY(DOWN)};
static const uint16_t godCode[]={
    KEY(C),KEY(RIGHT),KEY(A),KEY(LEFT),KEY(A),KEY(UP),
    KEY(C),KEY(RIGHT),KEY(A),KEY(LEFT),KEY(A),KEY(UP)
};
#undef KEY
enum { GOD_LEN=sizeof godCode/sizeof godCode[0], STUFF_LEN=sizeof stuffCode/sizeof stuffCode[0] };
static uint16_t history[GOD_LEN];

void resetPadCheats(void)
{
    memset(history,0,sizeof history);
}

static void checkPadCheats(unsigned edge)
{
    if (sprite[ps[0].i].extra<=0 || (edge&(edge-1))) {
        resetPadCheats();
        return;
    }
    if (!edge) return;
    memmove(history,history+1,(GOD_LEN-1)*sizeof history[0]);
    history[GOD_LEN-1]=edge;
    if (!memcmp(history,godCode,sizeof godCode))
        toggleGodMode();
    else if (!memcmp(history+(GOD_LEN-STUFF_LEN),stuffCode,sizeof stuffCode))
        giveEverything();
    else return;
    resetPadCheats();
}

// Only the title menu can have a running demo behind it.
int dukeUi(Camera *cam,uint8_t *dst,unsigned pad,unsigned ms)
{
    unsigned edge=pad&~previous;
    previous=pad;
    pumpMusic();
    if (dukeInDemo() && PRESS(START) && (mode==DEMO || mode==MENU)) {
        if (mode==DEMO) rootMenu();
        else mode=DEMO;
        message=NULL;
        edge=0;
    }
    if (mode==MENU && !title && current_menu!=15000 && PRESS(START)) {
        message=NULL;
        resumeGame();
        return 1;
    }
    if (mode==PLAY) {
        if (ps[0].gm==MODE_MENU && current_menu==15000) mode=MENU;
        else if (PRESS(START)) {rootMenu(); edge=0;}
        else {
            checkPadCheats(edge);
            return 0;
        }
        resetPadCheats();
    }
    build_set_frame(dst);
    pollVoices();
    age+=ms;
    if (mode==INTRO) {
        if (movieFrame(dst,ms,edge)) return 1;
        if (edge) { afterIntro(cam,edge); edge=ms=0; }
        else { mode=LOGOS; age=0; logoCue=0; setbrightness(0,drealms); dukeMusic(1); }
    }
    if (mode==LOGOS) {
        if (!edge && (age<4500 || (age<8500 && logoSoundPlaying()))) {
            if (age<1500) picture(DREALMS);
            else {
                if (age-ms<1500) setbrightness(0,titlepal);
                picture(BETASCREEN);
                int t=(age-1500)*120/1000;
                // GAME.C Logo(): one blast per zoom. Fire on the first frame
                // past each threshold even if a slow frame missed its start.
                if (t>120 && logoCue==0) { sound(PIPEBOMB_EXPLODE); logoCue=1; }
                if (t>220 && logoCue==1) { sound(PIPEBOMB_EXPLODE); logoCue=2; }
                if (t>120) rotatesprite(160<<16,104<<16,(t>180?60:t-120)<<10,0,DUKENUKEM,0,0,10,0,0,xdim-1,ydim-1);
                if (t>220) rotatesprite(160<<16,129<<16,(t>250?30:t-220)<<11,0,THREEDEE,0,0,10,0,0,xdim-1,ydim-1);
            }
            return 1;
        }
        afterIntro(cam,edge);
        edge=ms=0;
    }
    if (mode==ENDING) {
        if (!ud.volume_number && !edge && age<10000) {
            clearview(0);
            rotatesprite(0,50<<16,65536,0,VICTORY1,0,0,2+8+16+64,0,0,xdim-1,ydim-1);
            bonus=victoryFrame(age*120/1000,bonus);
            return 1;
        }
        if (movieFrame(dst,ms,edge)) return 1;
        setbrightness(0,palette);
        age=0;
        mode=ENDCARD;
        if (ud.volume_number==2 && !edge) openMovie(4);
        edge=0;
    }
    if (mode==ENDCARD) {
        if (ud.volume_number<2 && age<5000 && !edge) {
            picture(3292+ud.volume_number);
            return 1;
        }
        if (movieFrame(dst,ms,edge)) return 1;
        dukeResults(1);
        edge=0;
    }
    if (mode==RESULTS) { resultFrame(cam,edge); return 1; }
    if (mode==TEAM || mode==CREDITS) {
        if (movieFrame(dst,ms,edge)) return 1;
        if (mode==TEAM && !edge && openMovie(4)) { mode=CREDITS; return 1; }
        rootMenu();
        edge=0;
    }
    if (dukeInDemo() && !advanceDemo(cam,ms)) toTitle();
    if (dukeInDemo()) {
        pub=pus=1;
        renderDuke(dst);
        if (mode==DEMO) return 1;
    } else if (title) titleBackground();
    else {
        pub=pus=1;
        renderDuke(dst);
        if (current_menu==50 && !edge) slotPicture(dst);
    }
    extern long menuClock;
    menuClock=age*120/1000;
    sh=sintable[(menuClock<<4)&2047]>>11;
    return menuInput(cam,dst,edge);
}
