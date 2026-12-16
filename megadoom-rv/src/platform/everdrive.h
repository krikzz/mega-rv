#ifndef EVERDRIVE_H
#define EVERDRIVE_H

#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;

//****************************************************************************** EDIO
// RV32 mapper registers. Both ports use 32-bit bus cycles.
typedef struct {
    volatile u32 FIFODATA;
    volatile u32 FIFOSTAT;
} Edio;

#define EDIO_BASE       0x10000004u
#define EDIO            ((Edio *) EDIO_BASE)

#define FIFO_RXF_MSK    0x07FF
#define FIFO_TX_FULL    0x1000
#define FIFO_OVERFLOW   0x2000

// MCU status codes are positive. Local transport and validation errors are negative.
#define ERR_FIFO        (-1)
#define ERR_UNXP_STAT   (-2)
#define ERR_PATH        (-3)
#define ERR_RTC         (-4)

#define FR_NO_FILE      4
#define FR_NO_PATH      5
#define FR_EXIST        8

//****************************************************************************** file mode
#define FA_READ             0x01
#define FA_WRITE            0x02
#define FA_OPEN_EXISTING    0x00
#define FA_CREATE_NEW       0x04
#define FA_CREATE_ALWAYS    0x08
#define FA_OPEN_ALWAYS      0x10
#define FA_OPEN_APPEND      0x30

#define AT_RDO              0x01
#define AT_HID              0x02
#define AT_SYS              0x04
#define AT_DIR              0x10
#define AT_ARC              0x20

#define DIR_OPT_SORTED      0x01
#define DIR_OPT_HIDESYS     0x02
#define DIR_OPT_SEEKCUE     0x04
#define DIR_OPT_FILTCUE     0x08
#define DIR_OPT_FILTROM     0x10
#define DIR_OPT_FILTRBF     0x20
#define DIR_OPT_CUTFNAM     0x80

#define MAX_STRING_LEN      512  // Includes the terminating zero.

typedef struct {
    u32 size;
    u16 date;
    u16 time;
    u8 is_dir;
    char *file_name;            // NULL skips the name.
    u16 capacity;               // Size of file_name including the terminating zero.
} FileInfo;

typedef struct {
    u8 yar;
    u8 mon;
    u8 dom;
    u8 hur;
    u8 min;
    u8 sec;
} RtcTime;

typedef enum {
    PATH_TYPE_ROM,
    PATH_TYPE_CUE
} PathType;

//****************************************************************************** device
int ed_rtc_get(RtcTime *time);  // Returns validated decimal fields.
int ed_dev_get_path(char *path, PathType path_type, u16 capacity);
int ed_dev_get_sibling(char *path, const char *name);  // path[MAX_STRING_LEN]

//****************************************************************************** directory
int ed_fs_dir_load(const char *path, u8 options);
int ed_fs_dir_get_size(u16 *size);
int ed_fs_dir_get_recs(u16 start_idx, u16 amount, u16 max_name_len);
int ed_rx_next_rec(FileInfo *inf);
int ed_fs_dir_make(const char *path);

//****************************************************************************** file
int ed_fs_file_info(const char *path, FileInfo *inf);
int ed_fs_file_size(const char *path, u32 *size);
int ed_fs_file_open(const char *path, u8 mode);
// Reuse a read session without rewinding. Follow with ed_fs_file_read_at.
int ed_fs_file_select_read(const char *path);
int ed_fs_file_close(void);
int ed_fs_file_release(void);
int ed_fs_file_set_ptr(u32 addr);
int ed_fs_file_read(void *dst, u32 len);
int ed_fs_file_read_at(void *ctx, u32 addr, void *dst, u32 len);
int ed_fs_file_write(const void *src, u32 len);

#ifdef ED_TEST
int ed_test_transfer(u8 *data, int send);
#endif

#endif
