#include "board.h"
#include "everdrive.h"
#include <string.h>

// Use the original DOS DUKE3D.CFG key names for new settings and bindings.
// Allow importing an original DOS config, including its unused sections.
static char text[32768+1];

static int matches(const char *begin,const char *end,const char *name)
{
    while (begin<end && (end[-1]==' ' || end[-1]=='\t')) end--;
    while (begin<end && *name) {
        char a=*begin++,b=*name++;
        if (a>='a' && a<='z') a-='a'-'A';
        if (b>='a' && b<='z') b-='a'-'A';
        if (a!=b) return 0;
    }
    return begin==end && !*name;
}

static const char *const buttons[PAD_COUNT]={
    "UP","DOWN","LEFT","RIGHT","B","C","A",NULL,"Z","Y","X","MODE"
};
#define BUTTON(k) (1u<<PAD_##k)
static const struct { const char *name; uint16_t pad; } actions[ACT_COUNT]={
    [ACT_MOVE_FORWARD]={"Move_Forward",BUTTON(UP)},
    [ACT_MOVE_BACKWARD]={"Move_Backward",BUTTON(DOWN)},
    [ACT_TURN_LEFT]={"Turn_Left",BUTTON(LEFT)},
    [ACT_TURN_RIGHT]={"Turn_Right",BUTTON(RIGHT)},
    [ACT_STRAFE]={"Strafe",BUTTON(A)},
    [ACT_FIRE]={"Fire",BUTTON(B)},
    [ACT_OPEN]={"Open",BUTTON(A)},
    [ACT_RUN]={"Run",BUTTON(Y)},
    [ACT_AUTORUN]={"AutoRun",0},
    [ACT_JUMP]={"Jump",BUTTON(C)},
    [ACT_CROUCH]={"Crouch",BUTTON(MODE)|BUTTON(C)},
    [ACT_INVENTORY]={"Inventory",BUTTON(X)},
    [ACT_INVENTORY_LEFT]={"Inventory_Left",0},
    [ACT_INVENTORY_RIGHT]={"Inventory_Right",BUTTON(MODE)|BUTTON(X)},
    [ACT_MEDKIT]={"MedKit",0},
    [ACT_MAP]={"Map",BUTTON(MODE)|BUTTON(Y)},
    [ACT_SHRINK_SCREEN]={"Shrink_Screen",0},
    [ACT_ENLARGE_SCREEN]={"Enlarge_Screen",0},
    [ACT_QUICK_KICK]={"Quick_Kick",BUTTON(MODE)|BUTTON(B)},
    [ACT_NEXT_WEAPON]={"Next_Weapon",BUTTON(Z)},
    [ACT_PREVIOUS_WEAPON]={"Previous_Weapon",BUTTON(MODE)|BUTTON(Z)},
};
#undef BUTTON
static uint16_t binding[ACT_COUNT];

unsigned actionBinding(int action)
{
    return binding[action];
}

void bindingName(int action,char name[PAD_NAME_SIZE])
{
    unsigned mask=binding[action];
    char *out=name;
    for (int k=PAD_COUNT-1;k>=0;k--) if ((mask&(1u<<k)) && buttons[k]) {
        if (out!=name) *out++='+';
        const char *key=buttons[k];
        while (*key) *out++=*key++;
    }
    *out=0;
}

unsigned padChords(unsigned pad)
{
    unsigned consumed=0;
    for (int i=0;i<ACT_COUNT;i++) {
        unsigned mask=binding[i];
        if ((mask&(mask-1)) && (pad&mask)==mask) consumed|=mask;
    }
    return consumed;
}

uint32_t gameActions(unsigned pad)
{
    uint32_t result=0;
    unsigned consumed=padChords(pad);
    for (int i=0;i<ACT_COUNT;i++) {
        unsigned mask=binding[i];
        if (!mask || (pad&mask)!=mask) continue;
        if (!(mask&(mask-1)) && (consumed&mask)) continue;
        result|=UINT32_C(1)<<i;
    }
    return result;
}

static unsigned buttonMask(char *v,char *end)
{
    for (int k=0;k<PAD_COUNT;k++)
        if (buttons[k] && matches(v,end,buttons[k])) return 1u<<k;
    return 0;
}

static void parseBinding(char *line,char *eq,char *v,char *stop,int legacy)
{
    char *end=v;
    if (v<stop && *v=='"') {
        v++;
        end=memchr(v,'"',stop-v);
        if (!end) return;
        char *tail=end+1;
        while (tail<stop && (*tail==' ' || *tail=='\t')) tail++;
        // DOS writes two keyboard bindings. Do not interpret PC keys as pad buttons.
        if (tail<stop && *tail!=';') return;
    } else {
        while (end<stop && *end!=';' && *end!=' ' && *end!='\t') end++;
        if (end==v) return;
    }
    unsigned mask=0;
    if (v<end) {
        char *plus=memchr(v,'+',end-v);
        mask=buttonMask(v,plus?plus:end);
        if (!mask) return;
        if (plus) {
            unsigned second=buttonMask(plus+1,end);
            if (!second || second==mask) return;
            mask|=second;
        }
    }
    if (legacy && matches(line,eq,"Open_Strafe")) {
        binding[ACT_OPEN]=binding[ACT_STRAFE]=mask;
        return;
    }
    for (int i=0;i<ACT_COUNT;i++)
        if (matches(line,eq,actions[i].name)) binding[i]=mask;
}

