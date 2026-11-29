/* Game core: translated routines, named after the originals. Register
   arguments become parameters; results that the original left in a0 or in
   the Z flag become return values. */
#ifndef RODLAND_CORE_H
#define RODLAND_CORE_H

#include "blit.h"
#include "paula.h"
#include "ram.h"
#include "reflog.h"

#include <stddef.h>

/* a5 in the original: the running task's block, or a list head while the
   scheduler itself runs. */
extern uint32_t CurrentTask;

/* Allocator, core.c. Blocks are 8-byte aligned; 0 means no memory. */
void MemInit(void);
uint32_t AllocMem(uint32_t size);
/* Called with each block AllocMem hands out, if set. Parity watches the
   track buffer with it. */
extern void (*AllocHook)(uint32_t addr, uint32_t size);
uint32_t AllocMemWait(uint32_t size);
uint32_t AllocMemClear(uint32_t size);
void FreeMem(uint32_t addr, uint32_t size);

uint32_t RandomNext(void); /* core.c */

/* Scheduler, sched.c */
typedef void (*TaskFn)(void);
void TaskListsInit(void);
void RunTaskListMain(void);
void RunTaskListVbl(void);
void Yield(void);
void WaitTicks(int16_t ticks);
void WaitFrame(void);
int WaitTicksAbortable(int16_t ticks); /* nonzero: aborted, see sched.c */
void YieldN(uint16_t n);
int FireEdge(void); /* $4AE2 */
int AnyPlayerActive(void);   /* $463A */
int AttractAbortCheck(void); /* $4632: $351C(a6) or a player in */
uint32_t SpawnTaskMain(int16_t prio, uint16_t size, TaskFn entry);
uint32_t SpawnTaskVbl(int16_t prio, uint16_t size, TaskFn entry);
uint32_t SpawnTaskVblRetry(int16_t prio, uint16_t size, TaskFn entry);
void TaskExit(void);
/* Called with the block of each task that ends, before it's freed, if set.
   The original's stack stays in the freed block and the port's doesn't;
   parity masks it (ADR 0011). */
extern void (*TaskExitHook)(uint32_t blk);
/* Called after the port copies [src, src + len) to dst where src can be such
   a stack (ObjectAlloc's spawner fields past a $116-byte block), if set:
   parity masks the copy as it masks the source. */
extern void (*ResidueCopyHook)(uint32_t dst, uint32_t src, uint32_t len);

/* Drops every coroutine and any stop, then gives each block linked into a
   task list a coroutine that starts at the resume point named by the
   original sp at its +$E. Run after RAM is loaded from a dump. */
void TasksResume(void);
/* Carries on at the return address at sp, in the old 68000 stack: looks it
   up in sched.c's ResumePoints, or stops "untranslated: resume point". */
void Resume(uint32_t sp);

/* Bumped at each task's Yield with its block and call site; MainLoop
   compares it between passes. */
extern uint64_t YieldSites;
/* TaskHud's Yield (ADR 0012): leaves YieldSites alone, since TaskHud yields
   from a new site every pass, and sets HudSite to the original's address of
   that bsr Yield. */
void YieldHud(uint32_t site);
extern uint32_t HudSite; /* hud_site (reflog.h) of where TaskHud is */
extern int HudHold;       /* set: TaskHud stays at HudSite, yielding (MainLoop) */

/* A named fatal stop. Inside a task it parks the task and the step returns
   STEP_STOPPED with the reason; outside one it calls CoreStopHook, which
   mustn't return (the executable longjmps out of CoreStep or CoreBoot), or
   with none set prints and exits, as the parity tools want. */
void CoreStop(const char *fmt, ...);
extern void (*CoreStopHook)(void);
const char *CoreStopReason(void); /* NULL until a stop */
/* "untranslated: <name> at $<addr>" */
void Untranslated(const char *name, uint32_t addr);

/* Translated tasks and routines. A ...Resume(sp) carries on at the return
   address at sp, as Resume does (see sched.c's ResumePoints). */

