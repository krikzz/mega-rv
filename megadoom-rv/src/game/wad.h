#ifndef MD_WAD_H
#define MD_WAD_H
#include <stdint.h>

// Return zero only after reading all requested bytes at the given file offset.
typedef int (*read_at_fn)(void *, uint32_t, void *, uint32_t);
typedef struct {
    read_at_fn read;
    void *ctx;
    uint32_t size, count, directory;
} wad_file;

typedef struct {
    uint32_t offset, size;
    char name[9];
} wad_entry;

int wad_open(wad_file *, read_at_fn, void *, uint32_t size);
int wad_get(const wad_file *, uint32_t index, wad_entry *);
int wad_read(const wad_file *, const wad_entry *, uint32_t pos, void *, uint32_t length);
#endif