static void parseOptions(DukeOptions *o)
{
    enum { OTHER, SCREEN, SOUND, MISC, CONTROLS, KEYS } section=OTHER;
    char *p=text;
    if (!strncmp(p,"\xef\xbb\xbf",3)) p+=3;
    while (*p && *p!=0x1a) {
        char *line=p;
        p+=strcspn(p,"\r\n\x1a");
        char *stop=p;
        if (*p=='\r') p++;
        if (*p=='\n') p++;
        while (line<stop && (*line==' ' || *line=='\t')) line++;
        if (line==stop || *line==';' || *line=='#') continue;
        if (*line=='[') {
            char *close=memchr(line,']',stop-line);
            section=OTHER;
            if (close) {
                if (matches(line+1,close,"Screen Setup")) section=SCREEN;
                if (matches(line+1,close,"Sound Setup")) section=SOUND;
                if (matches(line+1,close,"Misc")) section=MISC;
                if (matches(line+1,close,"Controls")) section=CONTROLS;
                if (matches(line+1,close,"KeyDefinitions")) section=KEYS;
            }
            continue;
        }
        char *eq=memchr(line,'=',stop-line);
        if (!eq) continue;
        char *v=eq+1;
        while (v<stop && (*v==' ' || *v=='\t')) v++;
        if (section==CONTROLS || section==KEYS) {
            parseBinding(line,eq,v,stop,section==CONTROLS);
            continue;
        }
        if (v==stop || *v<'0' || *v>'9') continue;
        unsigned n=0;
        while (v<stop && *v>='0' && *v<='9' && n<=255) n=n*10+(*v++-'0');
        while (v<stop && (*v==' ' || *v=='\t')) v++;
        if (n>255 || (v<stop && *v!=';')) continue;
        if (section==SOUND && matches(line,eq,"FXVolume")) o->fxVolume=n;
        if (section==SOUND && matches(line,eq,"MusicVolume")) o->musicVolume=n;
        if (n<=64 && section==SCREEN && matches(line,eq,"ScreenSize") && !(n&3)) o->screenSize=n;
        if (n>1) continue;
        if (section==SCREEN && matches(line,eq,"Shadows")) o->shadows=n;
        if (section==SOUND && matches(line,eq,"SoundToggle")) o->sound=n;
        if (section==SOUND && matches(line,eq,"MusicToggle")) o->music=n;
        if (section==MISC && matches(line,eq,"Crosshairs")) o->crosshair=n;
        if (section==MISC && (matches(line,eq,"AutoRun") || matches(line,eq,"RunMode"))) o->alwaysRun=n;
    }
}

int saveOptions(void)
{
    DukeOptions o=currentOptions();
    // Reuse the read buffer instead of taking stack space for all bindings.
    char *cfg=text;
    int n=snprintf(cfg,sizeof text,
        "[Screen Setup]\r\nShadows = %d\r\nScreenSize = %d\r\n\r\n"
        "[Sound Setup]\r\nSoundToggle = %d\r\nMusicToggle = %d\r\n"
        "FXVolume = %d\r\nMusicVolume = %d\r\n\r\n"
        "[Misc]\r\nCrosshairs = %d\r\nAutoRun = %d\r\n\r\n[KeyDefinitions]\r\n",
        o.shadows,o.screenSize,o.sound,o.music,o.fxVolume,o.musicVolume,o.crosshair,o.alwaysRun);
    if (n<=0 || (unsigned)n>=sizeof text) return -1;
    for (int i=0;i<ACT_COUNT;i++) {
        char name[PAD_NAME_SIZE];
        bindingName(i,name);
        int count=snprintf(cfg+n,sizeof text-n,"%s = \"%s\"\r\n",actions[i].name,name);
        if (count<=0 || (unsigned)count>=sizeof text-n) return -1;
        n+=count;
    }
    unsigned bytes=n;
    return configIO(1,cfg,&bytes);
}

int loadOptions(void)
{
    DukeOptions o={8,0,1,1,1,0,114,132};
    for (int i=0;i<ACT_COUNT;i++) binding[i]=actions[i].pad;
    unsigned bytes=sizeof text-1;
    int rc=configIO(0,text,&bytes);
    if (!rc) {
        if (memchr(text,0,bytes)) rc=-1;
        else {
            text[bytes]=0;
            parseOptions(&o);
        }
    }
    applyOptions(o);
    if (rc==FR_NO_FILE && !saveOptions()) return 1;
    return rc?-1:0;
}
