/* The launch screen: what rodland shows before the game boots, unless
   --host, --join or --log skip it. */
#ifndef RODLAND_LAUNCHER_H
#define RODLAND_LAUNCHER_H

#include <SDL3/SDL.h>

enum { LAUNCH_QUIT, LAUNCH_PLAY };

/* Shows the launch screen in the game's window, renderer and texture
   (XRGB8888, DISPLAY_W x DISPLAY_H) until a pick: LAUNCH_PLAY, or
   LAUNCH_QUIT for QUIT, Escape, Ctrl+Q or the window closed. adf is the
   disk CoreLoadAdf took: its main image holds the font, palette and
   colours. */
int launcher_run(SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex, const uint8_t *adf, size_t len);

#endif
