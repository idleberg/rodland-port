#include "core.h"
#include "disk.h"

#include <stdlib.h>

/* The runtime loader and sprite banks. A bank is a pack loaded into an
   AllocMemWait block: 32 frame pointers at +0, frames from +$80. A frame is
   +0 width, +2 height, +4 x offset, +8 colour key (then its mask), +$C its
   mirrored copy (itself until made), +$10 words a row, +$12 bytes a plane,
   +$14 spare bits on the right, then 4 planes. */

#define BankRefs (Vars + 0x151E) /* 32 words */
#define PACK_TABLE 0xF2EEu
#define REVERSE 0xB6B2u /* bytes bit-reversed */

void (*DiskReadHook)(uint32_t track);

/* $E914: reads into dest through the track buffer, allocated on first use. */
uint32_t DiskRead(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest)
{
    if (!rd32(DiskTrackBuf))
        wr32(DiskTrackBuf, AllocMemWait(0x3300));
    /* ponytail: the DMA leaves the track's MFM there, which the port doesn't
       make; zeros' MFM stands in, so a block later allocated over it reads
       as MFM does, never 0..3 (master8's E_BLOCKED at $644C). The real bytes
       depend on where the read started on the track. */
    for (uint32_t a = rd32(DiskTrackBuf), n = 0; n < 0x3300; n++)
        wr8(a + n, 0xAA);
    if (DiskReadHook)
        DiskReadHook(rd32(DiskTrackBuf));
    return DiskIo(sector, count, flags, dest);
}

/* $E900: until it succeeds, forever. */
void DiskReadRetry(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest)
{
    while (DiskRead(sector, count, flags, dest))
        ;
}

/* $E8D8: the motor off through DiskIo (a $1E return, ignored), then the
   track buffer freed. */
void DiskMotorOff(void)
{
    DiskIo(0, 0, 0x8000, 0);
    if (rd32(DiskTrackBuf)) {
        FreeMem(rd32(DiskTrackBuf), 0x3300);
        wr32(DiskTrackBuf, 0);
    }
}

/* $F2DA */
uint32_t PackLookup(uint16_t pack, uint16_t *sector, uint16_t *count)
{
    uint32_t at = PACK_TABLE + (uint16_t)(pack * 8);
    *sector = rd16(at);
    *count = rd16(at + 2);
    return rd32(at + 4);
}

/* $F170: unpacks the pack at src in place, then clears the $10C bytes after
   the data. Returns the unpacked size, 0 (and no change) if src isn't a pack.
   The original decodes upwards of src and moves the result down; it leaves
   the same bytes behind as unpacking aside. */
uint32_t Unpack(uint32_t src)
{
    if (rd32(src) != PACK_MAGIC)
        return 0;
    uint32_t size = rd32(src + 4), packed = rd32(src + 8);
    uint8_t *in = malloc(PACK_HEADER_SIZE + packed), *out = malloc(size ? size : 1);
    if (!in || !out)
        abort();
    for (uint32_t i = 0; i < PACK_HEADER_SIZE + packed; i++)
        in[i] = rd8(src + i);
    long n = disk_unpack(in, PACK_HEADER_SIZE + packed, out, size);
    if (n != (long)size)
        CoreStop("Unpack: pack at $%X doesn't unpack", (unsigned)src);
    for (uint32_t i = 0; i < size; i++)
        wr8(src + i, out[i]);
    for (uint32_t i = 0; i < 0x10C; i++)
        wr8(src + size + i, 0);
    free(in);
    free(out);
    UnpackWait();
    return size;
}

/* $B560: the derived fields, and the mask: set wherever any plane differs
   from the colour key. */
