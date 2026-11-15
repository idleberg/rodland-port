/* rodland: the playable executable, the only thing that links SDL3. Boots
   the port from the user's ADF and runs it at 50 Hz in a window, drawn
   through the display model.

   rodland [--log <input log>] [<adf>]

   The ADF comes from the argument, else the path remembered in the prefs
   dir, else an open-file dialog. It's only ever read. Without --log it plays
   live from boot; with it the window replays the log, then goes live once
   it runs out. F11 or Alt+Enter toggles fullscreen; Ctrl+Q or closing the
   window quits.

   Player 1 (JoyPort1: up $01, left $02, down $04, right $08, fire $80):
   the arrow keys, Right Ctrl or Left Alt for fire, or any gamepad's D-pad,
   left stick and south button. The keys the game reads go in as raw Amiga
   codes, press and release, through KeyboardInt: see Keys. */
#include "core.h"
#include "display.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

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

/* The remembered ADF path, in the prefs dir. */
static char *remembered_file(void)
{
    char *dir = SDL_GetPrefPath("rodland", "rodland");
    char *path = NULL;
    if (dir)
        SDL_asprintf(&path, "%sadf.txt", dir);
    SDL_free(dir);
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

/* The ADF, by the argument, else the remembered path, then the dialog until
   one loads or it's cancelled. Remembers the one that loaded. */
static int find_adf(const char *arg, uint8_t **adf, size_t *len)
{
    char err[REFLOG_ERR_LEN];
    char *mem = remembered_file();
    char *path = arg ? absolute(arg) : mem ? SDL_LoadFile(mem, NULL) : NULL;
    int ok = path && load_adf(path, err, adf, len) == 0;
    if (!ok && arg)
        message("Can't use this disk", err);
    while (!ok && !arg) {
        SDL_free(path);
        if (!(path = pick_adf()))
            break;
        if (!(ok = load_adf(path, err, adf, len) == 0))
            message("Can't use this disk", err);
    }
    if (ok && mem && !SDL_SaveFile(mem, path, strlen(path)))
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

/* The JoyPort1 byte from the keyboard and every open gamepad. */
static uint8_t read_joy(void)
{
    const bool *k = SDL_GetKeyboardState(NULL);
    int up = k[SDL_SCANCODE_UP], down = k[SDL_SCANCODE_DOWN], left = k[SDL_SCANCODE_LEFT],
        right = k[SDL_SCANCODE_RIGHT], fire = k[SDL_SCANCODE_RCTRL] || k[SDL_SCANCODE_LALT];
    int n;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) {
        SDL_Gamepad *g = SDL_GetGamepadFromID(ids[i]);
        if (!g)
            continue;
        int x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
        up |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -DEAD_ZONE;
        down |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > DEAD_ZONE;
        left |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -DEAD_ZONE;
        right |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > DEAD_ZONE;
        fire |= SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_SOUTH);
    }
    SDL_free(ids);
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
    const char *adf_arg = NULL, *log_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--log") == 0 && i + 1 < argc)
            log_path = argv[++i];
        else if (argv[i][0] != '-' && !adf_arg)
            adf_arg = argv[i];
        else {
            fputs("usage: rodland [--log <input log>] [<adf>]\n", stderr);
            return 2;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "rodland: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Renderer *ren;
    /* high pixel density: the integer scale is in real pixels, so the OS doesn't resample it */
    if (!SDL_CreateWindowAndRenderer("Rodland", DISPLAY_W * 3, DISPLAY_H * 3,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &Window, &ren)) {
        fprintf(stderr, "rodland: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(Window, DISPLAY_W, DISPLAY_H); /* below 1x the scale goes fractional */
    SDL_SetRenderVSync(ren, 1);
    SDL_SetRenderLogicalPresentation(ren, DISPLAY_W, DISPLAY_H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    SDL_Texture *tex =
        SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, DISPLAY_W, DISPLAY_H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

    uint8_t *adf;
    size_t len;
    InputLog log;
    int has_log = log_path != NULL;
    if (find_adf(adf_arg, &adf, &len) || (has_log && read_log(log_path, adf, len, &log)))
        return 1;

    static uint32_t pixels[DISPLAY_W * DISPLAY_H];
    char err[DISPLAY_ERR_LEN];
    InputSource src = {.log = has_log ? &log : NULL}; /* no log: live */
    CoreSeedRam(NULL);
    CoreBoot(); /* ponytail: a stop here exits from CoreStop (sched.c), until ticket 05's hook */
    CoreAttachInput(&src);

    const int64_t period = (int64_t)(SDL_GetPerformanceFrequency() / FPS);
    int64_t acc = 0;
    uint64_t last = SDL_GetPerformanceCounter();
    int running = 1, frozen = 0, stepped = 1; /* stepped: draw boot's frame first */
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
                    key_event(&src.live, e.key.scancode, 0);
            } else if (e.type == SDL_EVENT_KEY_UP)
                key_event(&src.live, e.key.scancode, 1);
        }

        uint64_t now = SDL_GetPerformanceCounter();
        acc += (int64_t)(now - last);
        last = now;
        if (acc > MAX_BEHIND * period) /* the game slows rather than spiral */
            acc = MAX_BEHIND * period;
        while (!frozen && acc >= period) {
            if (src.log && Frame >= log.nframes) /* the log ran out: live from here */
                src.log = NULL;
            src.live.joy1 = read_joy();
            src.live_frame = Frame; /* the frame whose VblHandler comes next */
            uint32_t at = Frame;
            if (CoreStep() == STEP_STOPPED) {
                fprintf(stderr, "rodland: frame %X: %s\n", (unsigned)at, CoreStopReason());
                frozen = 1;
                break;
            }
            /* a load ran Frame - at frames inside the step: it takes their time, no catch-up */
            acc -= (int64_t)(Frame - at) * period;
            src.live.nkeys = 0; /* delivered */
            stepped = 1;
        }
        if (stepped) { /* only the newest frame is shown; frozen, nothing steps again */
            if (DisplayRender(ram, Cop1lc, pixels, err)) {
                fprintf(stderr, "rodland: frame %X: display: %s\n", (unsigned)Frame, err);
                frozen = 1; /* keep the last whole frame */
            } else {
                SDL_UpdateTexture(tex, NULL, pixels, DISPLAY_W * 4);
            }
        }
        stepped = 0;

        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        if (acc < period) /* no vsync, or a fast host: don't spin */
            SDL_Delay(1);
    }
    SDL_Quit();
    return 0;
}
