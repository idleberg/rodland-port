#include "diff.h"
#include "parity.h"

#include <stdlib.h>
#include <string.h>

uint8_t orig_ram[RAM_SIZE] = {0};
Paula orig_paula;

#define SENTINEL 0xF00000u /* unmapped; run_until stops before fetching it */
#define MAX_STEPS 10000000L
#define CUSTOM 0xDFF000u
#define DMACONR 0x002u

static void Bad(const char *op, unsigned addr)
{
    fprintf(stderr, "musashi: unexpected %s $%06X at pc $%X\n", op, addr, orig_reg(M68K_REG_PPC));
    exit(1);
}

static unsigned Read(unsigned a, unsigned n, const char *op)
{
    unsigned v = 0;
    if (a + n <= RAM_SIZE) {
        for (unsigned i = 0; i < n; i++)
            v = v << 8 | orig_ram[a + i];
        return v;
    }
    if (n <= 2 && (a & ~1u) == CUSTOM + DMACONR)
        return 0; /* BBUSY clear: blits are synchronous in the port */
    Bad(op, a);
    return 0;
}

static void Write(unsigned a, unsigned v, unsigned n, const char *op)
{
    if (a + n <= RAM_SIZE) {
        for (unsigned i = n; i--; v >>= 8)
            orig_ram[a + i] = (uint8_t)v;
        return;
    }
    if (n == 1 || (a & 0xFFF000u) != CUSTOM)
        Bad(op, a);
    for (unsigned i = 0; i < n; i += 2) /* a long is two words, high first */
        if (!paula_write(&orig_paula, (uint16_t)(a + i - CUSTOM), (uint16_t)(v >> (8 * (n - 2 - i)))))
            Bad(op, a + i);
}

unsigned int m68k_read_memory_8(unsigned int a) { return Read(a, 1, "read.b"); }
unsigned int m68k_read_memory_16(unsigned int a) { return Read(a, 2, "read.w"); }
unsigned int m68k_read_memory_32(unsigned int a) { return Read(a, 4, "read.l"); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { Write(a, v, 1, "write.b"); }
void m68k_write_memory_16(unsigned int a, unsigned int v) { Write(a, v, 2, "write.w"); }
void m68k_write_memory_32(unsigned int a, unsigned int v) { Write(a, v, 4, "write.l"); }

int diff_load(const char *path, uint32_t addr)
{
    static int inited;
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    memset(ram, 0, RAM_SIZE);
    fread(ram + addr, 1, RAM_SIZE - addr, f);
    int bad = ferror(f);
    fclose(f);
    if (bad)
        return -1;
    diff_sync();
    paula_free(&paula);
    paula_free(&orig_paula);
    paula = orig_paula = (Paula){0};
    if (!inited) {
        m68k_init();
        m68k_set_cpu_type(M68K_CPU_TYPE_68000);
        inited = 1;
    }
    m68k_pulse_reset();
    m68k_set_reg(M68K_REG_A6, Vars);
    m68k_set_reg(M68K_REG_A7, SUPER_SP_TOP);
    return 0;
}

void diff_sync(void) { memcpy(orig_ram, ram, RAM_SIZE); }

static void run_until(uint32_t stop)
{
    for (long n = 0; orig_reg(M68K_REG_PC) != stop; n++) {
        if (n == MAX_STEPS) {
            fprintf(stderr, "musashi: no stop at $%X after %ld instructions, pc $%X\n", (unsigned)stop, n,
                    orig_reg(M68K_REG_PC));
            exit(1);
        }
        m68k_execute(1); /* any count below an instruction's cycles runs exactly one */
    }
}

void orig_call(uint32_t entry)
{
    uint32_t sp = orig_reg(M68K_REG_A7) - 4;
    m68k_write_memory_32(sp, SENTINEL);
    m68k_set_reg(M68K_REG_A7, sp);
    m68k_set_reg(M68K_REG_PC, entry);
    run_until(SENTINEL);
}

void orig_run_task(void)
{
    if (orig_reg(M68K_REG_PC) == ORIG_YIELD) { /* rts as Yield's switch back would */
        uint32_t sp = orig_reg(M68K_REG_A7);
        m68k_set_reg(M68K_REG_PC, m68k_read_memory_32(sp));
        m68k_set_reg(M68K_REG_A7, sp + 4);
    }
    run_until(ORIG_YIELD);
}

static void PrintWrite(FILE *out, const PaulaWrite *w)
{
    if (w)
        fprintf(out, "$%03X=$%04X", w->reg, w->value);
    else
        fputs("none", out);
}

uint32_t diff_compare(FILE *out)
{
    static Symbols syms;
    static uint8_t mask[RAM_SIZE];
    if (!syms.n) {
        char err[REFLOG_ERR_LEN];
        FILE *f = fopen("re/symbols.txt", "r");
        if (!f || symbols_load(&syms, f, err) != 0) {
            fprintf(stderr, "diff: can't load re/symbols.txt\n");
            exit(1);
        }
        fclose(f);
    }
    parity_mask(ram, 0, 0, mask);
    uint32_t n = parity_diff(out, &syms, ram, orig_ram, 0, RAM_SIZE, mask);

    size_t len = paula.log_len > orig_paula.log_len ? paula.log_len : orig_paula.log_len;
    for (size_t i = 0; i < len; i++) {
        const PaulaWrite *e = i < orig_paula.log_len ? &orig_paula.log[i] : NULL;
        const PaulaWrite *a = i < paula.log_len ? &paula.log[i] : NULL;
        if (e && a && e->reg == a->reg && e->value == a->value)
            continue;
        if (out) {
            fprintf(out, "Paula write %zu: expected ", i);
            PrintWrite(out, e);
            fputs(" actual ", out);
            PrintWrite(out, a);
            fputc('\n', out);
        }
        n++;
    }
    return n;
}
