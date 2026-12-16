#pragma once
#include <stdint.h>

enum { DOS_FILE_LIMIT=512*1024 };
typedef struct {
    const uint8_t *data;
    unsigned pos,limit,atomic;
} DosStream;

// Duke dfread: delta rows, split on a whole row at 16 KiB.
int dosRows(DosStream *stream,void *data,unsigned stride,unsigned rows);
