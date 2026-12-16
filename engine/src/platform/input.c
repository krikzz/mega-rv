#include "platform.h"
#include "mailbox.h"

unsigned boot_pad(void)
{
    IO=0x800;
    unsigned reply;
    do reply=IO; while (!(reply&0x100));
    IO=0;
    while (IO&0x100) {}
    return reply&255;
}

unsigned input_read(void) {return IO & 0xfff;}
