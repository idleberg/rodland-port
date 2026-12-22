/* rodland: the playable executable, the only thing that links SDL3. Boots
   the port from the user's ADF and runs it at 50 Hz in a window, drawn
   through the display model.

   rodland [--log <input log> [--hash-at-end]] [--no-hiscores] [<adf>]
   rodland --host [<port>] [--delay <steps>] [--no-hiscores] [<adf>]
   rodland --join <address>[:<port>] [<adf>]
   rodland --join [<ipv6>]:<port> [<adf>]

   The ADF comes from the argument, else rodland.adf beside the binary (a
   bundle's Resources), else the path remembered in the prefs dir, else an
   open-file dialog. It's only ever read. Then, without --host, --join or
   --log, the launch screen (launcher.h) shows: PLAY boots the game,
   NETPLAY hosts or joins one as --host and --join do (what fails before
   boot goes back to the screen, not to a message box), and QUIT, Escape
   or closing the window ends it before boot, with no session saved.
   Without --log it plays live from boot; with it the window
   replays the log, then goes live once it runs out. --hash-at-end prints,
   on stderr, the frame and the FNV-1a of RAM where the log ran out or the
   replay stopped, to compare builds by. F11 or Alt+Enter toggles
   fullscreen, as does the launch screen's OPTIONS, and the window opens as
   the last run left it (options.txt, below); Ctrl+Q or closing the window
   quits. The sound plays on the default audio device, or not at all if none
   opens.

   Live from boot, the session is kept as an input log (reflog.h) and saved
   to the prefs dir: last-session.log on quitting, stop-<date>-<time>.log
   when the core or the display stops. A stop freezes the last whole frame
   with its reason over it. --log replays any of them.

   Live from boot, and as the netplay host, the high-score table lasts
   across sessions, as FS-UAE's .sdf overlay keeps it: the game's save of
   its sector goes to hiscores.sdf in the prefs dir, and boot reads the
   table from there if it's 512 bytes (else the disk's, with a warning for
   another size). --log replays and --no-hiscores (for test plays) neither
   read nor write it: they boot with the disk's table. The joiner boots
   with the table the host booted with, sent in the handshake, and never
   writes its own file (nor reads it, with --join).

   --host and --join play one game on two machines (net.h): the host is
   player 1, the joiner player 2, and each peer's devices all drive its own
   player. Both wait for the other before booting. The port defaults to
   7777. Without --delay the host measures the ping for 2 s and picks the
   delay; both print it. The session is saved as net-host.log or
   net-join.log, so two peers on one machine keep both. Another ADF or
   version, a peer silent for 5 s or one that quits or stops ends it: both
   stop with the reason.

   Each player's stick byte: up $01, left $02, down $04, right $08, fire $80.
   Player 1 (JoyPort1) has no keys, as on the Amiga: the first gamepad's
   D-pad, left stick and south button. Player 2 (JoyPort0) has the
   original's port-0 keys, the arrow keys with Shift, Alt or Ctrl for fire
   (not Ctrl on macOS, where Ctrl+arrows switch Spaces; not Cmd or Caps Lock),
   and the second gamepad. The launch screen's OPTIONS swaps the two sets,
   so the keyboard can play player 1; the swap is kept in options.txt in
   the prefs dir (options.h), with whether the window was fullscreen, read
   before the window is made, so it holds once a --log runs out. It's saved
   when the launch screen ends and on quitting, every run, the window's
   state as it is then. The input log holds the port bytes, whichever
   device made them. Netplay ignores the swap. The keys the game reads go
   in as raw Amiga codes, press and release, through KeyboardInt: see Keys. */
#include "core.h"
#include "display.h"
#include "hiscores.h"
#include "launcher.h"
#include "net.h"
#include "options.h"
#include "sha256.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FPS 50
#define MAX_BEHIND 5 /* frames the accumulator keeps when the host falls behind */

static SDL_Window *Window;

static void message(const char *title, const char *text)
{
    fprintf(stderr, "rodland: %s: %s\n", title, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, Window);
}

