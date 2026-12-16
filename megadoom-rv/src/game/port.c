#include "controller.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include "doomdef.h"
#include "doomstat.h"
#include "d_main.h"
#include "g_game.h"
#include "m_menu.h"
#include "m_misc.h"
#include "p_setup.h"
#include "r_local.h"
#include "hu_stuff.h"
#include "st_stuff.h"
#include "v_video.h"
#include "z_zone.h"
#include "i_system.h"
#include "i_sound.h"
#include "s_sound.h"
#include "w_wad.h"
#include "everdrive.h"
#include "wad.h"

#define WAD_BASE platform_assets()
#define WAD_RAM PLATFORM_ASSET_SIZE
#define PAGE_BYTES 16384u
#define PAGE_COUNT (WAD_RAM / PAGE_BYTES)
static uint32_t file_size;
static uint32_t page_tag[PAGE_COUNT];
static char wad_path[MAX_STRING_LEN];
int numlumps;
lumpinfo_t *lumpinfo;
void **lumpcache;
int maketic, ticdup=1;
ticcmd_t netcmds[MAXPLAYERS][BACKUPTICS];
int mb_used, snd_MusicDevice, snd_SfxDevice, snd_DesiredMusicDevice, snd_DesiredSfxDevice;
char last_error[160];
static int game_crash_context(char *out, size_t size)
{
    return snprintf(out,size,
        "WAD: %.511s (%lu bytes)\r\n"
        "Episode: %d  Map: %d  Skill: %d  Demo: %d  State: %d\r\n"
        "Game tic: %d  Level tic: %d\r\n"
        "View X: %08X  Y: %08X  Angle: %08X\r\n",
        wad_path,(unsigned long)file_size,gameepisode,gamemap,gameskill,
        demoplayback,gamestate,gametic,leveltime,(unsigned)viewx,(unsigned)viewy,viewangle);
}

void I_Error(char *fmt,...) {
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(last_error,sizeof last_error,fmt,ap);
    va_end(ap);
    platform_error(last_error,(unsigned)__builtin_return_address(0));
}

// Keep the WAD selected across cache misses. Saves and settings can
// replace it, so select it again on the first subsequent SD read.
static void read_lump_data(uint32_t offset, byte *dst, unsigned len)
{
    if (file_size<=WAD_RAM) {
        memcpy(dst,WAD_BASE+offset,len);
        return;
    }
    int selected=0;
    while (len) {
        unsigned page=offset/PAGE_BYTES, slot=page%PAGE_COUNT;
        unsigned base=page*PAGE_BYTES, within=offset-base;
        byte *data=WAD_BASE+slot*PAGE_BYTES;
        if (page_tag[slot]!=page+1) {
            unsigned bytes=file_size-base;
            if (bytes>PAGE_BYTES) bytes=PAGE_BYTES;
            if (!selected) {
                if (platform_file_active()) I_Error("WAD read during save access");
                int rc=ed_fs_file_select_read(wad_path);
                if (rc) I_Error("WAD reopen (%d)",rc);
                selected=1;
            }
            if (ed_fs_file_read_at(0,base,data,bytes)) {
                I_Error("WAD read at %lu",(unsigned long)base);
            }
            page_tag[slot]=page+1;
        }
        unsigned n=PAGE_BYTES-within;
        if (n>len) n=len;
        memcpy(dst,data+within,n);
        dst+=n; offset+=n; len-=n;
    }
}

static int read_directory(void *ctx,uint32_t offset,void *dst,uint32_t n)
{
    const wad_file *w=ctx;
    uint32_t pos=offset-w->directory;
    if (pos>w->count*16 || n>w->count*16-pos) return -1;
    memcpy(dst,WAD_BASE+pos,n);
    return 0;
}

