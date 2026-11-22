/* The input log a reference run is replayed from, and the reference trace
   parity compares against (spec: port loop and verification harness). */
#ifndef RODLAND_REFLOG_H
#define RODLAND_REFLOG_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define REFLOG_ERR_LEN 160

/* Input log: line-oriented hex text.
     ADF <sha256>
     FSUAE <version>
     REC <name>
     F <frame> <joy1> <joy0> <ovr> [<key>...]   one per frame, from 0
     L <frame> <vbls> <busy> <sector> <count>   one per DiskIo call
     S <frame> <addr>                           one per sync point reached

   busy: the VBLs after the load's return during which the original's main
   list was still computing (Unpack, bank setup), up to its next settled
   frame or one where the VBL caught TaskHud running (trace_hud_site). 0
   when another load or a sync point comes first.

   sector, count: DiskIo's D1 and D2. Older logs have L <frame> <vbls>
   [<busy>]; their loads have count 0 and match any call. So does a logged
   call with count 0, which DiskIo fails before it seeks.

   S: the frame the main list reached a sync point in (ADR 0009), in order.
   A log with no S lines has no syncs. */

/* ponytail: fixed cap on key codes per frame, raise it if a log hits it */
#define INPUT_MAX_KEYS 16

typedef struct {
    uint8_t joy1, joy0; /* JoyPort1, JoyPort0 */
    uint8_t ovr;        /* INTREQR VERTB as read at $BD44 */
    uint8_t nkeys;
    uint8_t keys[INPUT_MAX_KEYS]; /* raw codes, as the level-2 handler decoded them */
} InputFrame;

typedef struct {
    uint32_t frame; /* the frame DiskIo was entered in */
    uint32_t vbls;  /* VblHandler entries until it returned */
    uint32_t busy;  /* VblHandler entries after that, until the next settled or TaskHud frame */
    uint32_t sector, count; /* count 0: not checked */
} InputLoad;

typedef struct {
    uint32_t frame; /* the frame the main list reached addr in */
    uint32_t addr;  /* one of SyncPoints */
} InputSync;

/* The sync points: addresses in TaskGameFlow's code just after a stretch of
   CPU time the port doesn't model, each reached once per pass through it
   (ADR 0009). Capture breaks on them; the core and the oracle wait there. */
extern const uint32_t SyncPoints[];
extern const int NSyncPoints;

typedef struct {
    char adf_sha256[65]; /* lowercase hex */
    char fsuae[64];
    char rec[256];
    InputFrame *frames;
    uint32_t nframes;
    InputLoad *loads;
    uint32_t nloads;
    InputSync *syncs;
    uint32_t nsyncs;
} InputLog;

/* Returns 0, or -1 with the line number and reason in err. On failure the
   log is left empty. */
int inputlog_read(FILE *f, InputLog *log, char err[REFLOG_ERR_LEN]);
int inputlog_write(FILE *f, const InputLog *log);
void inputlog_free(InputLog *log);

/* 0 if the ADF's SHA-256 is the one in the header, else -1 with both in err. */
int inputlog_check_adf(const InputLog *log, const uint8_t *adf, size_t len, char err[REFLOG_ERR_LEN]);

/* The core reads input only through this. With no log it's live: each
   frame is the frontend's, loads take the nominal duration, sync points
   don't wait (the core checks log for those). */
typedef struct {
    const InputLog *log; /* NULL: live */
    uint32_t next_load;
    uint32_t next_sync;
    uint32_t next_bg; /* the next SYNC_BACKGROUND line, met out of order */
    InputFrame live;     /* live: set by the frontend before each step, ovr 0 */
    uint32_t live_frame; /* live: the frame live's keys belong to */
    InputFrame out;      /* live: what input_frame hands out */
    InputLog *session;   /* live: NULL, or where each frame and load goes (a session log) */
} InputSource;

/* A session log's FSUAE line: played on the port, not recorded in FS-UAE. */
#define INPUTLOG_PORT_SESSION "none, a rodland session"

/* Live with a session: appends the load DiskIo ran in frame, taking vbls. */
void input_session_load(InputSource *src, uint32_t frame, uint32_t sector, uint32_t count, uint32_t vbls);

/* Points the cursors at the first load and sync logged in frame or later,
   for a run started from frame's dump (the ones before it are in the dump). */