static void FrameInit(uint32_t f)
{
    wr32(f + 0xC, f);
    uint16_t words = (uint16_t)((int16_t)(rd16(f) + 0xF) >> 4);
    wr16(f + 0x10, words);
    uint16_t plane = (uint16_t)(words * rd16(f + 2) * 2);
    wr16(f + 0x12, plane);
    wr16(f + 0x14, (uint16_t)((uint16_t)(words << 4) - rd16(f)));
    uint32_t mask = AllocMemWait((uint32_t)(int32_t)(int16_t)plane), at = mask;
    uint16_t key = rd16(f + 8), k[4];
    for (int i = 0; i < 4; i++)
        k[i] = key >> i & 1 ? 0xFFFF : 0;
    wr32(f + 8, mask);
    uint32_t p = f + 0x16;
    for (int16_t n = (int16_t)plane >> 1; n > 0; n--, p += 2, at += 2) {
        uint16_t m = 0;
        for (int i = 0; i < 4; i++)
            m |= rd16(p + (uint32_t)(int16_t)plane * (uint32_t)i) ^ k[i];
        wr16(at, m);
    }
}

/* $B4D6: loads and unpacks pack, fills in its frame table and frames.
   Returns the bank. */
static uint32_t BankLoad(uint16_t pack)
{
    uint16_t sector, count;
    uint32_t size = PackLookup(pack, &sector, &count) + 0x80;
    uint32_t bank = AllocMemWait(size + 0x110);
    DiskReadRetry(sector, count, 0, bank + 0x80);
    Unpack(bank + 0x80);
    uint32_t end = bank + size, table = bank, f = bank;
    for (int i = 0; i < 32; i++, f += 4)
        wr32(f, 0);
    while (f < end) {
        wr32(table, f);
        table += 4;
        FrameInit(f);
        f += 0x16 + (uint32_t)(int16_t)(uint16_t)(rd16(f + 0x12) * 4);
    }
    return bank;
}

/* The shape TitlePictureLoad ($D29E), PictureLoad ($D440) and MapPackLoad
   ($5EF4) share: pack into a new block of its size + $110, that size kept
   at size_at (if not 0), the block at at, then read. Not unpacked. */
uint32_t PackLoad(uint16_t pack, uint32_t at, uint32_t size_at)
{
    uint16_t sector, count;
    uint32_t size = PackLookup(pack, &sector, &count);
    if (size_at)
        wr32(size_at, size + 0x110);
    uint32_t blk = AllocMemWait(size + 0x110);
    wr32(at, blk);
    DiskReadRetry(sector, count, 0, blk);
    return blk;
}

/* BankRef for each of n banks, in order. */
void BankRefList(const uint16_t *banks, size_t n)
{
    for (size_t i = 0; i < n; i++)
        BankRef(banks[i]);
}

/* $B426 */
void BankRef(uint16_t bank) { wr16(BankRefs + (uint16_t)(bank * 2), (uint16_t)(rd16(BankRefs + (uint16_t)(bank * 2)) + 1)); }

/* $B432 */
void BankUnref(uint16_t bank) { wr16(BankRefs + (uint16_t)(bank * 2), (uint16_t)(rd16(BankRefs + (uint16_t)(bank * 2)) - 1)); }

/* $B7F6: a frame's mask, and its mirrored copy if it has one. */
static void FrameFree(uint32_t f)
{
    FreeMem(rd32(f + 8), (uint32_t)(int32_t)(int16_t)rd16(f + 0x12));
    uint32_t m = rd32(f + 0xC);
    if (m != f) { /* the mirrored copy: $16 bytes plus 5 for each in its +$12 count */
        uint16_t n = rd16(m + 0x12);
        FreeMem(m, sext16((uint16_t)(n * 4 + n + 0x16)));
    }
}

/* $B7B2: the frames' masks, then the bank. The walk stops at bank + size,
   $80 short of where BankLoad's ends, as the original's does. */
static void BankFree(uint16_t pack, uint32_t bank)
{
    uint16_t sector, count;
    uint32_t size = PackLookup(pack, &sector, &count);
    for (uint32_t f = bank + 0x80; f < bank + size;
         f += 0x16 + sext16((uint16_t)(rd16(f + 0x12) * 4)))
        FrameFree(f);
    FreeMem(bank, size + 0x80 + 0x110);
}

