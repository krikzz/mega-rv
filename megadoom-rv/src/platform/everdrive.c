#include "everdrive.h"
#include <string.h>

//****************************************************************************** commands
#define CMD_STATUS      0x10
#define CMD_RTC_GET     0x14
#define CMD_ROM_PATH    0x31

#define CMD_F_DIR_LD    0xC5
#define CMD_F_DIR_SIZE  0xC6
#define CMD_F_DIR_GET   0xC8
#define CMD_F_FOPN      0xC9
#define CMD_F_FRD       0xCA
#define CMD_F_FWR       0xCC
#define CMD_F_FCLOSE    0xCE
#define CMD_F_FPTR      0xCF
#define CMD_F_FINFO     0xD0
#define CMD_F_DIR_MK    0xD2

#define CMD_PREFIX      '+'
#define STATUS_PREFIX   0xA5
#define READ_BLOCK_SIZE 512
#define ACK_BLOCK_SIZE  1024
#define FIFO_TIMEOUT    8000000u  // FAT allocation can stall the MCU.

#define ED_TRY(op) do { int ed_result = (op); if (ed_result) return ed_result; } while (0)

static u8 write_pending;
static char read_path[MAX_STRING_LEN];

//****************************************************************************** FIFO
static int ed_fifo_transfer(u8 *data, int send) {

#ifdef ED_TEST
    return ed_test_transfer(data, send);
#else
    for (u32 i = 0; i < FIFO_TIMEOUT; i++) {

        u32 status = EDIO->FIFOSTAT;
        if (status & FIFO_OVERFLOW) return ERR_FIFO;

        if (send) {
            if (status & FIFO_TX_FULL) continue;
            EDIO->FIFODATA = *data;
        } else {
            if (!(status & FIFO_RXF_MSK)) continue;
            *data = EDIO->FIFODATA;
        }
        return 0;
    }
    return ERR_FIFO;
#endif
}

static int ed_fifo_wr(const void *data, u16 len) {

    const u8 *src = data;

    while (len--) {
        u8 val = *src++;
        ED_TRY(ed_fifo_transfer(&val, 1));
    }
    return 0;
}

static int ed_fifo_rd(void *data, u16 len) {

    u8 *dst = data;

    while (len--) {
        ED_TRY(ed_fifo_transfer(dst++, 0));
    }
    return 0;
}

static int ed_fifo_rd_skip(u16 len) {

    u8 val;

    while (len--) {
        ED_TRY(ed_fifo_rd(&val, 1));
    }
    return 0;
}

// The MCU sends the most significant byte first, including on RV32.
static int ed_tx_u16(u16 val) {

    u8 data[] = {val >> 8, val};
    return ed_fifo_wr(data, sizeof data);
}

static int ed_tx_u32(u32 val) {

    u8 data[] = {val >> 24, val >> 16, val >> 8, val};
    return ed_fifo_wr(data, sizeof data);
}

static int ed_rx_u16(u16 *val) {

    u8 data[2];

    ED_TRY(ed_fifo_rd(data, sizeof data));
    *val = ((u16)data[0] << 8) | data[1];
    return 0;
}

static int ed_rx_u32(u32 *val) {

    u16 hi, lo;

    ED_TRY(ed_rx_u16(&hi));
    ED_TRY(ed_rx_u16(&lo));
    *val = ((u32)hi << 16) | lo;
    return 0;
}

static int ed_cmd_tx(u8 cmd) {

    u8 header[] = {CMD_PREFIX, CMD_PREFIX ^ 0xFF, cmd, cmd ^ 0xFF};
    return ed_fifo_wr(header, sizeof header);
}

static int ed_rx_response(void) {

    u8 resp;

    ED_TRY(ed_fifo_rd(&resp, 1));
    return resp;
}

