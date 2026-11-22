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

/* A word as adda.w and (d16,An) use it: sign-extended to 32 bits. */
static inline uint32_t sext16(uint16_t w) { return (uint32_t)(int32_t)(int16_t)w; }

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
#define AbortOnFire 0x229A5u /* $351D(a6): set for a whole game, from PlayGame on */
#define InGame 0x229A6u
#define GameWon 0x229A8u /* $3520(a6): the last boss is beaten ($633C); players stop respawning */
#define RandomSeed 0x229B0u
#define MusicOff 0x22E0Au

/* More of Vars, named as a6 offsets. */
/* A level's cell bitmaps, a word a row from the top, bit n column n. */
#define LadderMap (Vars + 2u)              /* +$5E's rows, each ORed with the two above */
#define FlowerMap (Vars + 0x20u)           /* 13 rows from +$44, then 0 */
#define FloorMap (Vars + 0x3Eu)            /* 13 rows from +$2A, then $FFFF */
#define FlowerCells (Vars + 0x1590u)       /* (col, row) words of FlowerMap's cells, shuffled */
#define FlowerKind (Vars + 0x15D0u)
#define FlowerCount (Vars + 0x15D2u)       /* flowers left */
#define CopperListA (Vars + 0x88u)         /* the two copper list structs (gfx.c): +0 their bitplanes */
#define CopperListB (Vars + 0x492u)
#define COPPER_PLANES 0x7700u              /* each list's bitplanes: 4 planes, $1DC0 apart */
#define Screen (Vars + 0x89Cu)            /* the screen's bitplanes, 4 planes $1DC0 apart, 34 bytes a row */
#define BossScreen (Vars + 0xCA6u)        /* the boss stage's second screen, a copper list struct like Screen */
#define BlitSource (Vars + 0x10B8u)        /* two copper list structs TaskRender restores from */
#define BlitSource2 (Vars + 0x10BCu)
#define ObjectEpoch (Vars + 0x140Cu)       /* bumped to end every object watching it (ObjectSpawn's default) */
#define HurryOn (Vars + 0x1884u)           /* $FF once the hurry-up is on (TaskHurry): enemies take the hurry look */
#define HurryPaused (Vars + 0x1885u)       /* the hurry's count paused (TaskFlowersAll): enemies leave $A4AC, objects freeze ($54B6) */
#define PlayerEpoch (Vars + 0x140Eu)       /* the same for the players' objects; QuitGame bumps it */
#define ShotEpoch (Vars + 0x1410u)         /* the same for enemies' shots */
#define EnemyEpoch (Vars + 0x1412u)        /* the same for enemies; QuitGame bumps it */
#define ObjectsHidden (Vars + 0x1498u)     /* ObjectDraw draws nothing while set */
#define LevelCount (Vars + 0x1414u)        /* bumped as each level starts */
#define LevelRecord (Vars + 0x1566u)       /* this level's $74-byte record */
#define MapFirstLevel (Vars + 0x156Au)     /* the loaded map pack's first level */
#define MapPackLoaded (Vars + 0x156Cu)     /* pack index, 0 for none */
#define MapPackWanted (Vars + 0x156Eu)
#define MapPack (Vars + 0x1570u)           /* its block */
#define MapMaps (Vars + 0x1574u)           /* its maps, $E0 bytes each */
#define MapTiles (Vars + 0x1578u)          /* its tiles, 128 bytes each: 4 planes of 16 x 16 */
#define MapPalette (Vars + 0x157Cu)
#define EnemiesLeft (Vars + 0x15D4u)
#define LevelMap (Vars + 0x15DAu)          /* this level's 16 x 14 tile numbers */
#define PrintCol (Vars + 0x18A4u)          /* PrintString's cursor, in characters */
#define PrintRow (Vars + 0x18A6u)
#define PrintDelay (Vars + 0x18AAu)        /* ticks between PrintString's characters */
#define PrintBack (Vars + 0x18ACu)         /* BigGlyph reads the background here */
#define PrintPlanesB (Vars + 0x18B0u)      /* and draws into these two */
#define PrintPlanesA (Vars + 0x18B4u)
#define PrintColours (Vars + 0x18B8u)      /* BigGlyph's plane pattern, 4 bytes a row */
#define ColorCycleCount (Vars + 0x34F8u)   /* 0..7, negative stops ColorCycle */
#define RenderInGame (Vars + 0x34FAu)      /* TaskRender's in-game work on */
#define FadeTint (Vars + 0x3506u)          /* towards white, 0..$100 */
#define FadeDark (Vars + 0x3508u)          /* towards black, 0..$100 */
#define PaletteCurrent (Vars + 0x350Au)
#define Shot (Vars + 0x189Eu)             /* long: x, y words of kind $D's shot, 0 none; +4 its direction */
#define Beams (Vars + 0x1842u)            /* two bonus beams, $1A apart (bonus.c) */
#define CellPairs (Vars + 0x1580u)        /* two, 8 bytes each (x, y of each end), from the record's +8 and +$C */
#define Lifts (Vars + 0x1876u)            /* two, 6 apart: +0 in use, +2 x, +4 y */
#define BossStageOn (Vars + 0x351Fu)       /* set through the boss stage: ObjectDraw clips at $D0 */
#define LevelOver (Vars + 0x3521u)
#define GameQuit (Vars + 0x3522u)          /* set by QuitGame */
#define PrintFireCuts (Vars + 0x3523u)     /* PrintString stops on fire; cleared after */
#define JoinBlocked (Vars + 0x3524u)       /* TaskPlayer waits while it's set */
#define ScreenCleared (Vars + 0x3526u)     /* set by ScreenClear */
#define LevelIndex (Vars + 0x352Cu)        /* 0-based */
#define DemoIndex (Vars + 0x3530u)         /* 0..3 */
#define SongRequest (Vars + 0x397Cu)
#define SongLevel (Vars + 0x397Eu)         /* this level's song */