/* gfx.c: blits, the blit queue, copper lists, palette, text */
void BlitStart(uint32_t con, uint32_t masks, uint32_t c, uint32_t b, uint32_t a, uint32_t d, uint16_t cmod,
               uint16_t bmod, uint16_t amod, uint16_t dmod, uint16_t size);
void BlitQueueWait(void);
void ScreenClear(void);
void ScreenFill(void);                         /* $BBCA */
void BossScreenAlloc(void);                    /* $BBA0 */
void BossScreenFree(void);                     /* $BBB0 */
void GameOverScreen(void);                     /* $4D00 */
void PlayGameEnd(void);                        /* $4600: picture 5 if GameWon, then GameOverScreen */
void BossStage(void);                          /* $46D2 */
void BossClear(void);                          /* $4B3E */
void TaskFireworks(void);                      /* $9838 */
void TaskFlash(void);                          /* $BC28 */
void GameOver(void);                           /* $C93A */
void ScrollDownFrom(uint16_t n, uint32_t src); /* $C0B4 */
void LevelSlideIn(TaskFn task);                 /* $C04A, $C050 */
void TaskSlideIn(void);                         /* $C116 */
void TaskScrollIn(void);                        /* $C06E */
void PlayAreaRestore(void);                    /* $C212 */
void PaletteSet(uint32_t pal);
void CopperInit(void);                         /* $BB26 */
void TextInit(void);                           /* $C474 */
void FadeIn(void);
void TextPrint(uint32_t s);
void TextNumber(uint32_t value, uint16_t digits);
void PrintString(uint32_t s);
void PrintChar(uint8_t c);                     /* $C76C */
void PrintSpace(void);                              /* $C76A */
void PrintNumber(uint32_t value, uint16_t digits); /* $C73C */
void PaletteRefresh(void);
void FadeOut(void);
void BlitQueueAdd(uint16_t size, uint16_t mod, uint16_t off);
void SpriteDraw(uint32_t f, int16_t x, int16_t y, int16_t bottom, uint32_t list);
/* a3 (the frame's mask) and a4 (its last plane's destination) as the last
   SpriteDraw left them. Yield saves no registers, so code that uses a3 or
   a4 after a yield without reloading writes through these.
   ponytail: only SpriteDraw's are kept; another routine that sets a3 or a4
   between the draw and the yield isn't followed. */
extern uint32_t LeftA3, LeftA4;
extern uint16_t LeftD2Hi;
extern uint32_t LeftD3;
void PictureBlit(uint16_t off, uint16_t width, uint16_t height, uint16_t stride, uint32_t src, void (*then)(void));
void TextToLists(void);
void TextToScreen(void);
void CopperWrite(uint32_t at);
void CopperClear(uint32_t at);
void QueueClearBoth(void);
void TaskRender(void);
void TaskRenderResume(uint32_t sp);
void TaskCopperSwap(void);
void TaskCopperSwapResume(uint32_t sp);
void FadeInResume(uint32_t sp);

/* hud.c */
void TaskHud(void);
void TaskHudResume(uint32_t sp);

/* music.c */
void TaskMusic(void);
void AudioInit(void); /* $E80C */
uint16_t PlaySfx(uint16_t n); /* $DC38: n at the running object's x; the d0 it leaves */
void TaskMusicResume(uint32_t sp);

/* bank.c: loader and sprite banks */
uint32_t DiskRead(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest); /* 0 or an error */
/* Called with the track buffer at each DiskRead, if set. Parity masks it. */
extern void (*DiskReadHook)(uint32_t track);
void DiskReadRetry(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest);
void DiskMotorOff(void);
uint32_t PackLookup(uint16_t pack, uint16_t *sector, uint16_t *count); /* the unpacked size */
uint32_t Unpack(uint32_t src);
uint32_t PackLoad(uint16_t pack, uint32_t at, uint32_t size_at);
void BankRef(uint16_t bank);
void BankRefList(const uint16_t *banks, size_t n);
void BankUnref(uint16_t bank);
void BankFreeUnused(void);
void BankLoadPending(void);
void BankMirror(uint16_t bank);
uint32_t BankFrame(uint16_t index); /* frame (index & $1F) of bank (index >> 8), 0 if not loaded */
uint32_t FrameMirrorGet(uint32_t f);