/* name in the prefs dir; NULL if there's none. */
static char *pref_file(const char *name)
{
    char *dir = SDL_GetPrefPath("rodland", "rodland");
    char *path = NULL;
    if (dir)
        SDL_asprintf(&path, "%s%s", dir, name);
    SDL_free(dir);
    return path;
}

/* The remembered ADF path, in the prefs dir. */
static char *remembered_file(void) { return pref_file("adf.txt"); }

/* o to path (options.h), with the window as it is now: the OS's own
   fullscreen control counts too. */
static void save_options(const char *path, Options o)
{
    o.fullscreen = (SDL_GetWindowFlags(Window) & SDL_WINDOW_FULLSCREEN) != 0;
    if (path && options_save(path, o))
        fprintf(stderr, "rodland: can't save the options to %s\n", path);
}

/* The table between sessions (hiscores.h): the game's writes go over the
   loaded ADF's bytes, and with HiscoresPath the table's sector on to the
   file. Both netplay peers keep the writes, so a table saved and read back
   (Del at boot) is the same on both. */
static uint8_t *LiveAdf;
static char *HiscoresPath; /* NULL: the writes stay in LiveAdf */

static void disk_written(uint16_t sector, uint16_t count, uint32_t src)
{
    char err[HISCORES_ERR_LEN];
    for (uint32_t i = 0; i < count * 512u; i++)
        LiveAdf[sector * 512u + i] = rd8(src + i);
    if (HiscoresPath && sector <= HISCORES_SECTOR && HISCORES_SECTOR < sector + count &&
        hiscores_save(HiscoresPath, LiveAdf, err))
        fprintf(stderr, "rodland: %s\n", err);
}

/* rodland.adf beside the binary: in a macOS bundle, its Resources. */
static char *bundled_file(void)
{
    const char *base = SDL_GetBasePath(); /* SDL's, cached: not freed */
    char *path = NULL;
    if (base)
        SDL_asprintf(&path, "%srodland.adf", base);
    return path;
}

/* Loads path as the core's ADF. 0, or -1 with the reason in err. The bytes
   stay allocated: the core keeps a pointer to them. */
static int load_adf(const char *path, char err[REFLOG_ERR_LEN], uint8_t **adf, size_t *len)
{
    *adf = SDL_LoadFile(path, len);
    if (!*adf) {
        snprintf(err, REFLOG_ERR_LEN, "can't read %s: %s", path, SDL_GetError());
        return -1;
    }
    if (CoreLoadAdf(*adf, *len, err)) {
        SDL_free(*adf);
        *adf = NULL;
        return -1;
    }
    return 0;
}

static char *Picked;
static int PickDone;

static void SDLCALL picked(void *userdata, const char *const *files, int filter)
{
    (void)userdata, (void)filter;
    Picked = files && files[0] ? SDL_strdup(files[0]) : NULL;
    PickDone = 1;
}

/* The open-file dialog, waited out. NULL if cancelled. */
static char *pick_adf(void)
{
    static const SDL_DialogFileFilter adf = {"Amiga disk image", "adf"};
    PickDone = 0;
    SDL_ShowOpenFileDialog(picked, NULL, Window, &adf, 1, NULL, false);
    while (!PickDone) {
        SDL_Event e;
        if (SDL_WaitEvent(&e) && e.type == SDL_EVENT_QUIT)
            return NULL; /* ponytail: the dialog may outlive this; we exit right after */
    }
    return Picked;
}

/* path made absolute, so it can be remembered; as given if that fails. */
static char *absolute(const char *path)
{
    char buf[4096];
#ifdef _WIN32
    const char *abs = _fullpath(buf, path, sizeof buf);
#else
    const char *abs = realpath(path, buf);
#endif
    return SDL_strdup(abs ? abs : path);
}

/* The ADF, by the argument, else the bundled one, else the remembered path,
   then the dialog until one loads or it's cancelled. Remembers the one that
   loaded, unless it was the bundled one: the bundle may move. */
