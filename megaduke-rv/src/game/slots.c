#include "board.h"
#include "everdrive.h"
#include <string.h>

static char archivePath[MAX_STRING_LEN];
static int archiveOpen;
static const char grpName[]="DUKE3D.GRP";

// The archive, config and SAVE directory all belong to this ROM.
int openGameArchive(char *path,uint32_t *size)
{
    archiveOpen=0;
    archivePath[0]=0;
    if (ed_dev_get_sibling(path,grpName)) return ERR_PATH;
    strcpy(archivePath,path);
    int rc=ed_fs_file_size(path,size);
    if (!rc) rc=ed_fs_file_open(path,FA_READ);
    archiveOpen=!rc;
    return rc;
}

// The MCU has only one file handle. Replace just the GRP basename, keeping
// the exact ROM directory returned by the cartridge (including edlink paths).
enum { CONFIG, SLOT, PREFIX, DEMO_FILE };
static int transferFile(const char *name,int write,void *data,unsigned *bytes,int kind)
{
    if (!archivePath[0]) return ERR_PATH;
    char path[MAX_STRING_LEN];
    size_t dir=strlen(archivePath)-strlen(grpName);
    if (dir+strlen(name)>=sizeof path) return ERR_PATH;
    memcpy(path,archivePath,dir);
    strcpy(path+dir,name);
    if (archiveOpen && ed_fs_file_close()) return -1;

    uint32_t size;
    int rc=ed_fs_file_size(path,&size);
    if (rc==FR_NO_PATH && kind==SLOT && write) {
        path[dir+4]=0; // SAVE
        rc=ed_fs_dir_make(path);
        path[dir+4]='/';
        if (!rc || rc==FR_EXIST) rc=ed_fs_file_size(path,&size);
    }
    int missing=rc==FR_NO_FILE;
    if (!rc && !write) {
        if (size<=*bytes) *bytes=size;
        else if (kind!=PREFIX) rc=-1;
    }
    if (!rc && kind==SLOT && write) {
        // Only overwrite recognized Duke 1.3D or previous MegaDuke slots.
        static const uint8_t dosHeader[]={8,0,4,0,0,0,103,0,0,0};
        uint8_t magic[sizeof dosHeader]={0};
        rc=size<sizeof magic?-1:ed_fs_file_open(path,FA_READ);
        if (!rc) {
            rc=ed_fs_file_read(&magic,sizeof magic);
            if (ed_fs_file_close() || (memcmp(magic,dosHeader,sizeof magic) &&
                memcmp(magic,"MDK1",4))) rc=-1;
        }
    }
    if (!rc || (write && missing)) {
        rc=ed_fs_file_open(path,write ? FA_WRITE|(missing?FA_CREATE_NEW:FA_CREATE_ALWAYS) : FA_READ);
        if (!rc) {
            rc=write?ed_fs_file_write(data,*bytes):ed_fs_file_read(data,*bytes);
            if (ed_fs_file_close()) rc=-1;
        }
    }
    if (archiveOpen && ed_fs_file_open(archivePath,FA_READ))
        platform_error("Cannot reopen GRP",0);
    return rc;
}

static int transferSlot(int slot,int write,void *data,unsigned *bytes,int kind)
{
    if ((unsigned)slot>=10) return -1;
    char name[]="SAVE/GAME0.SAV";
    name[9]+=(char)slot;
    return transferFile(name,write,data,bytes,kind);
}

int slotTransfer(int slot,int write,void *data,unsigned *bytes)
{
    return transferSlot(slot,write,data,bytes,SLOT);
}

int slotReadPrefix(int slot,void *data,unsigned *bytes)
{
    return transferSlot(slot,0,data,bytes,PREFIX);
}

int configIO(int write,char *data,unsigned *bytes)
{
    return transferFile("DUKE3D.CFG",write,data,bytes,CONFIG);
}

int readDemo(unsigned number,void *data,unsigned *bytes)
{
    if (number!=1 && number!=2) return -1;
    char name[]="DEMO1.DMO";
    name[4]='0'+number;
    return transferFile(name,0,data,bytes,DEMO_FILE);
}
