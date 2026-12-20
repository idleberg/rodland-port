/* The launch screen (.scratch/launcher/issues/04), in Rodland's own look as
   03 prototyped it: the high-score screen's plain backdrop, 256 x 224 and
   centred, with the menu stacked in the middle at the high-score table's
   pitch. It's in the game's second font, drawn as BigGlyph draws it, in the
   table's colours: the picked line as its top entry, the others as the
   rest. All of it is read from the ADF's main image at run time (ADR 0002):
   the core hasn't booted yet.

   The arrows or a gamepad's D-pad move; Return, Space, A or Start picks;
   Escape or B goes back, which on this first step quits. The mouse points
   and clicks. Ctrl+Q quits, and F11 or Alt+Return toggles fullscreen, as in
   the game. */
#include "launcher.h"
#include "disk.h"
#include "display.h"

#include <stdlib.h>
#include <string.h>

#define MAIN_BASE 0x100u       /* frame.c's: where the main image sits in RAM */
#define FONT (0x1B04u + 0x3E0) /* gfx.c's, its second font, as TaskGameFlow sets */
#define HI_PALETTE 0x4B06u     /* HiScoreShow ($C824); ScreenFill sets its colour 15 */
#define HI_TOP 0xCEC2u         /* HiScoreText ($CAE6)'s colour patterns: its top entry, */
#define HI_REST 0xCEE2u        /* and the rest */
#define COLS 32                /* the screen's bytes a row: 256 px, a text column each */
#define ROWS 224
#define PLANE (COLS * ROWS)
#define TOP 10    /* DIWSTRT $3681: the game screen's first line, $2C being the frame's */
#define LEFT 32   /* centred: there's no HUD beside it */
#define MID_Y 112 /* the stack's middle line, on the screen's (row 14) */
#define PITCH 16  /* HiScoreText's: two rows a line */

static const struct {
    const char *text;
    int pick;
} Items[] = {{"PLAY", LAUNCH_PLAY}, {"QUIT", LAUNCH_QUIT}};
#define N_ITEMS (int)(sizeof Items / sizeof *Items)

static const uint8_t *Img; /* the main image, from MAIN_BASE */
static uint8_t Scr[4 * PLANE];