static int find_adf(const char *arg, uint8_t **adf, size_t *len)
{
    char err[REFLOG_ERR_LEN];
    char *mem = remembered_file();
    char *path = arg ? absolute(arg) : bundled_file();
    int ok = path && load_adf(path, err, adf, len) == 0;
    int bundled = ok && !arg;
    if (!ok && arg)
        message("Can't use this disk", err);
    if (!ok && !arg) { /* silently: a bundle without one is the usual case */
        SDL_free(path);
        path = mem ? SDL_LoadFile(mem, NULL) : NULL;
        ok = path && load_adf(path, err, adf, len) == 0;
    }
    while (!ok && !arg) {
        SDL_free(path);
        if (!(path = pick_adf()))
            break;
        if (!(ok = load_adf(path, err, adf, len) == 0))
            message("Can't use this disk", err);
    }
    if (ok && mem && !bundled && !SDL_SaveFile(mem, path, strlen(path)))
        fprintf(stderr, "rodland: can't remember the ADF: %s\n", SDL_GetError());
    SDL_free(path);
    SDL_free(mem);
    return ok ? 0 : -1;
}

/* Host key to the raw Amiga code, for the keys the game reads
   (VblKeyCommands, the walk's Space at $CE70). The high-score entry takes
   only the stick: up and down pick the letter, fire takes it. */
static const struct {
    SDL_Scancode sc;
    uint8_t amiga;
} Keys[] = {
    {SDL_SCANCODE_P, 0x19},      /* pause */
    {SDL_SCANCODE_M, 0x37},      /* music on and off */
    {SDL_SCANCODE_SPACE, 0x40},  /* after the Help cheat */
    {SDL_SCANCODE_ESCAPE, 0x45}, /* quit the game */
    {SDL_SCANCODE_DELETE, 0x46},
    {SDL_SCANCODE_F1, 0x5F},     /* Help, which PC keyboards lack */
    {SDL_SCANCODE_HELP, 0x5F},
};

#define DEAD_ZONE 8000 /* of the stick's 32767 */

/* A port byte from one set of devices: set 0 is the first gamepad, player
   1's (JoyPort1); set 1 the keyboard and the second gamepad, player 2's
   (JoyPort0); swapped, the other way round. Gamepads count in the order SDL
   lists them, oldest first. */
static uint8_t read_joy(int set)
{
    const bool *k = SDL_GetKeyboardState(NULL);
    int up = 0, down = 0, left = 0, right = 0, fire = 0;
    if (set) { /* the Amiga's cursor keys and qualifiers ORed onto the stick (ReadJoysticks) */
        up = k[SDL_SCANCODE_UP], down = k[SDL_SCANCODE_DOWN], left = k[SDL_SCANCODE_LEFT],
        right = k[SDL_SCANCODE_RIGHT];
        fire = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT];
#ifndef __APPLE__
        fire |= k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL];
#endif
    }
    int n;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    SDL_Gamepad *g = ids && set < n ? SDL_GetGamepadFromID(ids[set]) : NULL;
    SDL_free(ids);
    if (g) {
        int x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
        up |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -DEAD_ZONE;
        down |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > DEAD_ZONE;
        left |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -DEAD_ZONE;
        right |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > DEAD_ZONE;
        fire |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_SOUTH);
    }
    if (up && down) /* a joystick can't: neither */
        up = down = 0;
    if (left && right)
        left = right = 0;
    return (uint8_t)(up | left << 1 | down << 2 | right << 3 | fire << 7);
}

/* A game key's press or release, queued for the next frame; others ignored. */
static void key_event(InputFrame *in, SDL_Scancode sc, int up)
{
    for (size_t i = 0; i < sizeof Keys / sizeof *Keys; i++)
        if (Keys[i].sc == sc && in->nkeys < INPUT_MAX_KEYS)
            in->keys[in->nkeys++] = (uint8_t)(Keys[i].amiga | (up ? 0x80 : 0));
}

/* A stop outside a task (CoreStopHook) lands here, out of CoreStep or CoreBoot. */
static jmp_buf Stopped;
static void stopped(void) { longjmp(Stopped, 1); }

static int step(void)
{
    if (setjmp(Stopped))
        return STEP_STOPPED;
    return CoreStep();
}

static void boot(void)
{
    if (!setjmp(Stopped))
        CoreBoot();
}

/* The core's PCM, every frame stepped, to one SDL stream; NULL plays silent. */
#define AUDIO_CAP_FRAMES 6 /* queued before the oldest are dropped */
static SDL_AudioStream *Audio;

