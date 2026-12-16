#include "platform.h"

#define ASSETS 0x82000000u
#define ARENA  0x82480000u
uint8_t *platform_assets(void) {return (uint8_t *)ASSETS;}
uint8_t *platform_arena(int *bytes) {
    *bytes=0x82540000u-ARENA; // upper PSRAM reserved for Duke and Build globals
    return (uint8_t *)ARENA;
}

void *_sbrk(int n) {
#ifdef MEGA_L1
    // First 320*200 bytes belong exclusively to the uncached framebuffer.
    static unsigned brk=ASSETS+PLATFORM_ASSET_SIZE+VIDEO_WIDTH*VIDEO_HEIGHT;
#else
    static unsigned brk=ASSETS+PLATFORM_ASSET_SIZE;
#endif
    if(n<0 || (unsigned)n>ARENA-brk) return (void*)-1;
    brk+=n;
    return (void*)(brk-n);
}
