#pragma once
#include "platform.h"
#include "rv/build_api.h"

typedef struct {
    int x,y,z,ang,sect;
    unsigned previous;
    int health,ammo;
} Camera;

enum { SAMPLE_LIMIT=16384 };
typedef struct {
    Camera start;
    int sectors, walls, sprites, textures;
    unsigned secrets,totalSecrets;
    uint8_t rgb[768];
} Board;

extern Board board;
typedef int (*ReadAt)(void *,uint32_t,void *,uint32_t);
const char *loadBoard(ReadAt read, void *ctx, uint32_t size);
int loadMap(const char *name);
int enterDukeLevel(Camera *,int volume,int level,int carry);
int startDuke(Camera *);
int dukeCrashContext(char *,size_t);
void tickDuke(Camera *,unsigned);
void resetPadCheats(void);
int enterDukeDemo(Camera *,int,int);
int readDemo(unsigned,void *,unsigned *);
int startDemo(Camera *);
int advanceDemo(Camera *,unsigned);
int dukeInDemo(void);
#ifdef MEGADUKE_MENU_BENCH
void benchmarkStaticTitle(void);
#endif
int logoSoundPlaying(void);
void dukeIntro(void);
void dukeEnding(void);
void dukeResults(int final);
int dukeUi(Camera *,uint8_t *,unsigned,unsigned);
int openMovie(int);
int movieFrame(uint8_t *,unsigned,int);
void dukeMusic(int title);
int pumpMusic(void);
void syncCamera(Camera *);
int dukeAtTitle(void);
int dukePlaying(void);
int openGameArchive(char *path,uint32_t *size);
void slotPicture(const uint8_t *);
void slotNames(void);
void slotPreview(int,uint8_t *);
typedef struct {
    uint8_t screenSize,crosshair,shadows,sound,music,alwaysRun,fxVolume,musicVolume;
} DukeOptions;
enum {
    ACT_MOVE_FORWARD, ACT_MOVE_BACKWARD, ACT_TURN_LEFT, ACT_TURN_RIGHT,
    ACT_STRAFE, ACT_FIRE, ACT_OPEN, ACT_RUN,
    ACT_AUTORUN, ACT_JUMP, ACT_CROUCH, ACT_INVENTORY,
    ACT_INVENTORY_LEFT, ACT_INVENTORY_RIGHT, ACT_MEDKIT, ACT_MAP,
    ACT_SHRINK_SCREEN, ACT_ENLARGE_SCREEN, ACT_QUICK_KICK, ACT_NEXT_WEAPON,
    ACT_PREVIOUS_WEAPON,
    ACT_COUNT
};
unsigned padChords(unsigned pad);
unsigned actionBinding(int action);
enum { PAD_NAME_SIZE=12 }; // Two button names, '+', and the terminator.
void bindingName(int action,char name[PAD_NAME_SIZE]);
uint32_t gameActions(unsigned pad);
DukeOptions currentOptions(void);
int loadOptions(void);
int saveOptions(void);
int configIO(int write,char *data,unsigned *bytes);
void applyOptions(DukeOptions options);
int slotTransfer(int slot,int write,void *data,unsigned *bytes);
int slotReadPrefix(int slot,void *data,unsigned *bytes);
int dukeSlot(Camera *,int slot,int write);
void renderDuke(uint8_t *);