static void open_audio(void)
{
    static const SDL_AudioSpec spec = {.format = SDL_AUDIO_S16, .channels = 2, .freq = PAULA_RATE};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        Audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!Audio || !SDL_ResumeAudioStreamDevice(Audio)) {
        fprintf(stderr, "rodland: no audio, playing silent: %s\n", SDL_GetError());
        SDL_DestroyAudioStream(Audio);
        Audio = NULL;
    }
}

/* The last step's frames, all of them: a load's frames play out while the
   host waits the load's time. If more than the cap was still queued (the
   audio clock runs slower than the host's), it's dropped so sound doesn't
   drift from the picture; an empty queue gets a silent frame of lead so the
   device doesn't run dry between steps.
   The cap and lead are checked once a step, at its first frame: a load's
   frames go in as each runs (waited_frame), so rendering them inside the
   step can't run the device dry.
   ponytail: a queue cap (a click when it trims); pace the game off the audio
   clock if drift or crackle shows up in long sessions. */
static uint32_t PcmQueued; /* of the step's frames, put already; 0 before each step */

static void queue_audio(void)
{
    static const int16_t lead[2 * PAULA_FRAME_SAMPLES];
    uint32_t frames = PcmFrames < CORE_PCM_FRAMES ? PcmFrames : CORE_PCM_FRAMES;
    if (!Audio || frames <= PcmQueued)
        return;
    if (!PcmQueued) {
        size_t queued = (size_t)SDL_GetAudioStreamQueued(Audio);
        if (queued > AUDIO_CAP_FRAMES * sizeof *Pcm)
            SDL_ClearAudioStream(Audio);
        if (queued < sizeof *Pcm || queued > AUDIO_CAP_FRAMES * sizeof *Pcm)
            SDL_PutAudioStreamData(Audio, lead, sizeof lead);
    }
    SDL_PutAudioStreamData(Audio, Pcm[PcmQueued], (int)((frames - PcmQueued) * sizeof *Pcm));
    PcmQueued = frames;
}

/* The frames a step waited through (a load, a sync point), rendered as they
   ran: the original's screen kept moving there (the EXTRA letters circle
   through picture 44's load). Shown one a period while the host waits their
   time, then the step's own.
   ponytail: a fixed cap, about 2.5 s (BSS, paged in on use); past it the
   last kept frame holds, and a frame that fails to render holds a stale one. */
#define MAX_WAITED 128
static uint32_t Waited[MAX_WAITED][DISPLAY_W * DISPLAY_H];
static int NWaited; /* all of them, kept or not: the timing counts each */

static void waited_frame(void)
{
    char err[DISPLAY_ERR_LEN];
    queue_audio(); /* before the render: the device keeps playing */
    if (NWaited < MAX_WAITED)
        DisplayRender(ram, Cop1lc, Waited[NWaited], err);
    NWaited++;
}

/* The session so far (the frames VblHandler took) to the prefs dir as name;
   prints where. */
static void save_session(InputLog *s, const char *name)
{
    char *path = pref_file(name);
    snprintf(s->rec, sizeof s->rec, "%s", name);
    if (s->nframes > Frame) /* the step's KeysIn asked for one more */
        s->nframes = Frame;
    FILE *f = path ? fopen(path, "w") : NULL;
    int bad = !f || inputlog_write(f, s);
    if ((f && fclose(f)) || bad)
        fprintf(stderr, "rodland: can't save the session log to %s\n", path ? path : name);
    else
        fprintf(stderr, "rodland: session log saved to %s\n", path);
    SDL_free(path);
}

/* stop<role>-<date>-<time>.log, so stops don't overwrite each other: role
   is "", or "-host" / "-join" for two peers stopping together. */
static void save_stop(InputLog *s, const char *role)
{
    SDL_Time t;
    SDL_DateTime d;
    char name[64];
    snprintf(name, sizeof name, "stop%s.log", role);
    if (SDL_GetCurrentTime(&t) && SDL_TimeToDateTime(t, &d, true))
        snprintf(name, sizeof name, "stop%s-%04d%02d%02d-%02d%02d%02d.log", role, d.year, d.month, d.day,
                 d.hour, d.minute, d.second);
    save_session(s, name);
}

