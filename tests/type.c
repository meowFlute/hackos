/* Run a program, type on its keyboard and write the screen after each line.
 *
 *   type PROGRAM IDLE_CYCLES < keys
 *
 * A line of input is "cycles CODE..." : each key is pressed and released, then
 * the program runs until the screen has not changed for IDLE_CYCLES, or for the
 * given number of cycles if that is not 0.  Output: the 8192 words of the
 * screen, big-endian, after each line. */
#include "hack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Hack *h;

static void run(uint64_t n)
{
    HackStatus s = hack_run(h, n);
    if (s != HACK_STOP_MAX) {
        fprintf(stderr, "stopped at PC %u after %llu cycles: %s\n", h->pc, (unsigned long long)h->cycles, hack_status_str(s));
        exit(1);
    }
}

int main(int argc, char **argv)
{
    char err[600], line[8000];
    if (argc < 3) return 2;
    const uint64_t idle = strtoull(argv[2], NULL, 0);
    h = hack_new(NULL);
    if (hack_load_file(h, argv[1], err, sizeof err) < 0) { fprintf(stderr, "%s\n", err); return 2; }
    while (fgets(line, sizeof line, stdin)) {
        char *p = line;
        uint64_t cycles = strtoull(p, &p, 0);
        for (;;) {
            char *end;
            long code = strtol(p, &end, 0);
            if (end == p) break;
            p = end;
            hack_set_key(h, (uint16_t)code);
            run(200000);                /* 20 ms at 10 MHz */
            hack_set_key(h, 0);
            run(100000);
        }
        if (cycles) {
            run(cycles);
        } else {
            uint32_t seen;
            int rounds = 0;
            do { seen = h->screen_gen; run(idle); } while (h->screen_gen != seen && ++rounds < 400);
        }
        for (int i = 0; i < 8192; i++) {
            putchar(h->ram[HACK_SCREEN + i] >> 8);
            putchar(h->ram[HACK_SCREEN + i] & 0xFF);
        }
    }
    fprintf(stderr, "%llu cycles\n", (unsigned long long)h->cycles);
    return 0;
}