// Check the directory before committing to a file. Skip incomplete add-ons.
static int try_wad(uint32_t size, int mount)
{
    wad_file w;
    if (wad_open(&w,ed_fs_file_read_at,NULL,size) || !w.count || w.count>8192) return 0;
    if (ed_fs_file_read_at(0,w.directory,WAD_BASE,w.count*16)) I_Error("WAD directory");
    w.read=read_directory;
    w.ctx=&w;
    int map01=0,e1=0,e2=0,e4=0,palette_found=0,textures=0,title=0;
    for (unsigned i=0;i<w.count;i++) {
        wad_entry e;
        if (wad_get(&w,i,&e)) return 0;
        if (!strcmp(e.name,"MAP01")) map01=1;
        else if (!strcmp(e.name,"E1M1")) e1=1;
        else if (!strcmp(e.name,"E2M1")) e2=1;
        else if (!strcmp(e.name,"E4M1")) e4=1;
        else if (!strcmp(e.name,"PLAYPAL") && e.size>=768) palette_found=1;
        else if (!strcmp(e.name,"TEXTURE1")) textures=1;
        else if (!strcmp(e.name,"TITLEPIC")) title=1;
    }
    if ((!map01 && !e1) || !palette_found || !textures || !title) return 0;
    if (!mount) return 1;
    gamemode=map01 ? commercial : e4 ? retail : e2 ? registered : shareware;
    gamemission=map01 ? doom2 : doom;
    numlumps=w.count;
    lumpinfo=calloc(numlumps,sizeof(*lumpinfo));
    lumpcache=calloc(numlumps,sizeof(*lumpcache));
    if (!lumpinfo || !lumpcache) I_Error("directory allocation");
    for(int i=0;i<numlumps;i++) {
        wad_entry e;
        if(wad_get(&w,i,&e)) I_Error("lump %d",i);
        memcpy(lumpinfo[i].name,e.name,8);
        lumpinfo[i].position=e.offset;
        lumpinfo[i].size=e.size;
    }
    printf("  adding %s\n",strrchr(wad_path,'/')+1);
    file_size=size;
    if (size<=WAD_RAM && ed_fs_file_read_at(0,0,WAD_BASE,size)) I_Error("WAD read");
    return 1;
}

typedef struct {
    char *name;
    uint32_t size;
} wad_choice;

#define BOOT_TITLE APP_TITLE " " BUILD_STAMP

#ifndef DEMO_BENCH
static unsigned choose_wad(const wad_choice *files,unsigned count)
{
    enum { ROWS=12 };
    unsigned cursor=0,last=255;
    for (;;) {
        unsigned base=cursor/ROWS*ROWS;
        printf("\f%s\n\nSELECT WAD                 %u/%u\n\n",BOOT_TITLE,cursor+1,count);
        for (unsigned i=base;i<count && i<base+ROWS;i++) {
            const char *name=files[i].name;
            printf("%c %.33s\n",i==cursor ? '>' : ' ',name);
        }
        printf("\nUP/DOWN    LEFT/RIGHT PAGE\nA OR START TO PLAY\n");
        if (strlen(files[cursor].name)>33)
            printf("\n...%.33s",files[cursor].name+strlen(files[cursor].name)-33);
        for (;;) {
            unsigned pad=boot_pad(),press=pad&~last;
            last=pad;
            if (press&0xc0) {
                while (boot_pad()&0xc0) {}
                puts("\f" BOOT_TITLE);
                return cursor;
            }
            if (press&1) cursor=cursor ? cursor-1 : count-1;
            else if (press&2) cursor=(cursor+1)%count;
            else if (press&4) cursor=cursor>=ROWS ? cursor-ROWS : 0;
            else if (press&8) cursor=cursor+ROWS<count ? cursor+ROWS : count-1;
            else continue;
            break;
        }
    }
}
#endif