/* Until the handshake is done: 0, or -1 if the window was closed first
   (or Ctrl+Q), or -2 if the session ended (told why). */
static int wait_for_peer(Net *net, SDL_Renderer *ren)
{
    SDL_SetWindowTitle(Window, "Rodland - waiting for peer");
    /* a present waits for vsync, and a PING is answered at once: only when the window needs it */
    for (int redraw = 1;; redraw = 0) {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT ||
                (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_Q && (e.key.mod & SDL_KMOD_CTRL)))
                return -1;
            else if (e.type == SDL_EVENT_WINDOW_EXPOSED)
                redraw = 1;
        if (redraw) {
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            SDL_RenderPresent(ren);
        }
        net_pump(net, SDL_GetTicks());
        if (net_stopped(net)) {
            message("Netplay", net_stopped(net));
            return -2;
        }
        if (net_connected(net))
            break;
        SDL_Delay(1);
    }
    SDL_SetWindowTitle(Window, "Rodland");
    return 0;
}

/* The Step's input from both peers: the host's port byte is player 1's, the
   joiner's player 2's, and the game keys are the host's then the joiner's. */
static void merge_inputs(InputFrame *live, const NetInput in[2])
{
    live->joy1 = in[0].joy, live->joy0 = in[1].joy;
    live->nkeys = 0;
    for (int p = 0; p < 2; p++)
        for (int k = 0; k < in[p].nkeys && live->nkeys < INPUT_MAX_KEYS; k++)
            live->keys[live->nkeys++] = in[p].keys[k];
}

static void print_hash(void)
{
    fprintf(stderr, "rodland: frame %X: hash %08X\n", (unsigned)Frame, (unsigned)net_fnv1a(ram, RAM_SIZE));
}

static int is_number(const char *s) { return *s && strspn(s, "0123456789") == strlen(s); }

/* The stop reason over the frozen frame, wrapped to the screen's width. */
static void draw_stop(SDL_Renderer *ren, const char *reason)
{
    const int cols = DISPLAY_W / SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE - 2;
    int n = (int)strlen(reason), lines = (n + cols - 1) / cols + 2;
    SDL_FRect box = {0, 8, DISPLAY_W, (float)(lines * 10 + 6)};
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderFillRect(ren, &box);
    SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
    SDL_RenderDebugText(ren, 8, 12, "Stopped:");
    char line[DISPLAY_W / SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE];
    for (int i = 0, y = 32; i < n; i += cols, y += 10) {
        snprintf(line, sizeof line, "%.*s", cols, reason + i);
        SDL_RenderDebugText(ren, 8, (float)y, line);
    }
}