void input_seek(InputSource *src, uint32_t frame);
/* NULL past the end of the log. Live: live, its keys only for live_frame. */
const InputFrame *input_frame(InputSource *src, uint32_t frame);
/* The VBLs a DiskIo call entered in frame has to run before it returns: up
   to the logged entry frame (the port, with no CPU time, gets there early),
   then the load's vbls and busy. -1 if the log has no more loads or the next
   one was logged for an earlier frame (the replay is out of step); -2 if the
   next one read another sector or count. On -2 the load isn't consumed, so
   src->log->loads[src->next_load] is the one logged. */
long input_load_vbls(InputSource *src, uint32_t frame, uint32_t sector, uint32_t count);
/* The VBLs the main list, reaching sync point addr in frame, runs before
   going on: up to the logged frame. 0 if the log has no syncs at all; -1 if
   the next logged sync is another point's or an earlier frame's (out of
   step). With none left, the original got there after the log's last frame:
   the VBLs to the log's end. */
long input_sync_vbls(InputSource *src, uint32_t frame, uint32_t addr);
/* A sync point the main list doesn't wait at: TaskImageSum's end, CPU time
   spread over thousands of frames. input_sync_vbls skips its lines. */
#define SYNC_BACKGROUND 0x52E2u
/* Nonzero, once per line, when the next line logged for addr (a
   SYNC_BACKGROUND point) is for frame or earlier; 0 before, and when none
   is left. */
int input_sync_reached(InputSource *src, uint32_t frame, uint32_t addr);

/* Reference trace, under work/ref/<run>/:
     trace.txt          <frame> <interrupted pc> <settled>, hex, one per frame from 0
     vars.bin           tier 1 per frame at a fixed TIER1_LEN stride
     chip_<frame>.bin   tier 2, full chip, frame in hex
     slow_first.bin     slow RAM at the first and last frames, if kept;
     slow_last.bin      parity fails when they differ */
#define TIER1_START 0x1F488u
#define TIER1_END 0x23000u
#define TIER1_LEN (TIER1_END - TIER1_START)
#define CHIP_LEN 0x80000u

typedef struct {
    char dir[512];
    uint32_t nframes;
    uint32_t *pc;
    uint8_t *settled;
    FILE *vars;
} Trace;

int trace_write_frame(FILE *txt, uint32_t frame, uint32_t pc, int settled);
void trace_chip_path(const char *dir, uint32_t frame, char *buf, size_t len);

/* Reads trace.txt and checks vars.bin holds one tier 1 slice per frame.
   Returns 0, or -1 with the reason in err. */
int trace_open(Trace *t, const char *dir, char err[REFLOG_ERR_LEN]);
void trace_close(Trace *t);
int trace_settled(const Trace *t, uint32_t frame); /* 0 past the end */
int trace_tier1(Trace *t, uint32_t frame, uint8_t out[TIER1_LEN]); /* 0, or -1 */
int trace_has_chip(const Trace *t, uint32_t frame); /* a whole CHIP_LEN dump */

/* Settled rule: the interrupted PC is inside Yield, MainLoop, RunTaskList* or
   TaskHud (whose loop is only bsr Yield / bsr HudDraw*, so it is always between
   steps; TaskHud is optional). A routine's range runs from its symbol to the
   next symbol's address. */
typedef struct {
    uint32_t lo[8], hi[8];
    int n;
} Settled;

/* Reads re/symbols.txt. Returns 0, or -1 with the reason in err. */
int settled_load(Settled *s, FILE *symbols, char err[REFLOG_ERR_LEN]);
int settled_pc(const Settled *s, uint32_t pc);

/* TaskHud's step (ADR 0012): the site of its bsr Yield ($AED0, $AED6, ...,
   $AEFE) at or before pc in TaskHud, else 0. A HUD interrupted on a bsr
   HudDraw* hasn't drawn yet, so it's still at the yield before. */
uint32_t hud_site(uint32_t pc);
/* The site of the TaskHud block parked in the task list at head in a RAM
   image (big-endian, from address 0, len bytes): hud_site of the long at its
   saved sp. 0 when no block is there. */
