#include "controller.h"
#include "platform.h"
#include "i_system.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include "doomdef.h"
#include "doomstat.h"
#include "everdrive.h"

static char save_dir[MAX_STRING_LEN];
static int dir_ready;
static unsigned empty_slots;

// Keep the full ROM directory and remove only the final .wad suffix.
int set_save_path(const char *path)
{
    dir_ready=0;
    empty_slots=0;
    save_dir[0]=0;
    const char *base=strrchr(path,'/');
    base=base ? base+1 : path;
    const char *ext=strrchr(base,'.');
    if (!ext || ext==base || ext[-1]=='.' || ext[-1]==' ') return -1;
    size_t n=ext-path;
    if (n+sizeof("/doomsav0.dsg")>sizeof save_dir) return -1;
    memcpy(save_dir,path,n);
    save_dir[n]=0;
    return 0;
}

// Only the six game slots can be opened through the legacy file interface.
// The MCU has one file handle. WAD page fills close it before returning.
int _open(const char *name,int flags,int mode)
{
    char path[MAX_STRING_LEN];
    (void)mode;
    if(platform_file_active() || strncmp(name,"doomsav",7) || name[7]<'0' || name[7]>'5' ||
       strcmp(name+8,".dsg")) return -1;
    int writing=(flags&O_WRONLY)!=0;
    uint32_t length=0;
    if(!save_dir[0] || snprintf(path,sizeof path,"%s/%s",save_dir,name)>=(int)sizeof path)
        return -1;
    unsigned slot=1u<<(name[7]-'0');
    if (!writing) {
        if (empty_slots & slot) return -1;
        int rc=ed_fs_file_size(path,&length);
        if (rc==FR_NO_PATH) {
            dir_ready=0;
            empty_slots=0x3f;
        } else if (rc==FR_NO_FILE) empty_slots|=slot;
        if (rc || length<48 || length>0x2c000) return -1;
        dir_ready=1;
    } else if (!dir_ready) {
        // EDIO V1 implements MAKEPATH on the host, before FILE_OPEN.
        int rc=ed_fs_dir_make(save_dir);
        if (rc && rc!=FR_EXIST) return -1;
        dir_ready=1;
    }
    int rc=ed_fs_file_open(path,writing ? FA_WRITE | FA_CREATE_ALWAYS : FA_READ);
    if (rc==FR_NO_PATH) dir_ready=0;
    if (rc) return -1;
    if (writing) empty_slots &= ~slot;
    return platform_file_attach(writing,length);
}
extern int screenblocks,detailLevel,showMessages,usegamma,mouseSensitivity;
unsigned char pad_action[ACTION_COUNT];

// The text file maps actions to physical buttons, the input loop does the inverse.
static int button[ACTION_COUNT];
static const struct {
    const char *key;
    int *value;
    int min, max;
} options[] = {
    {"mouse_sensitivity", &mouseSensitivity, 0, 9},
    {"sfx_volume", &snd_SfxVolume, 0, 15},
    {"music_volume", &snd_MusicVolume, 0, 15},
    {"show_messages", &showMessages, 0, 0},
    {"joyb_fire", &button[ACTION_FIRE], 0, ACTION_COUNT-1},
    {"joyb_use", &button[ACTION_USE], 0, ACTION_COUNT-1},
    {"joyb_next", &button[ACTION_NEXT], 0, ACTION_COUNT-1},
    {"joyb_run_toggle", &button[ACTION_RUN], 0, ACTION_COUNT-1},
    {"joyb_strafe_hold", &button[ACTION_STRAFE], 0, ACTION_COUNT-1},
    {"joyb_prev", &button[ACTION_PREV], 0, ACTION_COUNT-1},
    {"joyb_map", &button[ACTION_MAP], 0, ACTION_COUNT-1},
    {"screenblocks", &screenblocks, 3, 11},
    {"detaillevel", &detailLevel, 0, 0},
    {"usegamma", &usegamma, 0, 4}
};
#define OPTION_COUNT (sizeof options / sizeof options[0])
static int previous[OPTION_COUNT];
static int writable, create_cfg;
static char config[4096 + 512];
static unsigned extra;

static void get_buttons(void)
{
    for (int i=0; i<ACTION_COUNT; ++i) button[pad_action[i]]=i;
}

