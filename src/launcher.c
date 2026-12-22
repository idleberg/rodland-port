/* The launch screen (.scratch/launcher/issues/04 to 06), in Rodland's own
   look as 03 prototyped it, but on plain black: a 256 x 224 screen,
   centred, with a menu in steps stacked in the middle at the
   high-score table's pitch. It's in the game's second font, drawn as
   BigGlyph draws it, in the table's colours: the picked line as its top
   entry, the others as the rest, errors as its heading; the picked
   field's hint in the palette's white and grey. All of it is read from
   the ADF's main image at run time (ADR 0002): the core hasn't booted yet.

   The steps: PLAY, NETPLAY, OPTIONS, QUIT; after OPTIONS, which player has
   the gamepad and which the keyboard (the controls swap), and FULLSCREEN,
   the window as it is, so F11 shows there too; after NETPLAY, HOST A GAME,
   JOIN A GAME; the host's port and delay, or the host's address and port,
   then START; then waiting for the peer. START checks
   the fields, opens the connection and waits; what fails before the game
   boots comes back to the step in red, the fields as they were. There's no
   BACK: Escape or B is.

   The arrows or a gamepad's D-pad move; on the delay, the player and the
   fullscreen lines, left and right change the value, and so does picking
   it. Return, Space, A or Start picks; Escape or B goes back, which on the
   first step quits.
   The mouse points and clicks. A field takes what's typed or pasted (Cmd+V,
   Ctrl+V) as far as it can hold it, and Backspace; a paste into HOST is
   split as net_join splits an address. Ctrl+Q quits, and F11 or Alt+Return
   toggles fullscreen, as in the game. */
#include "launcher.h"
#include "disk.h"
#include "display.h"
#include "hiscores.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAIN_BASE 0x100u       /* frame.c's: where the main image sits in RAM */
#define FONT (0x1B04u + 0x3E0) /* gfx.c's, its second font, as TaskGameFlow sets */
#define HI_PALETTE 0x4B06u     /* HiScoreShow ($C824)'s */
#define HI_HEAD 0xCEA2u        /* HiScoreText ($CAE6)'s colour patterns: its heading, */
#define HI_TOP 0xCEC2u         /* its top entry, */
#define HI_REST 0xCEE2u        /* and the rest */
#define COLS 32                /* the screen's bytes a row: 256 px, a text column each */
#define ROWS 224
#define PLANE (COLS * ROWS)
#define TOP 10      /* DIWSTRT $3681: the game screen's first line, $2C being the frame's */
#define LEFT 32     /* centred: there's no HUD beside it */
#define MID_Y 112   /* the stack's middle line, on the screen's (row 14) */
#define PITCH 16    /* HiScoreText's: two rows a line */
#define HINT_Y 176  /* row 22, where the title's copyright lines stand; a long error wraps onto 24 */
#define ROOM 18     /* of the host's address shown: its end */
#define BLINK_MS 400
#define DIGITS "0123456789"
#define HOST_CHARS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-:%"

/* WAIT_HOST and WAIT_JOIN go back to the step two before them. */
enum { MAIN, OPTIONS, NETPLAY, HOST, JOIN, WAIT_HOST, WAIT_JOIN };
enum {
    A_PLAY, A_NETPLAY, A_OPTIONS, A_QUIT, A_HOST, A_JOIN, A_START, A_PORT, A_DELAY, A_ADDR, A_WAIT, A_PLAYER, A_FULL
};

/* The hints' colour pattern, on the table's diagonal but neutral: colour 13
   ($FFF) into 12 ($ABD), planes 0 to 3 a row. */
static const uint8_t Neutral[32] = {
    0xFE, 0, 0xFF, 0xFF, 0xFC, 0, 0xFF, 0xFF, 0xF8, 0, 0xFF, 0xFF, 0xF0, 0, 0xFF, 0xFF,
    0xE0, 0, 0xFF, 0xFF, 0xC0, 0, 0xFF, 0xFF, 0x80, 0, 0xFF, 0xFF, 0x00, 0, 0xFF, 0xFF,
};

typedef struct {
    int action;
    char text[COLS + 1];
    int cur; /* a field's cursor, in text; -1: not a field */
    int col; /* laid out */
} Item;