uint32_t hud_site_parked(const uint8_t *ram, uint32_t len, uint32_t head);
/* The reference's TaskHud site at frame, the step's target: hud_site at a
   settled frame; at an unsettled one whose pc is inside one of TaskHud's six
   draws (the VBL caught it outside its IntsOff), the yield before the draw's
   call, since the rest of the main list was idle. Between a two-player
   draw's halves ($AF88, $AFFE, $B076: player 1's IntsOn let the VBL in),
   that pc, a split site. At a settled frame outside TaskHud (in Yield or
   MainLoop) just after a split, the yield after that draw. Else 0. */
uint32_t trace_hud_site(const Trace *t, uint32_t frame);
/* Nonzero for that last case: the site is the least TaskHud got to, the
   pc (in Yield or MainLoop) doesn't say which yield it's at. */
int trace_hud_past(const Trace *t, uint32_t frame);
/* Nonzero when trace_hud_site's site at frame is only a bound from above:
   settled in Yield or MainLoop after a cycling frame, and the next frame
   caught mid-draw, so the main list got busy and TaskHud there late (master9's
   $50CE hadn't drawn the score $50CF shows). Not when the next frame settled
   at a site: the main list idle, TaskHud got there first (master8's $55CE),
   unless the next frame's HUD shows a draw this one's doesn't: TaskHud was
   short of it (master12's $294C, the score drawn only in $294D). */
int trace_hud_bound(Trace *t, uint32_t frame);
/* Nonzero for a split site: TaskHud stops there only when it's the step's
   target (HudSplit), and the step after it is busy time. */
int hud_split(uint32_t site);
/* Nonzero when the VBL at frame caught the main list short of the
   slide-in's spawn ($C05E): in PaletteSet and its ColorScale helpers
   ($BA94..$BCAD) or $C04A..$C05E; or in SpawnTask ($520A..$527D) or the
   AllocMemWait and AllocMem it calls ($4F8C..$4FF5) with no more tasks
   (TaskCount) than tasks, the port's before its spawn: an earlier spawn's
   tail (master8-2's $569D, TaskHurry's; master11's $2C83). The spawn then
   waits a frame (master7's $4C9F; no breakpoint slot left for a sync point). */
#define TASK_COUNT 0x2088Au /* TaskCount ($1402(a6)), up a spawn, down an exit. Inside tier 1. */
int trace_slide_in_late(Trace *t, uint32_t frame, uint16_t tasks);
/* The boss stage's setup, which has no sync point: nonzero when the VBL at
   frame caught the main list in MapDraw, MapDrawList or TileCopy
   ($BE8E..$BF23), or with palette in PaletteSet ($BA94..$BACB, $BC7A..$BCAD,
   not the fades between) or at the bsr QueueClearBoth after it (master14's
   $30D0), with CopperListA's queue still empty: what comes after waits a
   frame (master8's $6FD4 and $6FD9; LevelPlay's $48BA point covers MapDraw
   in a level). FadeIn's first step, after QueueClearBoth has queued its
   clear, runs the same ColorScale (master11's $78AA).
   ponytail: BlitStart, which TileCopy calls, is left out, as the ladders
   after it call it too; a VBL caught there shows up as a parity difference. */
#define COPPER_LIST_A 0x1F510u /* CopperListA ($88(a6)): +4 its queue's end. Inside tier 1. */
#define COPPER_QUEUE 0x1B0u    /* the queue's start in a copper list struct (gfx.c's too) */
#define BOSS_QUEUE_CLEAR 0x4770u /* the boss stage's bsr QueueClearBoth, after PaletteSet: BossSetupWait(1) */
int trace_boss_setup_late(Trace *t, uint32_t frame, int palette);
/* PrintCol and PrintRow ($18A4(a6), $18A6(a6)). Inside tier 1. */
#define PRINT_COL 0x20D2Cu
/* Nonzero when the VBL at frame caught BigGlyph ($C61A..$C6BD) drawing the
   glyph at col, row: the slow draw, with no yield between characters once
   PrintDelay is 0, ran into the next frame (master9's $13BA, ExtraBonus cut
   short by fire). Or caught PrintString's FireEdge ($4AE2..$4B05) before
   that glyph: a picture page's CopperWrite and cursor moves ran past the
   frame its PictureShow sync point came in (master12's $1FA). The glyph
   waits a frame. */
