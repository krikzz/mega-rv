#include "platform.h"
#include "mailbox.h"
#include "everdrive.h"
#include <stdio.h>
#include <string.h>

static const char *app_title="Application";
static crash_context_fn app_context;
void crash_init(const char *title, crash_context_fn context)
{
    if (title) app_title=title;
    app_context=context;
}

// Release the single SD file handle before creating the report.
static int write_crash(const char *reason, unsigned cause, unsigned pc,
                       unsigned value, unsigned sp, unsigned ra)
{
    char path[MAX_STRING_LEN], text[1280];
    static volatile int busy;
    if (busy) return -1;
    busy=1;
    unsigned checksum=(*(volatile uint8_t *)0x8000018e << 8) | *(volatile uint8_t *)0x8000018f;
    int n=snprintf(text,sizeof text,"%.48s  ROM checksum %04X\r\nReason: %.159s\r\n",
                   app_title,checksum,reason);
    if (n<=0 || (unsigned)n>=sizeof text) return -1;
    if (app_context) {
        int added=app_context(text+n,sizeof text-n);
        if (added<0 || (unsigned)added>=sizeof text-n) return -1;
        n+=added;
    }
    int tail=snprintf(text+n,sizeof text-n,
        "MCAUSE: %08X  MEPC: %08X  MTVAL: %08X\r\nSP: %08X  RA: %08X\r\n",
        cause,pc,value,sp,ra);
    if (tail<=0 || (unsigned)tail>=sizeof text-n) return -1;
    n+=tail;
    if (ed_fs_file_release() ||
        ed_dev_get_sibling(path,"crash.log") || ed_fs_file_open(path,FA_WRITE | FA_CREATE_ALWAYS)) return -1;
    int rc=ed_fs_file_write(text,n);
    return ed_fs_file_close() || rc ? -1 : 0;
}

void crash_trap(unsigned cause,unsigned pc,unsigned value,unsigned sp,unsigned ra)
{
    IO=0x00e;
    if (!write_crash("RISC-V exception",cause,pc,value,sp,ra)) IO=0x02e;
    for (;;) {}
}

_Noreturn void platform_error(const char *reason,unsigned caller) {
    unsigned sp;
    __asm__ volatile ("mv %0,sp" : "=r"(sp));
    int rc=write_crash(reason,0,0,0,sp,caller);
#ifdef BOOT_TRACE
    debug_line(reason);
#endif
    boot_write((const unsigned char *)"\nERROR: ",8);
    boot_write((const unsigned char *)reason,strlen(reason));
    boot_write((const unsigned char *)"\n",1);
    IO=rc ? 0x00e : 0x02e;
    for (;;) {}
}