/* Player record, $50 bytes at Player1 and Player2. */
#define PLAYER_LEN 0x50u
#define P_SMASH 0x1         /* set for a frame as a smash lands */
#define P_FLAG2 0x2         /* set while a smash swings round; enemies check it ($8DD2) */
#define P_OUT 0x3           /* no lives drawn */
#define P_BANK 0x4          /* its sprite bank */
#define P_DEAD 0x5          /* set by its object as a life ends */
#define P_HIT 0x6           /* set once it's done blinking in: enemies can touch it ($8EF0) */
#define P_DYING 0x7         /* set by the enemy that touched it */
#define P_BUSY 0x8          /* a ladder or rod move under way */
#define P_LADDER_FRAME 0x9  /* the frame its ladders show */
#define P_EXTRA 0xA         /* EXTRA letters, bit 0 = E */
#define P_PLAYBACK 0xB      /* input from a demo stream */
#define P_RECORDING 0xC     /* input recorded to a demo stream */
#define P_INPUT 0xD         /* this frame's joystick byte: bit 0 up, 1 left, 2 down, 3 right, 7 fire */
#define P_INPUT_PREV 0xE
#define P_START_FLAGS 0xF   /* its object's OBJ_FLAGS at a life's start */
#define P_START_X 0x10
#define P_COMBO 0x12        /* flowers picked in a row, at most 4 */
#define P_FLASH 0x14        /* ticks left blinking in */
#define P_JOY 0x16          /* long: its JoyPort word */
#define P_LADDERS 0x1A      /* bumped as a ladder is built; its ladders watch it */
#define P_X 0x1C            /* its object's position, copied each frame */
#define P_Y 0x1E
#define P_HOLD 0x20         /* long: the rod tip's x and y words while it's out; enemies check it ($8D90) */
#define P_CARRY 0x24        /* long: where the caught enemy is held, x and y words; 0 for none */
#define P_SCORE 0x28
#define P_HISCORE 0x2C
#define P_HUD_ROW 0x36
#define P_LIFE_COLOURS 0x38
#define P_LIFE_CHAR 0x3C
#define P_LIVES 0x44
#define P_STREAMS 0x46      /* long: its demo streams, $100 bytes each */
#define P_STREAM_AT 0x4A    /* long: the stream's current (byte, frames) pair */
#define P_STREAM_LEFT 0x4F  /* frames left on that pair */

/* Task block, $116 bytes; a list head is a block too. */
#define TASK_NEXT 0x0
#define TASK_PREV 0x4
#define TASK_SP 0xE
#define TASK_PRIO 0x112
#define TASK_SIZE 0x114

/* Object block, $18C bytes: a VBL task (ObjectSpawn) with these past the
   task fields. +$15C, +$160 and +$169 are copied or cleared with the rest,
   meaning unknown. */
#define OBJ_WATCH 0x8          /* long: the word it watches */
#define OBJ_WATCHED 0xC        /* that word at spawn; the object ends when it moves */
#define OBJ_PARENT 0x116
#define OBJ_CHILDREN 0x11A
#define OBJ_SIBLING 0x11E
#define OBJ_X 0x122            /* 16.16 */
#define OBJ_Y 0x126            /* 16.16 */
#define OBJ_DX 0x12A
#define OBJ_DY 0x12E           /* long, 16.16, where an object keeps one */
#define OBJ_FLAGS 0x145        /* bit 0 mirrored, 1 keeps its priority, 2 hidden, 5/6 other draws */
#define OBJ_FRAME 0x146        /* word: bank, then frame */
#define OBJ_ANIM 0x148         /* cursor into frame bytes, $FF loops */
#define OBJ_ANIM_START 0x14C
#define OBJ_ANIM_LEFT 0x150    /* ticks to the next frame */
#define OBJ_ANIM_TICKS 0x154   /* ticks a frame */
#define OBJ_PATH 0x158
#define OBJ_HOME_X 0x164
#define OBJ_HOME_Y 0x166
#define OBJ_RECORD 0x15C       /* a player object's, and its children's, player record */
#define OBJ_ON_LIFT 0x169
#define OBJ_KIND 0x16A

#endif