static int ed_check_status(void) {

    u8 prefix, status;

    ED_TRY(ed_cmd_tx(CMD_STATUS));
    ED_TRY(ed_fifo_rd(&prefix, 1));
    ED_TRY(ed_fifo_rd(&status, 1));
    if (prefix != STATUS_PREFIX) return ERR_UNXP_STAT;
    return status;
}

//****************************************************************************** strings
static int ed_tx_string(const char *str, u16 len) {

    ED_TRY(ed_tx_u16(len));
    return ed_fifo_wr(str, len);
}

static int ed_rx_string(char *str, u16 capacity) {

    u16 len;

    ED_TRY(ed_rx_u16(&len));
    if (!str) return ed_fifo_rd_skip(len);

    // Consume the entire record even when the caller's buffer is too small.
    if (len >= capacity) {
        ED_TRY(ed_fifo_rd_skip(len));
        return ERR_PATH;
    }

    ED_TRY(ed_fifo_rd(str, len));
    str[len] = 0;
    return 0;
}

static int ed_tx_path(u8 cmd, const char *path, const u8 *option) {

    u16 len = 0;

    // Validate before sending any part of the command.
    if (!path) return ERR_PATH;
    while (len < MAX_STRING_LEN && path[len]) len++;
    if (!len || len == MAX_STRING_LEN) return ERR_PATH;

    ED_TRY(ed_cmd_tx(cmd));
    if (option) ED_TRY(ed_fifo_wr(option, 1));
    return ed_tx_string(path, len);
}

//****************************************************************************** device
int ed_rtc_get(RtcTime *time) {

    u8 bcd[6];

    ED_TRY(ed_cmd_tx(CMD_RTC_GET));
    ED_TRY(ed_fifo_rd(bcd, sizeof bcd));

    for (unsigned i = 0; i < sizeof bcd; i++) {
        u8 hi = bcd[i] >> 4;
        u8 lo = bcd[i] & 15;
        if (hi > 9 || lo > 9) return ERR_RTC;
        bcd[i] = hi * 10 + lo;
    }

    RtcTime t = {bcd[0], bcd[1], bcd[2], bcd[3], bcd[4], bcd[5]};
    if (!t.mon || t.mon > 12 || !t.dom || t.dom > 31 ||
        t.hur > 23 || t.min > 59 || t.sec > 59) return ERR_RTC;

    *time = t;
    return 0;
}

int ed_dev_get_path(char *path, PathType path_type, u16 capacity) {

    u8 arg = path_type;

    ED_TRY(ed_cmd_tx(CMD_ROM_PATH));
    ED_TRY(ed_fifo_wr(&arg, 1));

    int resp = ed_rx_string(path, capacity);
    if (resp && resp != ERR_PATH) return resp;
    ED_TRY(ed_check_status());
    return resp;
}

int ed_dev_get_sibling(char *path, const char *name) {

    u16 pos = 0;

    ED_TRY(ed_dev_get_path(path, PATH_TYPE_ROM, MAX_STRING_LEN));
    for (u16 i = 0; path[i]; i++) {
        if (path[i] == '/' || path[i] == '\\') pos = i + 1;
    }

    while (*name) {
        if (pos + 1 >= MAX_STRING_LEN || *name == '/' || *name == '\\') return ERR_PATH;
        path[pos++] = *name++;
    }
    path[pos] = 0;
    return 0;
}

//****************************************************************************** directory
static int ed_rx_file_info(FileInfo *inf) {

    u8 attr;

    // Only the first nine bytes are on the wire. Decode without struct padding.
    ED_TRY(ed_rx_u32(&inf->size));
    ED_TRY(ed_rx_u16(&inf->date));
    ED_TRY(ed_rx_u16(&inf->time));
    ED_TRY(ed_fifo_rd(&attr, 1));
    inf->is_dir = attr & AT_DIR;
    return ed_rx_string(inf->file_name, inf->capacity);
}

int ed_fs_dir_load(const char *path, u8 options) {

    ED_TRY(ed_tx_path(CMD_F_DIR_LD, path, &options));
    return ed_check_status();
}