int trace_print_late(Trace *t, uint32_t frame, uint16_t col, uint16_t row);
/* PrintColours ($18B8(a6)) and FadeDark ($3508(a6)). Inside tier 1. */
#define PRINT_COLOURS 0x20D40u
#define FADE_DARK 0x22990u
/* A print after a ScreenClear: nonzero when the reference at frame doesn't
   hold FadeDark dark and PrintColours colours, which it sets next, yet but
   does within $40 frames. ScreenClear's blits drained late on the real
   blitter, the port's being instant (no breakpoint slot left for a sync
   point). LoadingScreen's $CEC2 with FadeDark 0 (master9's $72FB, settled
   before the print): FadeDark, $100 after the FadeOut before it, tells when
   PrintColours is still $CEC2 from the last loading screen (master12's
   $C5E, levels skipped). BossClear's $4BDA with FadeDark $100 (master14's
   $2197, in Yield before the print). */
int trace_colours_late(Trace *t, uint32_t frame, uint32_t colours, uint16_t dark);
/* Nonzero when the VBL at frame caught the main list in Unpack
   ($F170..$F2D9): a big pack takes the original frames to unpack, the port
   none, so what comes after waits (master13's $1D0: PictureLoad's FireEdge
   after the bank at sector $384, fire let go meanwhile). */
int trace_unpack_late(Trace *t, uint32_t frame);
/* Nonzero when the VBL at frame found the main list cycling: settled, in
   TaskImageSum's loop or a wait's test a pass (master13's $1BB8, past a
   load's busy work). */
int trace_cycling(Trace *t, uint32_t frame);
/* Nonzero when the VBL at frame caught SpawnTask past its IntsOn
   ($5270..$5275): the task it linked in ran in that VBL (master13's $C81,
   TaskLevelEnd's ObjectWatch). */
int trace_spawn_linked(Trace *t, uint32_t frame);
/* LastKeyCode ($76(a6)). Inside tier 1. */
#define LAST_KEY_CODE 0x1F4FEu
/* Nonzero when the reference at frame, whose logged keys end with last,
   doesn't hold last in LastKeyCode: VblHandler frame - 1 took them, the
   keyboard interrupt coming in at $BD24 (master13's $5C5: Space handled,
   LastKeyCode 0). */
int trace_keys_early(Trace *t, uint32_t frame, uint16_t last);
/* EnemiesLeft ($15D4(a6)), counted up by EnemySpawn. Inside tier 1. */
#define ENEMIES_LEFT 0x20A5Cu
/* Nonzero when the VBL at frame caught the main list between two of
   EnemiesSpawn's spawns ($5E1A..$5E3B; EnemySpawn masks the VBL) with no
   more than spawned enemies out: the next spawn waits a frame (master8's
   $18DB; no breakpoint slot left for a sync point). */
int trace_enemy_spawn_late(Trace *t, uint32_t frame, uint16_t spawned);
/* Nonzero when the VBL at frame caught LevelSetup's spawns before the
   enemies: in LevelLifts, LevelCellPairs or LevelBobbers ($5D34..$5E19), or
   in ObjectSpawn past its IntsOn ($53A0..$53AB), with no more tasks
   (TaskCount) than tasks, the port's before its next spawn. That spawn, a
   lift's, a bobber's or EnemiesSpawn's start, waits a frame (master11's
   $214B, after level 7's first lift). */
int trace_setup_spawn_late(Trace *t, uint32_t frame, uint16_t tasks);
/* The HUD's text bitmap (TextGlyph, $C4CA): 4 column blocks $700 apart,
   each 2 planes of $380. Inside tier 1. */
#define HUD_BITMAP 0x20D50u
#define HUD_BITMAP_LEN 0x1C00u
/* Nonzero when the HUD bitmap in ram (a RAM image from address 0) differs
   from the reference's tier 1 at frame; 0 when they match or the frame has
   no slice. The step picks TaskHud's rounds by it (ADR 0012). */
int trace_hud_differs(Trace *t, uint32_t frame, const uint8_t *ram);

/* Makes room in *p for item n of size sz; capacity doubles at each power of two.
   Returns 0, or -1 when out of memory. */
int reflog_grow(void *p, uint32_t n, size_t sz);

#endif
