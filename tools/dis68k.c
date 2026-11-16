/* dis68k <file> <load addr> <start> <end> [<pcs>]: disassembles [start, end)
   of a binary loaded at load addr (all hex), e.g. out/main.bin at 100 or a
   chip dump at 0, with the names from re/symbols.txt as labels. With a pcs
   file (oracle's), executed instructions are marked with *. Run from the
   repo root. Never shipped. */
#include "m68k.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEM 0x80000u

static uint8_t Mem[MEM], Ran[MEM];
static char *Names[MEM];

static unsigned r8(unsigned a) { return a < MEM ? Mem[a] : 0; }
unsigned int m68k_read_memory_8(unsigned int a) { return r8(a); }
unsigned int m68k_read_memory_16(unsigned int a) { return r8(a) << 8 | r8(a + 1); }
unsigned int m68k_read_memory_32(unsigned int a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { (void)a, (void)v; }
void m68k_write_memory_16(unsigned int a, unsigned int v) { (void)a, (void)v; }
void m68k_write_memory_32(unsigned int a, unsigned int v) { (void)a, (void)v; }

int main(int argc, char **argv)
{
    if (argc < 5 || argc > 6) {
        fputs("usage: dis68k <file> <load addr> <start> <end> [<pcs>]\n", stderr);
        return 2;
    }
    unsigned base = (unsigned)strtoul(argv[2], NULL, 16);
    FILE *f = fopen(argv[1], "rb");
    if (!f || base >= MEM) {
        fprintf(stderr, "dis68k: can't read %s\n", argv[1]);
        return 2;
    }
    fread(Mem + base, 1, MEM - base, f);
    fclose(f);
    char line[256], name[200];
    unsigned a;
    if ((f = fopen("re/symbols.txt", "r"))) {
        while (fgets(line, sizeof line, f))
            if (line[0] != '#' && sscanf(line, "%x %199s", &a, name) == 2 && a < MEM)
                Names[a] = strdup(name);
        fclose(f);
    }
    if (argc == 6 && (f = fopen(argv[5], "r"))) {
        while (fscanf(f, "%x", &a) == 1)
            if (a < MEM)
                Ran[a] = 1;
        fclose(f);
    }
    unsigned end = (unsigned)strtoul(argv[4], NULL, 16);
    for (a = (unsigned)strtoul(argv[3], NULL, 16); a < end && a < MEM;) {
        char text[200];
        if (Names[a])
            printf("%s:\n", Names[a]);
        unsigned n = m68k_disassemble(text, a, M68K_CPU_TYPE_68000);
        printf("%c %06X  ", Ran[a] ? '*' : ' ', a);
        for (unsigned i = 0; i < 10; i += 2)
            printf(i < n ? "%04X" : "    ", m68k_read_memory_16(a + i));
        printf("  %s\n", text);
        a += n;
    }
    return 0;
}