/* level.c: a level's setup */
void LoadingScreen(void);
void TileMasksBuild(void); /* $5EBC */
uint32_t LevelRecordSet(void);
uint16_t LevelMapPack(uint16_t level, uint16_t *first);
void MapPackRequest(uint16_t pack);
void MapPackFreeStale(void);
void MapPackUnref(void); /* $5FB8 */
void MapPackLoadPending(void);
void MapDraw(void);
void LevelSetup(int sync); /* sync: LevelPlay's $48BA point, which the boss stage doesn't pass */
void LevelCellPairs(uint32_t rec); /* $5D6C: CellPairs from the record, their tiles drawn */
uint32_t BossRecordSet(void);
void FlowersAnimate(void); /* $BF24 */
void TileDraw(uint16_t col, uint16_t row, uint16_t tile, int queue); /* $BF5E */

/* object.c: objects, the VBL tasks a level spawns */
uint32_t ObjectSpawn(TaskFn entry);
uint32_t ObjectSpawnPrio(int16_t prio, TaskFn entry);
uint32_t ObjectAlloc(int16_t prio, TaskFn entry); /* $53EC */
uint32_t ObjectSpawnChild(TaskFn entry);          /* $53D2 */
int ObjectOnLift(void);                           /* $8C04, $9BC8 */
void TaskLiftPieces(void);                        /* $9BAC (level.c) */
void ObjectWatch(uint32_t word);                  /* $5100 */
int ObjectExpired(void);                          /* $50DA: the watched word moved */
int ObjectStep(void);                             /* $54BC: nonzero once expired */
int ObjectSteps(uint16_t n);                      /* $549E */
void ObjectStepUntil(void);                       /* $54B0 */
void ObjectAnim(uint32_t anim, uint16_t ticks);   /* $5618 */
void ObjectAnimStop(void);                        /* $5606 */
void ObjectVanish(void);                          /* $5CB8: drawn into the screen, then hidden */
void ObjectReappear(void);                        /* $5CD8 */
void ObjectExit(void);                            /* $5476 */
/* btst Dn at pc on a word just loaded: bits 16..31 would be the
   register's leftovers, which no map column reaches; those stop. */
int MapBit(uint16_t w, int16_t n);
/* $8C3E: bitmap a's row ORed with b's has a cell 6 pixels either side of
   the object's (x + dx, y + dy). $8C26 is LadderMap twice, $8C2E FloorMap
   twice, $8C36 FloorMap with LadderMap. */
int CellsNear(uint32_t a, uint32_t b, int16_t dx, int16_t dy);
static inline int LadderNear(int16_t dx, int16_t dy) { return CellsNear(LadderMap, LadderMap, dx, dy); }     /* $8C26 */
static inline int FloorNear(int16_t dx, int16_t dy) { return CellsNear(FloorMap, FloorMap, dx, dy); }       /* $8C2E */
static inline int FloorLadderNear(int16_t dx, int16_t dy) { return CellsNear(FloorMap, LadderMap, dx, dy); } /* $8C36 */
/* The running object's position and flags. */
static inline int16_t ObjX(void) { return (int16_t)rd16(CurrentTask + OBJ_X); }
static inline int16_t ObjY(void) { return (int16_t)rd16(CurrentTask + OBJ_Y); }
static inline void ObjFlags(uint8_t set, uint8_t clear)
{
    wr8(CurrentTask + OBJ_FLAGS, (uint8_t)((rd8(CurrentTask + OBJ_FLAGS) | set) & ~clear));
}
void TaskLoading(void);
void TaskEnemy(void);
/* $93D4 (left), $9398 (right): an enemy turns along the floor; nonzero if it did (enemy.c). */
int EnemyGoAlong(int right);
void EnemyLook(void);
/* $AC20: TaskPlayer's ladder on fire with up or down (input bits 0, 2). */
void PlayerLadderBuild(uint8_t in);
void EnemyThink(void); /* $8398: a frame of the running enemy, by its state */
uint32_t PlayerTouching(uint16_t dx, uint16_t dy); /* $8EF0: a player hit-able within dx, dy, or 0 */
uint32_t PlayerHolding(uint16_t dx, uint16_t dy); /* $8D90: a player whose rod is held within dx, dy, or 0 */
uint32_t PlayerNear(uint16_t dx, uint16_t dy);    /* $8F2E: a player in within dx, dy, or 0 */