static void load_legacy(void)
{
    uint8_t b[8];
    char path[MAX_STRING_LEN];
    uint32_t size;
    if(ed_dev_get_sibling(path,"MEGADOOM.CFG") || ed_fs_file_size(path,&size) ||
       size!=sizeof b || ed_fs_file_open(path,FA_READ)) return;
    int err=ed_fs_file_read_at(0,0,b,sizeof b);
    if(err || b[0]!='M' || (b[1]!=1 && b[1]!=2) || b[2]>15 || b[3]>15 ||
       b[6]>4 || b[7]!=(b[0]^b[1]^b[2]^b[3]^b[4]^b[5]^b[6])) return;
    snd_SfxVolume=b[2]; snd_MusicVolume=b[3];
    // Version 1 stored detail and messages here. Ignore those preferences.
    if(b[1]==2) {
        unsigned a=b[5]&3, bkey=(b[5]>>2)&3, c=b[5]>>4;
        if(c<3 && ((1u<<a)|(1u<<bkey)|(1u<<c))==7) {
            pad_action[0]=a; pad_action[1]=bkey; pad_action[2]=c;
        }
    }
    usegamma=b[6];
}

// Keep unrelated settings (e.g. DOS keyboard bindings) when writing back.
static void parse_config(void)
{
    char *line=config;
    get_buttons();
    while (*line) {
        char *next=strchr(line,'\n');
        if (next) *next++=0;
        char *key=line+strspn(line," \t");
        size_t len=strcspn(key," \t\r");
        unsigned i;
        for (i=0; i<OPTION_COUNT; ++i) {
            if (strlen(options[i].key)!=len || memcmp(key,options[i].key,len)) continue;
            char *end;
            long v=strtol(key+len,&end,10);
            if (end!=key+len && !end[strspn(end," \t\r")] &&
                v>=options[i].min && v<=options[i].max)
                *options[i].value=(int)v;
            break;
        }
        if (i==OPTION_COUNT) {
            size_t n=strlen(line);
            memmove(config+extra,line,n);
            extra+=n;
            config[extra++]='\n';
        }
        if (!next) break;
        line=next;
    }
    unsigned assigned=0;
    for (int i=0; i<ACTION_COUNT; ++i) assigned|=1u<<button[i];
    if (assigned==(1u<<ACTION_COUNT)-1)
        for (int i=0; i<ACTION_COUNT; ++i) pad_action[button[i]]=i;
}

void save_options(void)
{
    if (!writable || platform_file_active()) return;
    get_buttons();
    int changed=create_cfg;
    for (unsigned i=0; i<OPTION_COUNT; ++i)
        if (*options[i].value!=previous[i]) changed=1;
    if (!changed) return;

    unsigned n=extra;
    for (unsigned i=0; i<OPTION_COUNT; ++i) {
        int len=snprintf(config+n,sizeof config-n,"%s\t\t%d\r\n",
                         options[i].key,*options[i].value);
        if (len<0 || (unsigned)len>=sizeof config-n) return;
        n+=len;
    }
    char path[MAX_STRING_LEN];
    if (ed_dev_get_sibling(path,"default.cfg") || ed_fs_file_open(path,FA_WRITE | FA_CREATE_ALWAYS)) return;
    int err=ed_fs_file_write(config,n);
    if (ed_fs_file_close() || err) return;
    create_cfg=0;
    for (unsigned i=0; i<OPTION_COUNT; ++i) previous[i]=*options[i].value;
}

void load_options(void)
{
    char path[MAX_STRING_LEN];
    uint32_t size;
    pad_defaults();
    showMessages=0;
    screenblocks=9;
    detailLevel=0;
    if (ed_dev_get_sibling(path,"default.cfg")) return;
    int rc=ed_fs_file_size(path,&size);
    if (rc==FR_NO_FILE) {
        load_legacy();
        writable=create_cfg=1;
        save_options();
        return;
    }
    // Never truncate an unreadable or oversized file.
    if (rc || size>4096 || ed_fs_file_open(path,FA_READ)) return;
    int err=ed_fs_file_read_at(0,0,config,size);
    if (err || memchr(config,0,size)) return;
    config[size]=0;
    extra=0;
    parse_config();
    get_buttons();
    for (unsigned i=0; i<OPTION_COUNT; ++i) previous[i]=*options[i].value;
    writable=1;
}

// The map and timestamp fill the original 24-byte description exactly.
void I_SaveName(char *name,unsigned capacity,int slot)
{
    RtcTime t;
    if (!ed_rtc_get(&t))
        snprintf(name, capacity, "E%dM%d %02d.%02d.20%02d %02d:%02d:%02d",
                 gameepisode, gamemap, t.dom, t.mon, t.yar, t.hur, t.min, t.sec);
    else
        snprintf(name, capacity, "E%dM%d SLOT %d", gameepisode, gamemap, slot + 1);
}