static void mount_wad(void)
{
    char name[MAX_STRING_LEN];
    uint16_t count;
    if (ed_dev_get_sibling(wad_path,"")) I_Error("ROM directory");
    size_t prefix=strlen(wad_path);
    if (!prefix) {
        strcpy(wad_path,"/");
        prefix=1;
    }
    if (prefix>1) wad_path[prefix-1]=0;
    if (ed_fs_dir_load(wad_path, DIR_OPT_SORTED) || ed_fs_dir_get_size(&count)) I_Error("Cannot list ROM directory");
    if (prefix>1) wad_path[prefix-1]='/';
    // Scratch area after the largest possible lump directory. The selected
    // file may overwrite it once the name and size have been copied out.
    wad_choice *files=(wad_choice *)(WAD_BASE+8192*16);
    char *next=(char *)(files+count);
    unsigned found=0;
    for (unsigned i=0;i<count;++i) {
        // The PI FIFO must be drained before requesting the next entry.
        FileInfo inf = {.file_name = name, .capacity = sizeof name};
        int rc = ed_fs_dir_get_recs(i, 1, sizeof name - 1);
        if (!rc) rc = ed_rx_next_rec(&inf);
        if (rc == ERR_PATH) continue;
        if (rc) I_Error("Directory record %u",i);
        size_t len=strlen(name);
        if (inf.is_dir || inf.size<12 || len<5 || prefix+len>=MAX_STRING_LEN ||
            strcasecmp(name+len-4,".wad") || strpbrk(name,"/\\:")) continue;
        if (next+len+1>(char *)(WAD_BASE+WAD_RAM)) I_Error("Too many WAD names");
        files[found++]=(wad_choice){next,inf.size};
        memcpy(next,name,len+1);
        next+=len+1;
    }
    // Finish draining the directory before opening any candidate.
    unsigned valid=0;
    for (unsigned i=0;i<found;i++) {
        strcpy(wad_path+prefix,files[i].name);
        if (ed_fs_file_select_read(wad_path)) continue;
        int ok=try_wad(files[i].size,found==1);
        if (ok && found==1) valid=1;
        else if (ok) files[valid++]=files[i];
    }
    if (!valid) I_Error("No Doom IWAD beside ROM");
    if (found>1) {
        unsigned pick=0;
#ifdef DEMO_BENCH
        // Unattended benchmarks use the reference shareware data.
        for (unsigned i=0;i<valid;i++)
            if (files[i].size==4196020) { pick=i; break; }
#else
        if (valid>1) pick=choose_wad(files,valid);
#endif
        strcpy(wad_path+prefix,files[pick].name);
        uint32_t size=files[pick].size;
        if (ed_fs_file_select_read(wad_path)) I_Error("WAD open");
        int ok=try_wad(size,1);
        if (!ok) I_Error("WAD changed");
    }
#ifdef BOOT_TRACE
    char msg[72];
    uint32_t sum=0;
    if (file_size<=WAD_RAM)
        for(unsigned j=0;j<file_size/4;j++) sum+=((uint32_t*)WAD_BASE)[j];
    snprintf(msg,sizeof msg,"WAD %lu sum=%08lx",(unsigned long)file_size,(unsigned long)sum);
    debug_line(msg);
#endif
}
int W_CheckNumForName(char *name) {
    char key[8]={0};
    for(int i=0;i<8 && name[i];i++)
        key[i]=name[i]>='a' && name[i]<='z' ? name[i]-32 : name[i];
    for(int i=numlumps-1;i>=0;i--)
        if(!memcmp(key,lumpinfo[i].name,8)) return i;
    return -1;
}
int W_GetNumForName(char *name) {
    int i=W_CheckNumForName(name);
    if(i<0) I_Error("missing %.8s",name);
    return i;
}
int W_LumpLength(int n) {
    if((unsigned)n>=(unsigned)numlumps) I_Error("bad index %d",n);
    return lumpinfo[n].size;
}
void W_ReadLump(int n,void *dst) {
    int len=W_LumpLength(n);
    read_lump_data(lumpinfo[n].position,dst,len);
}
void *W_CacheLumpNum(int n,int tag) {
    int len=W_LumpLength(n);
    if(!lumpcache[n]) {
        void *ptr=Z_Malloc(len,tag,&lumpcache[n]);
        W_ReadLump(n,ptr);
    } else Z_ChangeTag(lumpcache[n],tag);
    return lumpcache[n];
}
void *W_CacheLumpName(char *name,int tag) {return W_CacheLumpNum(W_GetNumForName(name),tag);}
void W_Reload(void) {}
byte *I_ZoneBase(int *size) {return platform_arena(size);}
byte *I_AllocLow(int n) {byte *p=calloc(1,n); if(!p) I_Error("heap"); return p;}
void I_SetPalette(byte *p) {
    video_set_palette(p);
}
byte *I_Framebuffer(void) {return video_framebuffer();}
void I_ReadScreen(byte *p) {memcpy(p,screens[0],SCREENWIDTH*SCREENHEIGHT);}
void I_UpdateNoBlit(void) {}
#ifdef DEMO_BENCH
#ifdef QUICK_TIMEDEMO
// Frame one is the time origin. Always measure the same 328 transitions.
static byte scans[329];
#else
static byte scans[5026];
#endif
static unsigned submitted;
void demo_finish(void) {
    if (submitted != sizeof scans) I_Error("Unexpected DEMO1 length");
    while (video_counter() == scans[submitted-2]) {}
    scans[submitted-1]=video_counter();
    debug_line("DEMO END");
    char line[80];
    snprintf(line,sizeof line,"RESULT %u %d %d %d",submitted,gametic,gameepisode,gamemap);
    debug_line(line);
    for(unsigned i=0;i<submitted;i+=32) {
        char *p=line;
        *p++='@';
        for(unsigned j=i;j<submitted && j<i+32;j++) {
            *p++="0123456789ABCDEF"[scans[j]>>4];
            *p++="0123456789ABCDEF"[scans[j]&15];
        }
        *p=0;
        debug_line(line);
    }
    debug_line("DEMO DONE");
    for(;;) {}
}
#endif
void I_FinishUpdate(void) {
    extern void music_fill(void);
    music_fill();
    video_present(screens[0]);
#ifdef DEMO_BENCH
    // FRAME waits until the previous conversion has been acknowledged.
    if(submitted>=sizeof scans) I_Error("DEMO1 overflow");
    if(submitted) scans[submitted-1]=video_counter();
    ++submitted;
#ifdef QUICK_TIMEDEMO
    if(submitted==1) {
        while (video_counter()!=1) {}
        debug_line("DEMO BEGIN");
    }
    if(submitted==sizeof scans) demo_finish();
#else
    if(submitted==2) debug_line("DEMO BEGIN");
    if(!(submitted%512)) debug_line("DEMO 512");
#endif
#endif
}
extern void load_options(void),save_options(void);
extern int set_save_path(const char *path);
void I_Quit(void) {
    save_options();
    platform_exit();
}
int I_GetTime(void) {return gametic;}
void I_WaitVBL(int n) {}
ticcmd_t *I_BaseTiccmd(void) {static ticcmd_t cmd; return &cmd;}
void NetUpdate(void) {}
void D_QuitNetGame(void) {}
byte *lump_address(int n) {
    W_LumpLength(n);
    if (file_size>WAD_RAM) return W_CacheLumpNum(n,PU_CACHE);
    return WAD_BASE+lumpinfo[n].position;
}
extern void D_Display(void),D_ProcessEvents(void);
extern boolean advancedemo;
extern void D_DoAdvanceDemo(void);
extern void G_BuildTiccmd(ticcmd_t *);
extern int messageToPrint;
int pad_run=1;

