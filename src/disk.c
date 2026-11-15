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

/* The cracktro's decruncher, its hunk's code from +0 (on the disk at
   DISK_CRACKTRO_OFFSET + $24). The stream at +$E8 is packed length,
   unpacked length and an eor.l sum, then the packed longs, read backwards
   from the end; the output is written backwards too. Bits come LSB-first
   from a long whose highest set bit is a sentinel. */
#define CRACK_DATA (DISK_CRACKTRO_OFFSET + 0x24 + 0xE8)

typedef struct {
    const uint8_t *start, *p;
    uint32_t bits, sum;
    int err;
} Crunch;

/* $C2: the next long, into the sum, its low bit out and the sentinel in */
static int crunch_refill(Crunch *c)
{
    if (c->p - c->start < 4) {
        c->err = 1;
        return 0;
    }
    c->p -= 4;
    uint32_t v = be32(c->p);
    c->sum ^= v;
    c->bits = v >> 1 | 0x80000000u;
    return v & 1;
}

static int crunch_bit(Crunch *c)
{
    int b = c->bits & 1;
    c->bits >>= 1;
    return c->bits ? b : crunch_refill(c);
}

/* $CE */
static unsigned crunch_bits(Crunch *c, int n)
{
    unsigned v = 0;
    while (n--)
        v = v << 1 | (unsigned)crunch_bit(c);
    return v;
}

int disk_crack_unpack(const uint8_t *adf, size_t len, uint8_t out[DISK_CRACK_SIZE])
{
    if (len < CRACK_DATA + 12)
        return DISK_ERR_DATA;
    uint32_t packed = be32(adf + CRACK_DATA), unpacked = be32(adf + CRACK_DATA + 4);
    if (unpacked != DISK_CRACK_SIZE || packed < 4 || packed > len - CRACK_DATA - 12)
        return DISK_ERR_DATA;
    Crunch c = {adf + CRACK_DATA + 12, adf + CRACK_DATA + 12 + packed, 0, be32(adf + CRACK_DATA + 8), 0};
    c.p -= 4;
    c.bits = be32(c.p); /* the first long carries its own sentinel */
    c.sum ^= c.bits;
    size_t o = unpacked;
    while (o > 0 && !c.err) {
        unsigned n, off = 0, copy = 1;
        if (!crunch_bit(&c)) {
            if (crunch_bit(&c)) /* $8C: 2 bytes back up to $FF */
                n = 2, off = crunch_bits(&c, 8);
            else /* $32: 1 to 8 literal bytes */
                n = crunch_bits(&c, 3) + 1, copy = 0;
        } else {
            unsigned t = crunch_bits(&c, 2);
            if (t < 2) /* $82: 3 or 4 bytes, 9 or 10 offset bits */
                n = t + 3, off = crunch_bits(&c, (int)t + 9);
            else if (t == 3) /* $58: 9 to $108 literal bytes */
                n = crunch_bits(&c, 8) + 9, copy = 0;
            else /* $72: 1 to $100 bytes, 12 offset bits */
                n = crunch_bits(&c, 8) + 1, off = crunch_bits(&c, 12);
        }
        if (n > o || (copy && o - 1 + off >= unpacked))
            return DISK_ERR_DATA;
        while (n--) {
            o--;
            out[o] = copy ? out[o + off] : (uint8_t)crunch_bits(&c, 8);
        }
    }
    return c.err || c.sum ? DISK_ERR_DATA : 0;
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
