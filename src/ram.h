/* The 512 KB of chip RAM at the original addresses (ADR 0003). Game state is
   read and written here big-endian, never mirrored into C structs. */
#ifndef RODLAND_RAM_H
#define RODLAND_RAM_H

#include <stdint.h>

#define RAM_SIZE 0x80000u

extern uint8_t ram[RAM_SIZE];

/* Addresses wrap at 512 KB, like chip RAM mirroring, so a stray pointer
   can't run off the array. */
static inline uint8_t rd8(uint32_t a) { return ram[a & (RAM_SIZE - 1)]; }
static inline void wr8(uint32_t a, uint8_t v) { ram[a & (RAM_SIZE - 1)] = v; }
static inline uint16_t rd16(uint32_t a) { return (uint16_t)(rd8(a) << 8 | rd8(a + 1)); }
static inline void wr16(uint32_t a, uint16_t v)
{
    wr8(a, (uint8_t)(v >> 8));
    wr8(a + 1, (uint8_t)v);
}
static inline uint32_t rd32(uint32_t a) { return (uint32_t)rd16(a) << 16 | rd16(a + 2); }
static inline void wr32(uint32_t a, uint32_t v)
{
    wr16(a, (uint16_t)(v >> 16));
    wr16(a + 2, (uint16_t)v);
}

/* Names from re/symbols.txt. Vars is a6 everywhere in the original. */
#define Vars 0x1F488u
#define FreeListHigh 0x1F500u /* $78(a6): blocks at $80000 and up */
#define FreeListChip 0x1F508u /* $80(a6): the only list AllocMem takes from */
#define KeyMatrix 0x1F4E2u   /* $5A(a6): one bit per raw key, set while held */
#define DiskHeadPos 0x1F4F2u /* $6A(a6): per drive, the track the head is on; <0 unknown */
#define JoyPort1 0x1F4FAu
#define JoyPort0 0x1F4FCu
#define LastKeyCode 0x1F4FEu
#define CopperListOther 0x20538u /* $10B0(a6): the list being drawn */
#define CopperList 0x2053Cu      /* $10B4(a6): the list shown */
#define TaskListMain 0x20548u
#define TaskListVbl 0x2065Eu
#define TaskList3 0x20774u
#define TaskCount 0x2088Au
#define TickCount 0x20890u
#define IntsOffNest 0x2089Eu
#define BankPtrs 0x20926u /* $149E(a6): 32 longs */
#define DiskTrackBuf 0x209EAu /* $1562(a6): DiskRead's $3300-byte buffer, 0 when freed */
#define FrameSkip 0x20920u
#define SavedVec60 0x20922u
#define Player1 0x20C28u
#define Player2 0x20C78u
#define Paused 0x20D13u
#define FontAlt 0x20D0Fu /* $1887(a6): set, the second font */
#define TextCol 0x20D44u /* TextState, $18BC(a6): its bit 0 a "lead with a space" flag */
#define TextRow 0x20D46u
#define TextColours 0x20D4Cu
#define TextBuf 0x22996u
#define DemoMode 0x229A2u
#define FireReleased 0x229A3u
#define AttractAbort 0x229A4u
#define AbortOnFire 0x229A5u
#define InGame 0x229A6u
#define RandomSeed 0x229B0u
#define MusicOff 0x22E0Au

/* Task block, $116 bytes; a list head is a block too. */
#define TASK_NEXT 0x0
#define TASK_PREV 0x4
#define TASK_SP 0xE
#define TASK_PRIO 0x112
#define TASK_SIZE 0x114

#endif
