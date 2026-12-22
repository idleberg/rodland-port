#undef NDEBUG /* the checks must run in every build type */
#include "options.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void put(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    assert(f && fputs(text, f) >= 0 && fclose(f) == 0);
}

static void test_no_file_gives_the_defaults(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/none.txt", dir);
    remove(path);
    Options o = options_load(path);
    assert(o.swap == 0 && o.fullscreen == 0); /* player 1 has the gamepad, the window opens windowed */
}

static void test_the_player1_line_picks_the_device(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/options.txt", dir);
    put(path, "player1=keyboard\n");
    assert(options_load(path).swap == 1);
    put(path, "player1=gamepad\n");
    assert(options_load(path).swap == 0);
}

static void test_the_fullscreen_line_picks_the_window(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/options.txt", dir);
    put(path, "fullscreen=1\n");
    assert(options_load(path).fullscreen == 1);
    put(path, "fullscreen=0\n");
    assert(options_load(path).fullscreen == 0);
    put(path, "player1=keyboard\n"); /* a file from before the line: windowed */
    assert(options_load(path).fullscreen == 0);
}

/* Edited by hand: other lines, a Windows line end, a value it doesn't know. */
static void test_other_lines_are_ignored(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/options.txt", dir);
    put(path, "# mine\r\nfullscreen=1\r\nplayer1=keyboard\r\nmusic=off");
    Options o = options_load(path);
    assert(o.swap == 1 && o.fullscreen == 1);
    put(path, "xplayer1=keyboard\nplayer1=keyboards\nxfullscreen=1\nfullscreen=yes\n");
    o = options_load(path);
    assert(o.swap == 0 && o.fullscreen == 0);
    put(path, "");
    o = options_load(path);
    assert(o.swap == 0 && o.fullscreen == 0);
}

static void test_a_save_reads_back(const char *dir)
{
    char path[512], text[64] = {0};
    snprintf(path, sizeof path, "%s/saved.txt", dir);
    remove(path);
    assert(options_save(path, (Options){.swap = 1}) == 0);
    assert(options_load(path).swap == 1);
    FILE *f = fopen(path, "r");
    assert(f && fread(text, 1, sizeof text - 1, f) > 0 && fclose(f) == 0);
    assert(strcmp(text, "player1=keyboard\nfullscreen=0\n") == 0); /* as a hand edit would write it */
    assert(options_save(path, (Options){.fullscreen = 1}) == 0);
    Options o = options_load(path);
    assert(o.swap == 0 && o.fullscreen == 1);
    assert(options_save(path, (Options){.swap = 1, .fullscreen = 1}) == 0); /* one doesn't drop the other */
    o = options_load(path);
    assert(o.swap == 1 && o.fullscreen == 1);
}

static void test_a_failed_save_says_so(const char *dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/no such dir/options.txt", dir);
    assert(options_save(path, (Options){.swap = 1}) == -1);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    test_no_file_gives_the_defaults(dir);
    test_the_player1_line_picks_the_device(dir);
    test_the_fullscreen_line_picks_the_window(dir);
    test_other_lines_are_ignored(dir);
    test_a_save_reads_back(dir);
    test_a_failed_save_says_so(dir);
    puts("ok");
    return 0;
}
