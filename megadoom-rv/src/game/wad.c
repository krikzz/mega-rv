#include "wad.h"

static uint32_t le32(const unsigned char *p)
{
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

int wad_open(wad_file *w, read_at_fn read, void *ctx, uint32_t size)
{
    unsigned char h[12];
    if (size < sizeof h || read(ctx, 0, h, sizeof h)) return -1;
    if ((h[0]!='I' && h[0]!='P') || h[1]!='W' || h[2]!='A' || h[3]!='D')
        return -1;
    uint32_t count = le32(h+4), dir = le32(h+8);
    if (dir > size || count > (size-dir)/16) return -1;
    *w = (wad_file){read, ctx, size, count, dir};
    return 0;
}

int wad_get(const wad_file *w, uint32_t index, wad_entry *out)
{
    unsigned char b[16];
    if (index >= w->count ||
        w->read(w->ctx, w->directory + index*16, b, sizeof b)) return -1;
    uint32_t off = le32(b), size = le32(b+4);
    if (!size) off = 0; // Empty markers may have meaningless offsets.
    if (off > w->size || size > w->size-off) return -1;
    out->offset = off;
    out->size = size;
    for (int i=0; i<8; ++i) out->name[i] = b[8+i];
    out->name[8] = 0;
    return 0;
}

int wad_read(const wad_file *w, const wad_entry *e, uint32_t pos,
             void *dst, uint32_t length)
{
    if (e->offset > w->size || e->size > w->size-e->offset ||
        pos > e->size || length > e->size-pos) return -1;
    return length ? w->read(w->ctx, e->offset+pos, dst, length) : 0;
}
