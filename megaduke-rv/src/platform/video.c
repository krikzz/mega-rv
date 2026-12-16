#include "platform.h"
#include "mailbox.h"

uint8_t *video_framebuffer(void)
{
#ifdef MEGA_L1
    return (uint8_t *)0x12410000; // uncached alias of 0x82410000
#else
    return NULL; // caller supplies a buffer from the heap
#endif
}

void video_present(const uint8_t *pixels)
{
    *(volatile uint32_t *)0x1000000c=(uintptr_t)pixels;
}

uint32_t video_status(void) {return IO;}
uint8_t video_counter(void) {return (uint8_t)(IO>>25);}

void video_set_palette(const uint8_t *p) {
    volatile unsigned *lut=(volatile unsigned *)0x10000400;
    for (unsigned i=0;i<256;i++) {
        unsigned word=0;
        for (unsigned c=0;c<3;c++) {
            unsigned v=p[3*i+c]*7;
            word |= ((v+64)/255)<<(3*c);
            word |= ((v+191)/255)<<(9+3*c);
        }
        lut[i]=word;
    }
}