/* bonus.c */
TaskFn BonusTask(uint32_t addr); /* the bonus at a $266C table address */
void TaskBonusPoints(void);      /* $A5AC */
void TaskLevelEnd(void);
void TaskHurry(void);
void TaskFlowersAll(void);
void TaskImageSum(void);

/* player.c */
void TaskPlayerObject(void); /* $A7E8 */
void ScorePopup(uint16_t pts);  /* $A64E */
uint8_t PlayerTerrain(uint8_t in); /* $ACB0: the joystick byte less the moves the map won't allow */

/* flow.c */
uint32_t HiScoreNew(void);        /* $C7E4: appended to the list at $34C8(a6) */
void HiScoreInit(void);           /* $C7B8 */
void Attract(void);               /* $44CA */
void HiScoreShow(void);           /* $C824 */
void RunDemo(void);               /* $4536 */
void PictureFree(void);           /* $D4AC */
void PictureScreen(uint16_t n);   /* $467E */
void LevelPictures(void);         /* $464A */
void ExtraCheck(void);            /* $49BC */
void LevelPlay(void);             /* $481E: up to InGame, then untranslated */
void GameFlowMain(void);          /* $44AE */
void TaskGameFlow(void);          /* $4412 */
void TaskCodeSum(void);
void TaskCodeSumResume(uint32_t sp);
void TaskPlayer(void);
void TaskPlayerResume(uint32_t sp);
void BlitQueueWaitResume(uint32_t sp);
void TitleScreenResume(uint32_t sp);
void TitleScreenEndResume(uint32_t sp);
void GameFlowLoadResume(uint32_t sp);
void GameFlowHiScoreResume(uint32_t sp);

/* Frame step, hardware seams and startup, frame.c */
extern Paula paula;
extern Blitter blitter;
extern uint32_t Cop1lc; /* COP1LC as last written; the display model will read it */
extern uint32_t Frame;  /* VblHandler entries so far */
/* The PCM of the frames the last CoreStep ran (paula_frame), in order: a step
   across a load or sync wait runs several. Only the first CORE_PCM_FRAMES
   are kept; PcmFrames counts them all.
   ponytail: a fixed 3.9 MB buffer, about 20 s a step; the longest load
   logged so far is 84 frames. A per-frame callback if a step ever needs
   more. */
#define CORE_PCM_FRAMES 1024
extern int16_t Pcm[CORE_PCM_FRAMES][2 * PAULA_FRAME_SAMPLES];
extern uint32_t PcmFrames;
extern int MainPasses;  /* main-list passes in the last step */

/* Checks the disk is a supported release and every runtime pack unpacks to
   its PackTable size (or 2 more). The cracktro isn't read, so any crack
   of the release loads. Keeps a pointer to adf. Returns 0, or -1
   with the reason in err. */
int CoreLoadAdf(const uint8_t *adf, size_t len, char err[REFLOG_ERR_LEN]);
/* Copies a chip dump into RAM and restarts its tasks (TasksResume), if
   given, then seeds the Copylock key. */
void CoreSeedRam(const uint8_t *chip);
/* From cleared RAM to the first VblHandler entry, as parity --boot checks:
   the main image from the ADF, Start, Copylock's effects, MainInit, then
   main-list passes until settled (TaskHud to HudTargetHook's site, if set).
   Frame stays 0. */