/* $B464: frees the loaded banks nobody refers to. */
void BankFreeUnused(void)
{
    for (uint16_t i = 0; i < 32; i++)
        if (!rd16(BankRefs + 2u * i) && rd32(BankPtrs + 4u * i)) {
            BankFree(i, rd32(BankPtrs + 4u * i));
            wr32(BankPtrs + 4u * i, 0);
        }
}

/* $B404: frame (index & $1F) of bank (index >> 8 & $1F), 0 if not loaded. */
uint32_t BankFrame(uint16_t index)
{
    index &= 0x1F1F;
    uint32_t bank = rd32(BankPtrs + (uint32_t)(int16_t)((int16_t)index >> 6));
    if (!bank)
        return 0;
    return rd32(bank + (uint32_t)(int16_t)(uint16_t)((int8_t)index * 4));
}

/* $B670: one plane (or the mask) of f, mirrored left to right, from *src to
   *dst; both move on past it. */
static void MirrorPlane(uint32_t f, uint32_t *src, uint32_t *dst)
{
    int spare = rd16(f + 0x14) & 63;
    uint16_t words = rd16(f + 0x10), row = (uint16_t)(words * 2);
    for (uint16_t y = rd16(f + 2); y--;) {
        *dst += row;
        uint16_t prev = 0;
        for (uint16_t x = words; x--;) {
            uint16_t w = rd16(*src);
            *src += 2;
            uint16_t r = (uint16_t)(rd8(REVERSE + (w & 0xFF)) << 8 | rd8(REVERSE + (w >> 8)));
            uint32_t both = (uint32_t)prev << 16 | r;
            prev = r;
            both = spare % 32 ? both << spare % 32 | both >> (32 - spare % 32) : both;
            *dst -= 2;
            wr16(*dst, (uint16_t)both);
        }
        *dst += row;
    }
}

/* $B60C: makes f's mirrored copy: header, 4 planes, mask. */
static void FrameMirror(uint32_t f)
{
    uint16_t plane = rd16(f + 0x12);
    uint16_t len = (uint16_t)(plane * 4 + 0x16 + plane);
    uint32_t m = AllocMemWait((uint32_t)(int32_t)(int16_t)len);
    static const uint8_t copy[] = {0x0, 0x2, 0x6, 0x10, 0x12, 0x14};
    for (size_t i = 0; i < sizeof copy; i++)
        wr16(m + copy[i], rd16(f + copy[i]));
    wr16(m + 4, (uint16_t)(rd16(f) - rd16(f + 4)));
    wr32(f + 0xC, m);
    wr32(m + 0xC, f);
    uint32_t src = f + 0x16, dst = m + 0x16;
    for (int i = 0; i < 4; i++)
        MirrorPlane(f, &src, &dst);
    src = rd32(f + 8);
    wr32(m + 8, dst);
    MirrorPlane(f, &src, &dst);
}

/* $B5FE: f's mirrored copy, made on first use. */
uint32_t FrameMirrorGet(uint32_t f)
{
    if (rd32(f + 0xC) == f)
        FrameMirror(f);
    return rd32(f + 0xC);
}

/* $B5E2: every frame of bank gets its mirrored copy. */
void BankMirror(uint16_t bank)
{
    for (int i = 0x1F; i >= 0; i--) {
        uint32_t f = BankFrame((uint16_t)(bank << 8 | i));
        if (f && rd32(f + 0xC) == f) /* $B5FE */
            FrameMirror(f);
    }
}

/* $B494: loads every bank referred to but not loaded, then mirrors banks 0
   and 1. */
void BankLoadPending(void)
{
    for (uint32_t i = 0; i < 32; i++) {
        uint16_t refs = rd16(BankRefs + 2 * i);
        if (!refs || rd32(BankPtrs + 4 * i))
            continue;
        wr16(BankRefs + 2 * i, 0);
        uint32_t bank = BankLoad((uint16_t)i);
        wr32(BankPtrs + 4 * i, bank);
        wr16(BankRefs + 2 * i, refs);
    }
    BankMirror(0);
    BankMirror(1);
}