int ed_fs_dir_get_size(u16 *size) {

    ED_TRY(ed_cmd_tx(CMD_F_DIR_SIZE));
    return ed_rx_u16(size);
}

int ed_fs_dir_get_recs(u16 start_idx, u16 amount, u16 max_name_len) {

    ED_TRY(ed_cmd_tx(CMD_F_DIR_GET));
    ED_TRY(ed_tx_u16(start_idx));
    ED_TRY(ed_tx_u16(amount));
    return ed_tx_u16(max_name_len);
}

int ed_rx_next_rec(FileInfo *inf) {

    ED_TRY(ed_rx_response());
    return ed_rx_file_info(inf);
}

int ed_fs_dir_make(const char *path) {

    ED_TRY(ed_tx_path(CMD_F_DIR_MK, path, 0));
    return ed_check_status();
}

//****************************************************************************** file
int ed_fs_file_info(const char *path, FileInfo *inf) {

    ED_TRY(ed_tx_path(CMD_F_FINFO, path, 0));
    ED_TRY(ed_rx_response());
    return ed_rx_file_info(inf);
}

int ed_fs_file_size(const char *path, u32 *size) {

    FileInfo inf = {.file_name = 0, .capacity = 0};

    ED_TRY(ed_fs_file_info(path, &inf));
    *size = inf.size;
    return 0;
}

int ed_fs_file_close(void) {

    read_path[0] = 0;
    ED_TRY(ed_cmd_tx(CMD_F_FCLOSE));
    ED_TRY(ed_check_status());
    write_pending = 0;
    return 0;
}

// The MCU replaces read sessions on open. Only writes need a close command.
int ed_fs_file_release(void) {

    return write_pending ? ed_fs_file_close() : 0;
}

int ed_fs_file_open(const char *path, u8 mode) {

    ED_TRY(ed_fs_file_release());
    // Even a failed open may have displaced the previous file.
    read_path[0] = 0;
    ED_TRY(ed_tx_path(CMD_F_FOPN, path, &mode));
    ED_TRY(ed_check_status());
    write_pending = mode & FA_WRITE;
    return 0;
}

int ed_fs_file_select_read(const char *path) {

    if (path && read_path[0] && !strcmp(path, read_path)) return 0;
    ED_TRY(ed_fs_file_open(path, FA_READ));
    // ed_tx_path already checked the length. The caller may reuse its buffer.
    strcpy(read_path, path);
    return 0;
}

int ed_fs_file_set_ptr(u32 addr) {

    ED_TRY(ed_cmd_tx(CMD_F_FPTR));
    ED_TRY(ed_tx_u32(addr));
    return ed_check_status();
}

int ed_fs_file_read(void *dst, u32 len) {

    u8 *dst8 = dst;

    while (len) {
        u16 block = len > READ_BLOCK_SIZE ? READ_BLOCK_SIZE : len;

        ED_TRY(ed_cmd_tx(CMD_F_FRD));
        ED_TRY(ed_tx_u32(block));
        ED_TRY(ed_rx_response());
        ED_TRY(ed_fifo_rd(dst8, block));

        len -= block;
        dst8 += block;
    }
    return 0;
}

int ed_fs_file_read_at(void *ctx, u32 addr, void *dst, u32 len) {

    (void)ctx;
    ED_TRY(ed_fs_file_set_ptr(addr));
    return ed_fs_file_read(dst, len);
}

int ed_fs_file_write(const void *src, u32 len) {

    const u8 *src8 = src;

    if (!len) return 0;
    ED_TRY(ed_cmd_tx(CMD_F_FWR));
    ED_TRY(ed_tx_u32(len));

    while (len) {
        u16 block = len > ACK_BLOCK_SIZE ? ACK_BLOCK_SIZE : len;

        ED_TRY(ed_rx_response());
        ED_TRY(ed_fifo_wr(src8, block));

        len -= block;
        src8 += block;
    }
    return ed_check_status();
}