void CoreBoot(void);
void VarsClear(void);         /* $4B26 */
void InstallVblHandler(void); /* $BD98 */
/* NULL for no input at all; a source with no log is live (reflog.h). Either
   way loads take the nominal time and sync points don't wait. */
void CoreAttachInput(InputSource *src);

enum { STEP_SETTLED, STEP_CAPPED, STEP_STOPPED };
#define STEP_MAX_PASSES 64
/* One frame: its key events, VblHandler, then main-list passes until two in
   a row yield at the same sites. STEP_CAPPED: STEP_MAX_PASSES ran without
   settling; the core can still step. STEP_STOPPED: see CoreStopReason; the
   core can't. A DiskIo inside the passes runs more frames, so Frame can
   grow by more than 1.

   With HudTargetHook giving a site for the frame the step has reached,
   TaskHud's yields don't count and the step also runs on until TaskHud is
   there, after a full round of its draws when the step before ended settled
   (ADR 0012, MainLoop in frame.c). */
int CoreStep(void);
/* NULL, or the reference's TaskHud site at frame (0: none). */
extern uint32_t (*HudTargetHook)(uint32_t frame);
/* NULL, or nonzero when HudTargetHook's site is only a bound from above
   (trace_hud_bound): with HudLapHook saying the HUD matches at the step's
   start, TaskHud stays at its site for the step. */
extern int (*HudBoundHook)(uint32_t frame);
/* NULL, or nonzero when the HUD drawn so far differs from the reference's
   at frame. With it, a settled step to another site takes TaskHud the short
   way there, and a round more only when this says so (ADR 0012). */
extern int (*HudLapHook)(uint32_t frame);
/* NULL, or nonzero when frame's site is only the least TaskHud got to (the
   reference in Yield after a split): while HudLapHook differs there, TaskHud
   goes on a yield at a time, short of a round (ADR 0012). */
extern int (*HudPastHook)(uint32_t frame);
/* NULL, or nonzero when the reference was still short of the slide-in's
   spawn at frame's VBL, the port having tasks (trace_slide_in_late). */
extern int (*SlideInLateHook)(uint32_t frame, uint16_t tasks);
/* The main list waits out the frames SlideInLateHook gives, as at a sync
   point. */
void SlideInWait(void);
/* NULL, or nonzero when the reference was still in MapDraw (or with palette
   PaletteSet) at frame's VBL (trace_boss_setup_late). */
extern int (*BossSetupLateHook)(uint32_t frame, int palette);
/* After the boss stage's MapDraw and its PaletteSet: the main list waits out
   the frames BossSetupLateHook gives. */
void BossSetupWait(int palette);
/* NULL, or nonzero when the reference's VBL at frame caught BigGlyph
   drawing at col, row (trace_print_late). */
extern int (*PrintLateHook)(uint32_t frame, uint16_t col, uint16_t row);
/* Before PrintChar's BigGlyph: the main list waits out the frames
   PrintLateHook gives. */
void PrintLateWait(void);
/* NULL, or nonzero while the reference hadn't reached a print after a
   ScreenClear, with colours and FadeDark dark, by frame (trace_colours_late). */
extern int (*ColoursLateHook)(uint32_t frame, uint32_t colours, uint16_t dark);
/* LoadingScreen's and BossClear's main list waits out the frames
   ColoursLateHook gives. */
void ColoursWait(uint32_t colours, uint16_t dark);
/* NULL, or nonzero when the reference's VBL at frame found its main list
   cycling in a wait, done with the work a load's busy counts (trace_cycling). */
extern int (*BusyOverHook)(uint32_t frame);
/* NULL, or nonzero when the reference took frame's keys, last the last of
   them, in the VBL before (trace_keys_early). */
extern int (*KeysEarlyHook)(uint32_t frame, uint16_t last);
/* NULL, or nonzero while the reference was still in Unpack at frame's VBL
   (trace_unpack_late). */
