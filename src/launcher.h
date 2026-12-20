/* The launch screen: what rodland shows before the game boots, unless
   --host, --join or --log skip it. */
#ifndef RODLAND_LAUNCHER_H
#define RODLAND_LAUNCHER_H

#include "net.h"

#include <SDL3/SDL.h>

enum { LAUNCH_QUIT, LAUNCH_PLAY, LAUNCH_HOST, LAUNCH_JOIN };

/* Shows the launch screen in the game's window, renderer and texture
   (XRGB8888, DISPLAY_W x DISPLAY_H) until a pick: LAUNCH_PLAY;
   LAUNCH_HOST or LAUNCH_JOIN with *net connected, its handshake done; or
   LAUNCH_QUIT for QUIT, Escape, Ctrl+Q or the window closed. adf is the
   disk CoreLoadAdf took: its main image holds the font, palette and
   colours, and its high-score sector the table a host sends (with the
   file loaded over it). adf_sha256 is the disk's as it came, for the
   handshake. */
int launcher_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex, const uint8_t *adf, size_t len,
                 const uint8_t adf_sha256[32], Net **net);

#endif
