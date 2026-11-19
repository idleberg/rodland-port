#include "disk.h"

/* Translation of the bootblock unpacker at $16C. The stream is read backwards
   from the end of the packed data, and the output is written backwards from
   the end of the unpacked data. Bits come MSB-first from a byte buffer whose
   lowest set bit is a sentinel. Labels name the 68k routines. */

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

typedef struct {
    const uint8_t *start, *p; /* p moves down towards start */
    unsigned buf;
    int err;
} Bits;

/* $224 */
static int getbit(Bits *b)
{
    int c = b->buf >> 7 & 1;
    b->buf = b->buf << 1 & 0xFF;
    if (b->buf)
        return c;
    if (b->p == b->start) {
        b->err = 1;
        return 0;
    }
    unsigned next = *--b->p;
    b->buf = (next << 1 | (unsigned)c) & 0xFF;
    return next >> 7;
}

static unsigned getbits(Bits *b, int n)
{
    unsigned v = 0;
    while (n--)
        v = v << 1 | (unsigned)getbit(b);
    return v;
}

/* $1D8: number of literal bytes that follow */
static unsigned literal_count(Bits *b)
{
    static const uint8_t bits[4] = {10, 3, 2, 2}, base[4] = {14, 7, 4, 1};
    if (!getbit(b))
        return 0;
    if (!getbit(b))
        return 1;
    int i = 3;
    unsigned n;
    for (;;) {
        n = getbits(b, bits[i]);
        if (i == 0 || n != (1u << bits[i]) - 1)
            break;
        i--;
    }
    return n + base[i] + 1;
}

/* $22E: match length */
static unsigned match_length(Bits *b)
{
    static const uint8_t bits[5] = {10, 2, 1, 0, 0}, base[5] = {10, 6, 4, 3, 2};
    int i = 4;
    while (i > 0 && getbit(b))
        i--;
    return getbits(b, bits[i]) + base[i];
}

/* $262: match offset */
static unsigned match_offset(Bits *b, unsigned length)
{
    static const uint8_t bits[3] = {12, 5, 8};
    static const uint16_t base[3] = {0x120, 0, 0x20};
    if (length == 2)
        return getbit(b) ? getbits(b, 9) + 0x40 : getbits(b, 6);
    int i = 2;
    while (i > 0 && getbit(b))
        i--;
    return getbits(b, bits[i]) + base[i];
}

long disk_unpack(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap)
{
    if (in_len < PACK_HEADER_SIZE || be32(in) != PACK_MAGIC)
        return DISK_ERR_FORMAT;
    uint32_t unpacked = be32(in + 4), packed = be32(in + 8);
    if (packed == 0 || packed > in_len - PACK_HEADER_SIZE || unpacked > out_cap)
        return DISK_ERR_FORMAT;

    Bits b = {in + PACK_HEADER_SIZE, in + PACK_HEADER_SIZE + packed, 0, 0};
    b.buf = *--b.p;
    size_t o = unpacked;
    for (;;) {
        unsigned n = literal_count(&b);
        if (b.err || n > o || n > (size_t)(b.p - b.start))
            return DISK_ERR_DATA;
        while (n--)
            out[--o] = *--b.p;
        if (b.p == b.start)
            break;

        unsigned length = match_length(&b), offset = match_offset(&b, length);
        size_t from = offset ? o + offset + length - 1 : o + 1;
        if (b.err || length > o || from > unpacked)
            return DISK_ERR_DATA;
        while (length--)
            out[--o] = out[--from];
    }
    return o == 0 ? (long)unpacked : DISK_ERR_DATA;
}

int disk_scan(const uint8_t *adf, size_t len, DiskPack *packs, int max)
{
    int n = 0;
    for (size_t off = 0; off + PACK_HEADER_SIZE <= len && off < DISK_CRACKTRO_OFFSET && n < max; off += 512) {
        if (be32(adf + off) != PACK_MAGIC || be32(adf + off + 4) > PACK_MAX_UNPACKED)
            continue;
        packs[n].offset = (uint32_t)off;
        packs[n].unpacked_size = be32(adf + off + 4);
        packs[n].packed_size = be32(adf + off + 8);
        n++;
    }
    return n;
}