static const uint8_t *Img; /* the main image, from MAIN_BASE */
static uint8_t Scr[4 * PLANE];
static Item Items[4];
static int NItems;
static int Step, Sel[7] = {[HOST] = 2}, Done; /* the host's START first: Return hosts with the defaults */
static char Port[6] = "7777", Host[NET_ADDR_LEN - 8], Err[NET_ERR_LEN]; /* Host: room for "[]:port" */
static int Delay;                  /* Steps; 0: AUTO */
static Net *Peer;                  /* while waiting */
static const uint8_t *Sha, *Table; /* for net_host and net_join */
static int *Swap;                  /* 1: the keyboard is player 1's */
static SDL_Window *Win;            /* FULLSCREEN's: the window's state is the option */

static const uint8_t *at(uint32_t addr) { return Img + addr - MAIN_BASE; }

/* 1 if OPTIONS' line (0: player 1's, 1: player 2's) shows the keyboard. */
static int keyboard(int line) { return line ? !*Swap : *Swap; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

/* As the window is now: on macOS it switches after its animation, and the
   line follows with the event that says so. */
static int fullscreen(void) { return (SDL_GetWindowFlags(Win) & SDL_WINDOW_FULLSCREEN) != 0; }
static void toggle(void) { SDL_SetWindowFullscreen(Win, !fullscreen()); }

static void item(int action, const char *text, int cur)
{
    Item *it = &Items[NItems++];
    it->action = action, it->cur = cur;
    snprintf(it->text, sizeof it->text, "%s", text);
}

/* The step's items, one a line. A menu's lines are centred; a form's start
   at one column, so their labels line up and nothing moves as you type. */
static void items(void)
{
    char t[COLS + 1], d[8];
    NItems = 0;
    switch (Step) {
    case MAIN:
        item(A_PLAY, "PLAY", -1), item(A_NETPLAY, "NETPLAY", -1), item(A_OPTIONS, "OPTIONS", -1);
        item(A_QUIT, "QUIT", -1);
        break;
    case OPTIONS:
        for (int i = 0; i < 2; i++) {
            snprintf(t, sizeof t, "PLAYER %d   <%-8s>", i + 1, keyboard(i) ? "KEYBOARD" : "GAMEPAD");
            item(A_PLAYER, t, -1);
        }
        snprintf(t, sizeof t, "FULLSCREEN <%-8s>", fullscreen() ? "ON" : "OFF");
        item(A_FULL, t, -1);
        break;
    case NETPLAY: item(A_HOST, "HOST A GAME", -1), item(A_JOIN, "JOIN A GAME", -1); break;
    case HOST:
        snprintf(t, sizeof t, "PORT  %-6s", Port);
        item(A_PORT, t, 6 + (int)strlen(Port));
        snprintf(d, sizeof d, "%d", Delay);
        snprintf(t, sizeof t, "DELAY <%4s>", Delay ? d : "AUTO");
        item(A_DELAY, t, -1);
        item(A_START, "START", -1);
        break;
    case JOIN: {
        size_t n = strlen(Host);
        const char *shown = n > ROOM ? Host + n - ROOM : Host;
        snprintf(t, sizeof t, "HOST %-*s", ROOM + 1, shown);
        item(A_ADDR, t, 5 + (int)strlen(shown));
        snprintf(t, sizeof t, "PORT %-*s", ROOM + 1, Port);
        item(A_PORT, t, 5 + (int)strlen(Port));
        item(A_START, "START", -1);
        break;
    }
    case WAIT_HOST: item(A_WAIT, "WAITING FOR A PLAYER", -1); break;
    case WAIT_JOIN: item(A_WAIT, "CONNECTING TO THE HOST", -1); break;
    }
    int widest = 0, form = Step == HOST || Step == JOIN || Step == OPTIONS;
    for (int i = 0; i < NItems; i++)
        widest = (int)strlen(Items[i].text) > widest ? (int)strlen(Items[i].text) : widest;
    for (int i = 0; i < NItems; i++)
        Items[i].col = (COLS - (form ? widest : (int)strlen(Items[i].text))) / 2;
}

static int item_y(int i) { return MID_Y - (NItems - 1) * PITCH / 2 + i * PITCH; }
static int field(void) { return Items[Sel[Step]].cur >= 0; }

/* What the picked field holds; menu items need none. */
static const char *hint(void)
{
    static char t[COLS + 1];
    switch (Items[Sel[Step]].action) {
    case A_PORT: return Step == HOST ? "THE PORT TO WAIT ON" : "THE HOST'S PORT";
    case A_DELAY:
        if (!Delay)
            return "AUTO DELAY: PICKED FROM THE PING";
        snprintf(t, sizeof t, "INPUT DELAY: %d MS", Delay * NET_STEP_MS);
        return t;
    case A_ADDR: return "THE HOST'S NAME OR IP ADDRESS";
    case A_PLAYER: return keyboard(Sel[Step]) ? "ARROWS, SHIFT OR ALT TO FIRE" : "THE FIRST GAMEPAD";
    case A_FULL: return "F11 TOGGLES IT IN THE GAME TOO";
    default: return "";
    }
}

/* BigGlyph ($C61A): character c at a column and line, through a colour
   pattern (8 rows of 4 planes), with its shadow. */
static void glyph(const uint8_t *pat, uint8_t c, int col, int top)
{
    if (c >= 'a' && c <= 'z') /* the font's capitals */
        c &= 0x5F;
    else if (c == '[' || c == ']') /* their places in the font hold dots */
        c = c == '[' ? '(' : ')';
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

/* s's first n characters. */
static void print(const uint8_t *pat, int col, int top, const char *s, int n)
{
    for (int i = 0; i < n && s[i]; i++)
        glyph(pat, (uint8_t)s[i], col + i, top);
}

/* A hint or an error, centred on row 22; past a line, wrapped at its last
   space onto row 24, and cut there. */
static void message(const uint8_t *pat, const char *s)
{
    for (int top = HINT_Y; *s && top <= HINT_Y + PITCH; top += PITCH) {
        int n = (int)strlen(s), cut = COLS;
        while (n > COLS && cut > 0 && s[cut] != ' ')
            cut--;
        if (n > COLS)
            n = cut ? cut : COLS;
        print(pat, (COLS - n) / 2, top, s, n);
        s += n;
        s += *s == ' ';
    }
}

/* A text cursor: the cell's bottom two lines in colour c. */
static void cursor(int col, int top, int c)
{
    for (int y = 6; y < 8; y++)
        for (int p = 0; p < 4; p++)
            Scr[p * PLANE + (top + y) * COLS + col] = c >> p & 1 ? 0xFF : 0;
}

/* A 12-bit colour widened as display.h's are. */
static uint32_t rgb(uint16_t v) { return (v >> 8 & 15) * 0x110000u | (v >> 4 & 15) * 0x1100u | (v & 15) * 0x11u; }

/* The step, through the palette into the window. */
static void show(SDL_Renderer *ren, SDL_Texture *tex)
{
    static uint32_t px[DISPLAY_W * DISPLAY_H]; /* black around the screen, as the border */
    items();
    memset(Scr, 0, sizeof Scr); /* colour 0, $000: black, and the glyphs' shadow with it */
    for (int i = 0; i < NItems; i++)
        print(at(i == Sel[Step] ? HI_TOP : HI_REST), Items[i].col, item_y(i), Items[i].text, COLS);
    if (field() && SDL_GetTicks() / BLINK_MS % 2)
        cursor(Items[Sel[Step]].col + Items[Sel[Step]].cur, item_y(Sel[Step]), 8);
    message(Err[0] ? at(HI_HEAD) : Neutral, Err[0] ? Err : hint());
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
    for (int i = 0; i < NItems; i++)
        if (y >= item_y(i) - 4 && y < item_y(i) + 12 && col >= Items[i].col &&
            col < Items[i].col + (int)strlen(Items[i].text))
            return i;
    return -1;
}

static void go(int step) { Step = step, Err[0] = 0; }

/* Back to the step the wait came from, with why in red. */
static void fail(const char *why)
{
    go(Step - 2);
    snprintf(Err, sizeof Err, "%s", why);
}

static void back(void)
{
    if (Step == MAIN)
        Done = LAUNCH_QUIT;
    else if (Step >= WAIT_HOST) {
        net_close(Peer);
        Peer = NULL;
        go(Step - 2);
    } else
        go(Step <= NETPLAY ? MAIN : NETPLAY);
}

static void start(void)
{
    const char *err = Step == JOIN ? net_check_host(Host) : NULL;
    if (!err)
        err = net_check_port(Port);
    if (err)
        snprintf(Err, sizeof Err, "%s", err);
    else
        go(Step + 2);
}

/* Opens what the wait waits for, once its step is drawn: a join may look a
   name up first.
   ponytail: the lookup blocks the window; a thread if a slow DNS shows. */
static Net *open_peer(char err[NET_ERR_LEN])
{
    if (Step == WAIT_HOST)
        return net_host((uint16_t)atoi(Port), Delay ? Delay : NET_AUTO_DELAY, Sha, Table, err);
    char addr[NET_ADDR_LEN];
    snprintf(addr, sizeof addr, strchr(Host, ':') ? "[%s]:%s" : "%s:%s", Host, Port);
    return net_join(addr, Sha, err);
}

static void move(int d)
{
    if (d == -1 || d == 1) /* left, right: a value */
        switch (Items[Sel[Step]].action) {
        case A_DELAY: Delay = (Delay + d + NET_MAX_DELAY + 1) % (NET_MAX_DELAY + 1); return;
        case A_PLAYER: *Swap = !*Swap; return; /* the lines always differ: either swaps both */
        case A_FULL: toggle(); return;
        }
    Sel[Step] = (Sel[Step] + (d < 0 ? -1 : 1) + NItems) % NItems;
}

static void pick(void)
{
    switch (Items[Sel[Step]].action) {
    case A_PLAY: Done = LAUNCH_PLAY; break;
    case A_NETPLAY: go(NETPLAY); break;
    case A_OPTIONS: go(OPTIONS); break;
    case A_QUIT: Done = LAUNCH_QUIT; break;
    case A_HOST: go(HOST); break;
    case A_JOIN: go(JOIN), Sel[JOIN] = 0; break; /* from the address on */
    case A_DELAY:
    case A_PLAYER:
    case A_FULL: move(1); break;
    case A_WAIT: break;
    default: start(); break; /* START, or Return in a field */
    }
}

/* s's characters that ok has, onto f as far as they fit. */
static void put(char *f, size_t cap, const char *ok, const char *s)
{
    size_t n = strlen(f);
    for (; *s && n + 1 < cap; s++)
        if (strchr(ok, *s))
            f[n++] = *s;
    f[n] = 0;
    Err[0] = 0;
}

static void type(const char *s)
{
    if (Items[Sel[Step]].action == A_PORT)
        put(Port, sizeof Port, DIGITS, s);
    else
        put(Host, sizeof Host, HOST_CHARS, s);
}

/* One word. Into HOST it's the address, in place of what was there:
   host:port, [ipv6]:port and [ipv6] fill both fields, a bare IPv6 address
   stays whole. */
static void paste(const char *s)
{
    char w[NET_ADDR_LEN], host[NET_ADDR_LEN], port[NET_PORT_LEN];
    snprintf(w, sizeof w, "%s", s + strspn(s, " \t\r\n"));
    w[strcspn(w, " \t\r\n")] = 0;
    if (Items[Sel[Step]].action != A_ADDR)
        type(w);
    else {
        if (net_split_addr(w, host, port)) /* an unclosed [: as it comes, the brackets dropped */
            snprintf(host, sizeof host, "%s", w), port[0] = 0;
        Host[0] = 0;
        type(host);
        if (port[0])
            Port[0] = 0, put(Port, sizeof Port, DIGITS, port);
    }
}

static void erase(void)
{
    char *f = Items[Sel[Step]].action == A_PORT ? Port : Host;
    size_t n = strlen(f);
    if (n)
        f[n - 1] = 0;
    Err[0] = 0;
}

/* One event; a window exposed asks for a redraw. */
static void handle(SDL_Renderer *ren, SDL_Event *e, int *dirty)
{
    int i;
    items(); /* as the last event left them */
    SDL_ConvertEventToRenderCoordinates(ren, e);
    switch (e->type) {
    case SDL_EVENT_QUIT: Done = LAUNCH_QUIT; break;
    case SDL_EVENT_WINDOW_EXPOSED: *dirty = 1; break;
    case SDL_EVENT_GAMEPAD_ADDED: SDL_OpenGamepad(e->gdevice.which); break; /* the game's too: closed by SDL_Quit */
    case SDL_EVENT_TEXT_INPUT:
        if (field())
            type(e->text.text);
        break;
    case SDL_EVENT_KEY_DOWN: {
        SDL_Keycode k = e->key.key;
        int held = e->key.repeat; /* a held pick or back would run through the steps */
        if (k == SDLK_Q && (e->key.mod & SDL_KMOD_CTRL))
            Done = LAUNCH_QUIT;
        else if (k == SDLK_F11 || (k == SDLK_RETURN && (e->key.mod & SDL_KMOD_ALT))) {
            if (!held)
                toggle();
        } else if (k == SDLK_ESCAPE) {
            if (!held)
                back();
        } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
            if (!held)
                pick();
        } else if (k == SDLK_UP || k == SDLK_LEFT)
            move(k == SDLK_LEFT ? -1 : -2);
        else if (k == SDLK_DOWN || k == SDLK_RIGHT)
            move(k == SDLK_RIGHT ? 1 : 2);
        else if (k == SDLK_BACKSPACE && field())
            erase();
        else if (k == SDLK_V && (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && field()) {
            char *clip = SDL_GetClipboardText();
            paste(clip);
            SDL_free(clip);
        }
        break;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (e->gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: move(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: move(-2); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: move(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: move(2); break;
        case SDL_GAMEPAD_BUTTON_SOUTH:
        case SDL_GAMEPAD_BUTTON_START: pick(); break;
        case SDL_GAMEPAD_BUTTON_EAST: back(); break;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if ((i = item_at(e->motion.x, e->motion.y)) >= 0)
            Sel[Step] = i;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: /* a field is only picked: it's typed into */
        if (e->button.button == SDL_BUTTON_LEFT && (i = item_at(e->button.x, e->button.y)) >= 0 &&
            Items[Sel[Step] = i].cur < 0)
            pick();
        break;
    }
}

int launcher_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex, const uint8_t *adf, size_t len,
                 const uint8_t adf_sha256[32], Net **net, int *swap)
{
    DiskPack main;
    Swap = swap, Win = win;
    uint8_t *img = disk_scan(adf, len, &main, 1) == 1 ? malloc(main.unpacked_size) : NULL;
    *net = NULL;
    /* CoreLoadAdf has unpacked it once: only memory can run out here, and then the game is all there is */
    if (!img || disk_unpack(adf + main.offset, len - main.offset, img, main.unpacked_size) != (long)main.unpacked_size) {
        free(img);
        return LAUNCH_PLAY;
    }
    Img = img, Sha = adf_sha256, Table = adf + HISCORES_SECTOR * 512; /* the host's: the file's, loaded over it */
    Done = -1;
    SDL_Event e;
    for (int dirty = 1; Done < 0;) {
        items();
        int waiting = Step >= WAIT_HOST, was = Step;
        if (field() && !SDL_TextInputActive(win)) /* text input only while a field is picked */
            SDL_StartTextInput(win);
        else if (!field() && SDL_TextInputActive(win))
            SDL_StopTextInput(win);
        if (dirty)
            show(ren, tex);
        char err[NET_ERR_LEN];
        if (waiting && !Peer && !(Peer = open_peer(err))) {
            fail(err);
            dirty = 1;
            continue;
        }
        /* drawn again after each batch of events, and at each blink; while
           waiting, only when it changes: a present waits for vsync, and a
           PING is answered at once */
        dirty = !waiting;
        Sint32 ms = waiting ? 1 : field() ? (Sint32)(BLINK_MS - SDL_GetTicks() % BLINK_MS) : -1;
        if (SDL_WaitEventTimeout(&e, ms))
            do
                handle(ren, &e, &dirty);
            while (Done < 0 && SDL_PollEvent(&e));
        if (Done < 0 && Peer) {
            net_pump(Peer, SDL_GetTicks());
            if (net_stopped(Peer)) {
                fail(net_stopped(Peer));
                net_close(Peer);
                Peer = NULL;
            } else if (net_connected(Peer))
                Done = Step == WAIT_HOST ? LAUNCH_HOST : LAUNCH_JOIN;
        }
        dirty |= Step != was;
    }
    SDL_StopTextInput(win);
    if (Done == LAUNCH_HOST || Done == LAUNCH_JOIN)
        *net = Peer;
    else
        net_close(Peer);
    Peer = NULL;
    free(img);
    Img = NULL;
    return Done;
}