extern int (*UnpackLateHook)(uint32_t frame);
/* After Unpack: the main list waits out the frames UnpackLateHook gives. */
void UnpackWait(void);
/* NULL, or nonzero when the reference's VBL at frame came between two of
   EnemiesSpawn's spawns with no more than spawned enemies out
   (trace_enemy_spawn_late). */
extern int (*EnemySpawnLateHook)(uint32_t frame, uint16_t spawned);
/* Before each of EnemiesSpawn's spawns: the main list waits out the frames
   EnemySpawnLateHook gives. */
void EnemySpawnWait(void);
/* NULL, or nonzero when the reference's VBL at frame came in LevelSetup's
   spawns before the enemies with no more than tasks tasks
   (trace_setup_spawn_late). */
extern int (*SetupSpawnLateHook)(uint32_t frame, uint16_t tasks);
/* Before each lift's and bobber's spawn and EnemiesSpawn: the main list
   waits out the frames SetupSpawnLateHook gives. */
void SetupSpawnWait(void);
/* NULL, or called after each frame the main list waits through (a load, a
   sync point, the waits above), from inside CoreStep: the original's display
   kept going there, so a player shows it. */
extern void (*WaitedFrameHook)(void);
/* NULL, or called before such a frame's VBL (the runner's compares). */
extern void (*WaitingFrameHook)(void);
/* Between a two-player HUD draw's halves: TaskHud yields at site (a
   hud_split one) only when the step's target is that site. */
void HudSplit(uint32_t site);
/* The last step ended settled. CoreSeedRam clears it; a runner starting
   from a settled reference frame sets it. */
extern int StepSettled;

/* $E934, replaced by a sector copy from the ADF. d0 (the drive) is cleared
   on entry and a1 (the track buffer) isn't touched. */
uint32_t DiskIo(uint16_t sector, uint16_t count, uint16_t flags, uint32_t dest);
/* NULL, or called with each write DiskIo takes (count sectors from RAM at
   src). Without it a write succeeds and goes nowhere; the ADF is never
   written. Only the playable frontend sets it. */
extern void (*DiskWriteHook)(uint16_t sector, uint16_t count, uint32_t src);

/* A sync point (reflog.h, ADR 0009): the main list reached the original's
   addr, early since the port does no CPU time, and runs VBLs up to the
   frame the log has it there. No log: no wait. Out of step: stops. */
void SyncPoint(uint32_t addr);
/* NULL, or nonzero when the reference's VBL at frame caught SpawnTask past
   its IntsOn: the task it had linked ran in that VBL (trace_spawn_linked). */
extern int (*SpawnLinkedHook)(uint32_t frame);
/* SyncPoint at addr, the return from SpawnTaskVbl(0, $116, entry), then
   that spawn; before the point's last VBL when SpawnLinkedHook says so.
   Returns the block. */
uint32_t SyncPointSpawn(uint32_t addr, TaskFn entry);
/* A log with sync lines is attached. */
int SyncLogged(void);
/* A SYNC_BACKGROUND point: nonzero once the frame logged for addr's next
   line has come (input_sync_reached). Only with SyncLogged. */
int SyncReached(uint32_t addr);

/* $EEEC: spins on DMACONR BBUSY. Blits are synchronous in the port, so the
   spin returns at once; BlitStart ($C3A4) drops its spin the same way. */
static inline void LoaderBlitWait(void) {}

/* A word write to $DFF000 + reg from translated code: blitter, COP1LC or
   Paula. Anything else stops the core. */
void CustomWrite(uint16_t reg, uint16_t value);

/* move.w #$0024,INTENA; addq.w #1,IntsOffNest ... subq.w #1,IntsOffNest;
   bne; move.w #$8020,INTENA. The INTENA writes are a no-op seam. */
static inline void IntsOff(void) { wr16(IntsOffNest, (uint16_t)(rd16(IntsOffNest) + 1)); }
static inline void IntsOn(void) { wr16(IntsOffNest, (uint16_t)(rd16(IntsOffNest) - 1)); }

#endif
