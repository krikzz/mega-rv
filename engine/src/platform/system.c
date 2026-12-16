#include "platform.h"
#include "mailbox.h"
#include <stdio.h>

void crash_init(const char *title, crash_context_fn context);

uint32_t platform_time_us(void)
{
    return *(volatile const uint32_t *)0x10000020u;
}

#ifdef BOOT_TRACE
void debug_line(const char *s) {
    volatile unsigned *tx=(volatile unsigned *)0x1000001c;
    while(*s) *tx=(unsigned char)*s++;
    *tx=13; *tx=10;
}
void debug_check_video(void) {
    unsigned result;
    while (!(result=IO & 255)) {}
    debug_line(result & 8 ? "Console VRAM FAIL" : "Console VRAM OK");
    debug_line(result & 2 ? "MD reread FAIL" : "MD reread OK");
    debug_line(result & 4 ? "VRAM DMA FAIL" : "VRAM DMA OK");
    IO=0xeee;
    while (IO & 255) {}
    IO=0x0e0;
}
#endif
// During boot the M68K acknowledges each character through the pad byte.
// Release the mailbox before the first frame and normal controller polling.
static int console_active;
void boot_write(const unsigned char *p,unsigned n) {
    while(console_active && n--) {
        unsigned c=*p++;
        IO=0x400 | ((c&7)<<1) | ((c&56)<<2) | ((c&64)<<3);
        while ((IO&255)!=255) {}
        IO=0;
        while (IO&255) {}
    }
}


void platform_init(const char *title, crash_context_fn context)
{
    crash_init(title,context);
    IO=0xeee;
    console_active=1;
    setvbuf(stdout,NULL,_IONBF,0);
}

void boot_finish(void)
{
    console_active=0;
    IO=0x0e0;
}

_Noreturn void platform_exit(void)
{
    IO=0x51554954u; // QUIT, 30 ms pulse on FCI_IO[6].
    for (;;) {}
}