static void cycle_weapon(ticcmd_t *cmd,int direction) {
    player_t *p=&players[consoleplayer];
    if (gamestate!=GS_LEVEL || p->playerstate!=PST_LIVE || (cmd->buttons&BT_SPECIAL)) return;
    weapontype_t current=p->pendingweapon==wp_nochange ? p->readyweapon : p->pendingweapon;
    // The tic command encodes eight slots. Doom maps fists to the chainsaw
    // unless switching from the chainsaw with berserk active.
    if (current==wp_supershotgun) current=wp_shotgun;
    for (int step=1;step<wp_supershotgun;step++) {
        int w=((int)current+wp_supershotgun+direction*step)%wp_supershotgun;
        if (!p->weaponowned[w] && !(w==wp_shotgun && p->weaponowned[wp_supershotgun])) continue;
        if (gamemode==shareware && (w==wp_plasma || w==wp_bfg)) continue;
        if (w==wp_fist && p->weaponowned[wp_chainsaw] &&
            !(current==wp_chainsaw && p->powers[pw_strength])) continue;
        cmd->buttons |= BT_CHANGE | (w<<BT_WEAPONSHIFT);
        break;
    }
}

static void input(ticcmd_t *cmd) {
    static unsigned last;
    static int held[PAD_COUNT];
    static const int keys[PAD_COUNT]={KEY_UPARROW,KEY_DOWNARROW,KEY_LEFTARROW,KEY_RIGHTARROW,
                                      [PAD_START]=KEY_ESCAPE};
    static const int physical[PAD_COUNT]={
        [PAD_A]=0,[PAD_B]=1,[PAD_C]=2,[PAD_X]=3,[PAD_Y]=4,[PAD_Z]=5,[PAD_MODE]=6
    };
    int was_menu=menuactive;
    unsigned pad=input_read();
    int cycle=0;
    // Capture only a new press, never the A that opened the prompt.
    // Key releases still reach Doom so held controls cannot get stuck.
    int capture=was_menu && M_WaitingForButton();
    if (capture) {
        unsigned pressed=pad & ~last;
        if (pressed & (1u<<PAD_START)) M_AssignButton(-1);
        else for (int i=PAD_B;i<PAD_COUNT;++i) {
            if (pressed & (1u<<i)) {
                M_AssignButton(physical[i]);
                break;
            }
        }
    }
    for(int i=0;i<PAD_COUNT;i++) if ((last^pad)&(1u<<i)) {
        int down=!!(pad&(1u<<i));
        if(down) {
            if (capture) continue;
            held[i]=keys[i];
            if(was_menu) {
                if(i==PAD_A) held[i]=messageToPrint?'y':KEY_ENTER;
                if(i==PAD_B) held[i]=messageToPrint?'n':KEY_BACKSPACE;
            } else if(i>=PAD_B && i!=PAD_START) {
                if(gamestate==GS_DEMOSCREEN || demoplayback) {
                    held[i]=KEY_ESCAPE;
                } else switch(pad_action[physical[i]]) {
                    case ACTION_USE: held[i]=' '; break;
                    case ACTION_FIRE: held[i]=KEY_RCTRL; break;
                    case ACTION_NEXT: cycle=1; break;
                    case ACTION_PREV: cycle=-1; break;
                    case ACTION_MAP: held[i]=KEY_TAB; break;
                    case ACTION_STRAFE: held[i]=KEY_RALT; break;
                    case ACTION_RUN: pad_run=!pad_run; break;
                }
            }
        }
        // Release the original key even if a menu or binding changed meanwhile.
        if(held[i]) {
            event_t e={down?ev_keydown:ev_keyup,held[i],0,0};
            D_PostEvent(&e);
        }
        if(!down) held[i]=0;
    }
    last=pad;
    D_ProcessEvents();
    if(was_menu && !menuactive) save_options();
    G_BuildTiccmd(cmd);
    if(cycle && !menuactive && usergame) cycle_weapon(cmd,cycle);
}
int main(void) {
    platform_init(APP_TITLE,game_crash_context);
#ifdef BOOT_TRACE
    debug_line("RV main");
#endif
    puts(BOOT_TITLE "\n");
    playeringame[0]=true;
    puts("V_Init: allocate screens.");
    V_Init();
    puts("M_LoadDefaults: Load defaults.");
    M_LoadDefaults();
    puts("Z_Init: Init zone memory.");
    Z_Init();
    puts("W_Init: Init WADfiles.");
    mount_wad();
    printf("  %lu bytes, %d lumps\n",(unsigned long)file_size,numlumps);
#ifndef DEMO_BENCH
    if (set_save_path(wad_path)) puts("Invalid save path");
#endif
    load_options();
    puts("M_Init: Init miscellaneous info.");
    M_Init();
    puts("R_Init: Init DOOM refresh daemon");
    R_Init();
    puts("\nP_Init: Init Playloop state.");
    P_Init();
    puts("S_Init: Setting up sound.");
    S_Init(snd_SfxVolume,snd_MusicVolume);
    puts("HU_Init: Set up heads up display.");
    HU_Init();
    puts("ST_Init: Init status bar.");
    ST_Init();
    I_SetPalette(W_CacheLumpName("PLAYPAL",PU_CACHE));
#ifdef DEMO_BENCH
    puts("Playing DEMO1");
#ifdef QUICK_TIMEDEMO
    G_TimeDemo("demo1");
#else
    G_DeferedPlayDemo("demo1");
#endif
#elif defined(STATIC_BENCH)
    puts("Loading E1M1");
    G_InitNew(sk_medium,1,1);
#else
    puts("Starting DOOM");
    D_StartTitle();
#endif
    boot_finish();
#ifdef STATIC_BENCH
    debug_line("E1M1");
#endif
    for(;;) {
        if(advancedemo) D_DoAdvanceDemo();
#ifndef DEMO_BENCH
        input(&netcmds[0][maketic%BACKUPTICS]);
#endif
        M_Ticker(); G_Ticker(); gametic++; maketic++;
        S_UpdateSounds(players[0].mo);
        wipegamestate=gamestate;
        D_Display();
#if defined(BOOT_TRACE) && !defined(DEMO_BENCH)
        if ((gametic & 15)==2) {
            char msg[40];
            snprintf(msg,sizeof msg,"OPL2 map=%d queue=%u",gamemap,
                opl_pending());
            debug_line(msg);
        }
        if ((gametic & 15)==2) debug_line("FRAME16");
        if (gametic == 1) debug_check_video();
#endif
    }
}

char *sndserver_filename;
void I_Tactile(int on,int off,int total) {}
int access(const char *path,int mode) {return -1;}
