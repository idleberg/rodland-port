#include "options.h"

#include <stdio.h>
#include <string.h>

Options options_load(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[64];
    Options o = {0};
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0; /* "\r": a hand edit on Windows */
        if (strncmp(line, "player1=", 8) == 0)
            o.swap = strcmp(line + 8, "keyboard") == 0;
        else if (strncmp(line, "fullscreen=", 11) == 0)
            o.fullscreen = strcmp(line + 11, "1") == 0;
    }
    if (f)
        fclose(f);
    return o;
}

int options_save(const char *path, Options o)
{
    FILE *f = fopen(path, "w");
    int bad = !f || fprintf(f, "player1=%s\nfullscreen=%d\n", o.swap ? "keyboard" : "gamepad", !!o.fullscreen) < 0;
    return (f && fclose(f)) || bad ? -1 : 0;
}