static const uint8_t *at(uint32_t addr) { return Img + addr - MAIN_BASE; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

/* Item i's top line and first column. */
static int item_y(int i) { return MID_Y - (N_ITEMS - 1) * PITCH / 2 + i * PITCH; }
static int item_col(int i) { return (COLS - (int)strlen(Items[i].text)) / 2; }

/* BigGlyph ($C61A): character c at a column and line, through a colour
   pattern (8 rows of 4 planes), with its shadow. */
static void glyph(const uint8_t *pat, uint8_t c, int col, int top)
{
    if (c < ' ' || c > ']') /* past the font */
        return;
    const uint8_t *g = at(FONT + c * 16u);
    uint8_t prev = 0xFF;
    for (int y = 0; y < 8; y++) {
        uint8_t px = g[2 * y], shadow = g[2 * y + 1] & prev;
        shadow = (uint8_t)(shadow >> 1 | shadow << 7);
        prev = px;
        for (int p = 0; p < 4; p++) {
            uint8_t *d = Scr + p * PLANE + (top + y) * COLS + col, k = pat[y * 4 + p];
            *d = (uint8_t)((((*d & shadow) ^ k) & px) ^ k);
        }
    }
}

static void print(const uint8_t *pat, int col, int top, const char *s)
{
    for (; *s; s++)
        glyph(pat, (uint8_t)*s, col++, top);
}

/* A 12-bit colour widened as display.h's are. */
static uint32_t rgb(uint16_t v) { return (v >> 8 & 15) * 0x110000u | (v >> 4 & 15) * 0x1100u | (v & 15) * 0x11u; }

/* The screen with item sel picked, through the palette into the window. */
static void show(SDL_Renderer *ren, SDL_Texture *tex, int sel)
{
    static uint32_t px[DISPLAY_W * DISPLAY_H]; /* black around the screen, as the border */
    memset(Scr, 0xFF, sizeof Scr);             /* ScreenFill: colour 15 */
    for (int i = 0; i < N_ITEMS; i++)
        print(at(i == sel ? HI_TOP : HI_REST), item_col(i), item_y(i), Items[i].text);
    for (int y = 0; y < ROWS; y++)
        for (int x = 0; x < COLS * 8; x++) {
            int c = 0;
            for (int p = 0; p < 4; p++)
                c |= (Scr[p * PLANE + y * COLS + x / 8] >> (7 - (x & 7)) & 1) << p;
            px[(TOP + y) * DISPLAY_W + LEFT + x] = rgb(be16(at(HI_PALETTE + c * 2u)));
        }
    SDL_UpdateTexture(tex, NULL, px, DISPLAY_W * 4);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderTexture(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}

/* The item under a point in render coordinates, its line's 16 px tall; -1 for none. */
static int item_at(float x, float y)
{
    if (x < LEFT) /* else -7..-1 truncate to column 0 */
        return -1;
    int col = (int)(x - LEFT) / 8;
    y -= TOP;
    for (int i = 0; i < N_ITEMS; i++)
        if (y >= item_y(i) - 4 && y < item_y(i) + 12 && col >= item_col(i) &&
            col < item_col(i) + (int)strlen(Items[i].text))
            return i;
    return -1;
}

int launcher_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex, const uint8_t *adf, size_t len)
{
    DiskPack main;
    uint8_t *img = disk_scan(adf, len, &main, 1) == 1 ? malloc(main.unpacked_size) : NULL;
    /* CoreLoadAdf has unpacked it once: only memory can run out here, and then the game is all there is */
    if (!img || disk_unpack(adf + main.offset, len - main.offset, img, main.unpacked_size) != (long)main.unpacked_size) {
        free(img);
        return LAUNCH_PLAY;
    }
    Img = img;
    int sel = 0, pick = -1, i;
    SDL_Event e;
    show(ren, tex, sel);
    /* nothing moves on its own: drawn again after each batch of events */
    while (pick < 0 && SDL_WaitEvent(&e)) {
        do {
            SDL_ConvertEventToRenderCoordinates(ren, &e);
            if (e.type == SDL_EVENT_QUIT)
                pick = LAUNCH_QUIT;
            else if (e.type == SDL_EVENT_GAMEPAD_ADDED)
                SDL_OpenGamepad(e.gdevice.which); /* the game's too: closed by SDL_Quit */
            else if (e.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode k = e.key.key;
                if (k == SDLK_Q && (e.key.mod & SDL_KMOD_CTRL))
                    pick = LAUNCH_QUIT;
                else if (k == SDLK_F11 || (k == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
                    if (!e.key.repeat)
                        SDL_SetWindowFullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN));
                } else if (k == SDLK_ESCAPE) /* back: from the first step, out */
                    pick = LAUNCH_QUIT;
                else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE)
                    pick = Items[sel].pick;
                else if (k == SDLK_UP || k == SDLK_LEFT)
                    sel = (sel + N_ITEMS - 1) % N_ITEMS;
                else if (k == SDLK_DOWN || k == SDLK_RIGHT)
                    sel = (sel + 1) % N_ITEMS;
            } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
                switch (e.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_DPAD_UP:
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: sel = (sel + N_ITEMS - 1) % N_ITEMS; break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: sel = (sel + 1) % N_ITEMS; break;
                case SDL_GAMEPAD_BUTTON_SOUTH:
                case SDL_GAMEPAD_BUTTON_START: pick = Items[sel].pick; break;
                case SDL_GAMEPAD_BUTTON_EAST: pick = LAUNCH_QUIT; break;
                }
            else if (e.type == SDL_EVENT_MOUSE_MOTION && (i = item_at(e.motion.x, e.motion.y)) >= 0)
                sel = i;
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT &&
                     (i = item_at(e.button.x, e.button.y)) >= 0)
                pick = Items[sel = i].pick;
        } while (pick < 0 && SDL_PollEvent(&e));
        if (pick < 0)
            show(ren, tex, sel);
    }
    free(img);
    Img = NULL;
    return pick < 0 ? LAUNCH_QUIT : pick;
}
