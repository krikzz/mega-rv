#include "platform.h"
#include "everdrive.h"
#include <sys/stat.h>
#include <string.h>

#define SD_FD 3
static int active,writing;
static uint32_t length,cursor;

int platform_file_active(void) {return active;}

// Adopt the sole MCU file after the application has validated and opened it.
int platform_file_attach(int write_mode, uint32_t size)
{
    if (active) return -1;
    active=1;
    writing=write_mode;
    length=size;
    cursor=0;
    return SD_FD;
}

int _fstat(int fd,struct stat *st)
{
    if(fd!=SD_FD || !active) return -1;
    memset(st,0,sizeof(*st));
    st->st_mode=S_IFREG;
    st->st_size=length;
    return 0;
}
int _read(int fd,void *dst,unsigned n)
{
    if(fd!=SD_FD || !active || writing) return -1;
    if(n>length-cursor) n=length-cursor;
    if(ed_fs_file_read_at(0,cursor,dst,n)) return -1;
    cursor+=n;
    return n;
}
int _write(int fd,const void *src,unsigned n)
{
    if(fd==1 || fd==2) {
        boot_write(src,n);
        return n;
    }
    if(fd!=SD_FD || !active || !writing || ed_fs_file_write(src,n)) return -1;
    length+=n;
    return n;
}
int _close(int fd)
{
    if(fd!=SD_FD || !active) return -1;
    active=0;
    return writing && ed_fs_file_close() ? -1 : 0;
}

