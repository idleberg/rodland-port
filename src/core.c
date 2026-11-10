#include "core.h"

uint8_t ram[RAM_SIZE] = {0};
void (*AllocHook)(uint32_t addr, uint32_t size);

/* The allocator, $4F56..$50D8. Free blocks are kept sorted by address in a
   singly linked list of nodes: +0 next, +4 size. Each list head is a node
   whose size stays 0. */

/* $50C4 */
static void FreeListsInit(void)
{
    wr32(FreeListHigh, 0);
    wr32(FreeListHigh + 4, 0);
    wr32(FreeListChip, 0);
    wr32(FreeListChip + 4, 0);
}

/* $50AE: frees [start, start+len) shrunk to 8-byte bounds. */
static void MemAddRegion(uint32_t start, uint32_t len)
{
    uint32_t end = (start + len) & ~7u;
    start = (start + 7) & ~7u;
    FreeMem(start, end - start);
}

/* $4F56 */
void MemInit(void)
{
    FreeListsInit();
    MemAddRegion(0x25364, 0x80000 - 0x25364);
}

/* $4FAA: first fit, chip list only. */
uint32_t AllocMem(uint32_t size)
{
    uint32_t prev, blk = FreeListChip;
    IntsOff();
    size = (size + 7) & ~7u;
    for (;;) {
        prev = blk;
        blk = rd32(prev);
        if (!blk)
            break;
        if (size > rd32(blk + 4))
            continue;
        wr32(prev, rd32(blk));
        uint32_t rest = rd32(blk + 4) - size;
        if (rest)
            FreeMem(blk + size, rest);
        if (AllocHook)
            AllocHook(blk, size);
        break;
    }
    IntsOn();
    return blk;
}

/* $4F8C: never returns 0. */
uint32_t AllocMemWait(uint32_t size)
{
    uint32_t blk;
    while (!(blk = AllocMem(size))) {
        /* move.w #$F00,COLOR00: red screen while it frees banks */
        Untranslated("BankFreeAll", 0xB43E);
        /* then BankLoadPending, and try again */
    }
    return blk;
}

/* $4F6E: AllocMemWait, then clears the size rounded up to 8 bytes. */
uint32_t AllocMemClear(uint32_t size)
{
    uint32_t blk = AllocMemWait(size);
    for (uint32_t i = 0; i < ((size + 7) >> 3 & 0xFFFF) * 8; i++)
        wr8(blk + i, 0);
    return blk;
}

/* $504A: absorbs the next node if it starts where this one ends. */
static void MemMerge(uint32_t node)
{
    uint32_t next = node + rd32(node + 4);
    if (next != rd32(node))
        return;
    wr32(node, rd32(next));
    wr32(node + 4, rd32(node + 4) + rd32(next + 4));
}

/* $4FF6 */
void FreeMem(uint32_t addr, uint32_t size)
{
    if (!size || !addr)
        return;
    IntsOff();
    size = (size + 7) & ~7u;
    wr32(addr + 4, size);
    uint32_t prev = addr >= 0x80000 ? FreeListHigh : FreeListChip;
    while (rd32(prev) && rd32(prev) < addr)
        prev = rd32(prev);
    wr32(addr, rd32(prev));
    wr32(prev, addr);
    MemMerge(addr);
    MemMerge(prev);
    IntsOn();
}

/* $4A5E: a shift/XOR step on RandomSeed. Returns the new seed, which the
   original leaves in d0. */
uint32_t RandomNext(void)
{
    uint32_t old = rd32(RandomSeed), s = old << 1;
    if ((old & 0x80000000u) || !s) /* add.l d0,d0; bhi skips the eor */
        s ^= 0x1D872B41u;
    s = s << 16 | s >> 16;
    wr32(RandomSeed, s);
    return s;
}
