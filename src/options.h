#ifndef OPTIONS_H
#define OPTIONS_H

/* The launch screen's OPTIONS between sessions: options.txt in the prefs
   dir, plain text, one setting a line: the controls swap, a
   player1=gamepad or player1=keyboard line, and the window, a fullscreen=0
   or fullscreen=1 line. Other lines are ignored. No SDL: stdio only. */

typedef struct {
    int swap;       /* 1: the keyboard is player 1's */
    int fullscreen; /* 1: the window opens fullscreen */
} Options;

/* path's options. A missing line, a value it doesn't know, or no file (or
   an unreadable one) gives 0 for that line: the gamepad for player 1, a
   window. */
Options options_load(const char *path);
/* o to path. 0, or -1 if it can't be written. */
int options_save(const char *path, Options o);

#endif