static int read_log(const char *path, const uint8_t *adf, size_t len, InputLog *log)
{
    char err[REFLOG_ERR_LEN];
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, sizeof err, "can't open %s", path);
        message("Input log", err);
        return -1;
    }
    int rc = inputlog_read(f, log, err);
    fclose(f);
    if (rc || inputlog_check_adf(log, adf, len, err)) {
        message("Input log", err);
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *adf_arg = NULL, *log_path = NULL, *join = NULL;
    int host = 0, delay = -1, bad = 0, hash_at_end = 0; /* -1: not given */
    int no_hiscores = 0;
    long port = NET_PORT;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--log") == 0 && i + 1 < argc)
            log_path = argv[++i];
        else if (strcmp(argv[i], "--hash-at-end") == 0)
            hash_at_end = 1;
        else if (strcmp(argv[i], "--no-hiscores") == 0)
            no_hiscores = 1;
        else if (strcmp(argv[i], "--host") == 0) {
            host = 1;
            if (i + 1 < argc && is_number(argv[i + 1]))
                port = strtol(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--delay") == 0 && i + 1 < argc && is_number(argv[i + 1]))
            delay = (int)strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--join") == 0 && i + 1 < argc)
            join = argv[++i];
        else if (argv[i][0] != '-' && !adf_arg)
            adf_arg = argv[i];
        else
            bad = 1;
    }
    if (bad || (host && join) || (delay >= 0 && !host) || (hash_at_end && !log_path) || port < 1 ||
        port > 65535) {
        fputs("usage: rodland [--log <input log> [--hash-at-end]] [--no-hiscores] [<adf>]\n"
              "       rodland --host [<port>] [--delay <steps>] [--no-hiscores] [<adf>]\n"
              "       rodland --join <address>[:<port>] [<adf>]\n"
              "       rodland --join [<ipv6>]:<port> [<adf>]\n",
              stderr);
        return 2;
    }
    if (log_path && (host || join)) {
        fputs("rodland: --log can't be used with --host or --join\n", stderr);
        return 2;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "rodland: %s\n", SDL_GetError());
        return 1;
    }
    char *options = pref_file("options.txt");
    Options opts = options ? options_load(options) : (Options){0};
    SDL_Renderer *ren;
    /* high pixel density: the integer scale is in real pixels, so the OS
       doesn't resample it */
    if (!SDL_CreateWindowAndRenderer("Rodland", DISPLAY_W * 3, DISPLAY_H * 3,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN,
                                     &Window, &ren)) {
        fprintf(stderr, "rodland: %s\n", SDL_GetError());
        return 1;
    }
    /* fullscreen as the last run left it (desktop fullscreen, as F11's),
       applied as it's shown: SDL_WINDOW_FULLSCREEN at creation makes the
       window the display's size, and leaving fullscreen went back to that,
       not to 3x */
    SDL_SetWindowFullscreen(Window, opts.fullscreen);
    SDL_ShowWindow(Window);
    SDL_SetWindowMinimumSize(Window, DISPLAY_W, DISPLAY_H); /* below 1x the scale goes fractional */
    SDL_SetRenderVSync(ren, 1);
    SDL_SetRenderLogicalPresentation(ren, DISPLAY_W, DISPLAY_H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    SDL_Texture *tex =
        SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, DISPLAY_W, DISPLAY_H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

    uint8_t *adf;
    size_t len;
    InputLog log;
    int has_log = log_path != NULL, joiner = join != NULL;
    if (find_adf(adf_arg, &adf, &len) || (has_log && read_log(log_path, adf, len, &log)))
        return 1;
    uint8_t sum[32];
    sha256(adf, len, sum);
    /* after the hash: the log and HELLO name the disk as it came. Before
       the launch screen, whose host sends the table: a joiner picked there
       boots with the host's (READY) all the same, and never writes the
       file. A replay boots with the disk's table.
       ponytail: a replay of a session that booted from another table (the
       file, the host's) can drift at a game over; store the sector in the
       log if it matters */
    if (!has_log && !joiner && !no_hiscores && (HiscoresPath = pref_file("hiscores.sdf"))) {
        char herr[HISCORES_ERR_LEN];
        if (hiscores_load(HiscoresPath, adf, herr) < 0)
            fprintf(stderr, "rodland: %s\n", herr);
    }
    Net *net = NULL; /* from the launch screen: connected */
    if (!has_log && !host && !joiner) {
        int pick = launcher_run(Window, ren, tex, adf, len, sum, &net, &opts.swap);
        save_options(options, opts);
        if (pick == LAUNCH_QUIT) {
            SDL_Quit(); /* before boot: no session to save */
            return 0;
        }
        host = pick == LAUNCH_HOST, joiner = pick == LAUNCH_JOIN;
        if (joiner) {
            SDL_free(HiscoresPath);
            HiscoresPath = NULL;
        }
    }

    static uint32_t pixels[DISPLAY_W * DISPLAY_H];
    SDL_UpdateTexture(tex, NULL, pixels, DISPLAY_W * 4); /* black, if boot stops */
    char err[DISPLAY_ERR_LEN];
    /* live from boot: the session is kept, to replay with --log */
    InputLog session = {.fsuae = INPUTLOG_PORT_SESSION};
    for (int i = 0; i < 32; i++)
        snprintf(session.adf_sha256 + 2 * i, 3, "%02x", sum[i]);
    LiveAdf = adf;
    if (HiscoresPath || host || joiner) /* netplay: both peers, file or not */
        DiskWriteHook = disk_written;
    uint8_t *table = adf + HISCORES_SECTOR * 512;
    InputSource src = {.log = has_log ? &log : NULL, .session = has_log ? NULL : &session};
    if ((host || joiner) && !net) { /* the flags: what fails is a message box, as before the launch screen */
        char nerr[NET_ERR_LEN];
        if (!(net = host ? net_host((uint16_t)port, delay < 0 ? NET_AUTO_DELAY : delay, sum, table, nerr)
                         : net_join(join, sum, nerr))) {
            message("Netplay", nerr);
            return 1;
        }
        int waited = wait_for_peer(net, ren);
        if (waited) {
            save_options(options, opts);
            net_close(net);
            SDL_Quit();
            return waited == -2;
        }
    }
    if (net) {
#ifdef __APPLE__
        if (net_iface_up("awdl0"))
            fprintf(stderr, "rodland: netplay: AWDL (AirDrop/Handoff) is on: on Wi-Fi it adds lag spikes, "
                            "see \"Wi-Fi between Macs\" in KNOWN_ISSUES.md\n");
#endif
        if (joiner) /* lockstep: both peers boot with the same RAM */
            memcpy(table, net_hiscores(net), HISCORES_LEN);
        uint32_t median, p95;
        int d = net_delay(net);
        if (net_ping(net, &median, &p95))
            fprintf(stderr, "rodland: netplay: ping %u ms (95%%: %u ms), delay %d Steps (%d ms)\n",
                    (unsigned)median, (unsigned)p95, d, d * NET_STEP_MS);
        else
            fprintf(stderr, "rodland: netplay: delay %d Steps (%d ms)\n", d, d * NET_STEP_MS);
    }
    const char *role = host ? "-host" : joiner ? "-join" : "";
    InputFrame keys = {0}; /* netplay: this peer's keys, until queued for a Step */
    uint32_t steps = 0;    /* CoreStep calls: netplay's clock */
    const char *stop = NULL; /* why it froze */
    CoreStopHook = stopped;
    CoreSeedRam(NULL);
    open_audio();
    boot();
    if (!(stop = CoreStopReason()))
        queue_audio();
    CoreAttachInput(&src);
    WaitedFrameHook = waited_frame;

    const int64_t period = (int64_t)(SDL_GetPerformanceFrequency() / FPS);
    int64_t acc = 0;
    uint64_t last = SDL_GetPerformanceCounter();
    /* stepped: draw boot's frame first, once it has a copper list (it may
       not: the first step sets one, and the screen stays black until then) */
    int running = 1, stepped = Cop1lc != 0, reported = 0;
    int shown = -1; /* of the step's waited frames, then its own (NWaited) */
    uint64_t stall_at = 0, stall_ms = 0, stall_max = 0; /* netplay: time spent waiting for the peer */
    unsigned stalls = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT)
                running = 0;
            else if (e.type == SDL_EVENT_GAMEPAD_ADDED)
                SDL_OpenGamepad(e.gdevice.which); /* closed by SDL_Quit */
            else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                if (e.key.key == SDLK_Q && (e.key.mod & SDL_KMOD_CTRL))
                    running = 0;
                else if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))
                    SDL_SetWindowFullscreen(Window, !(SDL_GetWindowFlags(Window) & SDL_WINDOW_FULLSCREEN));
                else
                    key_event(net ? &keys : &src.live, e.key.scancode, 0);
            } else if (e.type == SDL_EVENT_KEY_UP)
                key_event(net ? &keys : &src.live, e.key.scancode, 1);
        }

        uint64_t now = SDL_GetPerformanceCounter();
        acc += (int64_t)(now - last);
        last = now;
        if (acc > MAX_BEHIND * period) /* the game slows rather than spiral */
            acc = MAX_BEHIND * period;
        int waiting = 0; /* netplay: the peer's input for this Step isn't in yet */
        if (net) {
            static char desync_stop[32];
            uint32_t desync_frame;
            net_pump(net, SDL_GetTicks());
            if (!stop && net_desync(net, &desync_frame)) { /* the two peers' stop logs part by then: diff them */
                snprintf(desync_stop, sizeof desync_stop, "desync at frame %X", (unsigned)desync_frame);
                stop = desync_stop;
            }
            if (!stop)
                stop = net_stopped(net);
        }
        while (!stop && acc >= period) {
            if (src.log && Frame >= log.nframes) { /* the log ran out: live from here */
                if (hash_at_end)
                    print_hash();
                src.log = NULL;
            }
            if (net) {
                NetInput mine = {.joy = (uint8_t)(read_joy(0) | read_joy(1)), .nkeys = keys.nkeys}, in[2];
                memcpy(mine.keys, keys.keys, sizeof mine.keys);
                if (net_local(net, steps, &mine))
                    keys.nkeys = 0;
                net_pump(net, SDL_GetTicks());
                if (!(waiting = !net_inputs(net, steps, in)))
                    merge_inputs(&src.live, in);
                else
                    break; /* stepping stalls; events and drawing go on */
            } else
                src.live.joy1 = read_joy(opts.swap), src.live.joy0 = read_joy(!opts.swap);
            src.live_frame = Frame; /* the frame whose VblHandler comes next */
            uint32_t at = Frame;
            NWaited = 0;
            PcmQueued = 0;
            if (step() == STEP_STOPPED) {
                stop = CoreStopReason();
                break;
            }
            steps++;
            if (net && steps % NET_HASH_EVERY == 0)
                net_hash(net, steps, Frame, ram, RAM_SIZE);
            /* a load ran Frame - at frames inside the step: it takes their time, no catch-up */
            acc -= (int64_t)(Frame - at) * period;
            queue_audio();
            src.live.nkeys = 0; /* delivered */
            stepped = 1;
        }
        if (waiting && !stall_at)
            stall_at = SDL_GetTicks(), stalls++;
        else if (!waiting && stall_at) {
            uint64_t d = SDL_GetTicks() - stall_at;
            stall_ms += d, stall_max = d > stall_max ? d : stall_max, stall_at = 0;
        }
        if (stepped && !stop) { /* only the newest frame is shown; stopped, the last whole one stays */
            static char display_stop[DISPLAY_ERR_LEN + 16];
            if (DisplayRender(ram, Cop1lc, pixels, err)) {
                snprintf(display_stop, sizeof display_stop, "display: %s", err);
                stop = display_stop;
            }
            shown = -1;
        }
        if (!stop) { /* while acc owes periods, a waited frame is due */
            int64_t lag = acc < 0 ? (-acc + period - 1) / period : 0;
            int show = lag < NWaited ? NWaited - (int)lag : 0;
            if (show < NWaited && show >= MAX_WAITED)
                show = MAX_WAITED - 1;
            if (show != shown)
                SDL_UpdateTexture(tex, NULL, show < NWaited ? Waited[show] : pixels, DISPLAY_W * 4);
            shown = show;
        }
        if (stop && !reported) {
            reported = 1;
            if (Audio) /* the freeze is silent */
                SDL_ClearAudioStream(Audio);
            if (net) /* the game can't go on: the peer stops too, not stalls */
                net_bye(net);
            fprintf(stderr, "rodland: frame %X: %s\n", (unsigned)Frame, stop);
            if (hash_at_end && src.log) /* stopped before the log ran out */
                print_hash();
            if (src.session)
                save_stop(&session, role);
            src.session = NULL; /* saved; quitting doesn't save it again */
        }
        stepped = 0;

        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        if (stop)
            draw_stop(ren, stop);
        SDL_RenderPresent(ren);
        if (acc < period || waiting) /* no vsync, or a fast host: don't spin */
            SDL_Delay(1);
    }
    if (src.session) { /* live from boot and no stop: kept until the next session */
        char name[32] = "last-session.log";
        if (net)
            snprintf(name, sizeof name, "net%s.log", role);
        save_session(&session, name);
    }
    if (net)
        fprintf(stderr, "rodland: netplay: %u Steps, %u stalls, %llu ms stalled, longest %llu ms\n",
                (unsigned)steps, stalls, (unsigned long long)stall_ms, (unsigned long long)stall_max);
    save_options(options, opts);
    SDL_free(options);
    net_close(net);
    SDL_Quit();
    return 0;
}
