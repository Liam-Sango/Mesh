/* Native paired-timing controls with known changes in integer work. */
#include "../harness/timing.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MIN_STEPS = 100, MAX_BASE_STEPS = 4000000, WARMUPS = 3, TARGET_NS = 400000 };

static volatile uint64_t observed_state;

static uint64_t batch(size_t steps, uint64_t initial)
{
    uint64_t state = initial;
    const uint64_t begin = bench_time_ns();
    for (size_t i = 0; i < steps; ++i)
        state = (state ^ (state >> 17)) * UINT64_C(6364136223846793005) + 1;
    observed_state = state;
    const uint64_t end = bench_time_ns();
    if (end <= begin) {
        fputs("control timing: clock did not advance\n", stderr);
        exit(2);
    }
    return end - begin;
}

static uint64_t calibrated_elapsed(size_t steps)
{
    uint64_t a = batch(steps, 1);
    uint64_t b = batch(steps, 2);
    uint64_t c = batch(steps, 3);
    if (a > b) {
        const uint64_t swap = a;
        a = b;
        b = swap;
    }
    return c < a ? a : c > b ? b : c;
}

static void calibrate(void)
{
    size_t steps = 10000;
    uint64_t elapsed = calibrated_elapsed(steps);
    while (elapsed < TARGET_NS / 2 && steps <= MAX_BASE_STEPS / 2) {
        steps *= 2;
        elapsed = calibrated_elapsed(steps);
    }
    const uint64_t scaled = ((uint64_t)steps * TARGET_NS / elapsed) / MIN_STEPS * MIN_STEPS;
    if (scaled < MIN_STEPS) steps = MIN_STEPS;
    else if (scaled > MAX_BASE_STEPS) steps = MAX_BASE_STEPS;
    else steps = (size_t)scaled;
    printf("{\"base_steps\":%zu,\"target_batch_ns\":%u,\"calibrated_batch_ns\":%" PRIu64 "}\n",
           steps, (unsigned)TARGET_NS, calibrated_elapsed(steps));
}

static size_t number(const char *text, size_t max)
{
    if (!*text || strspn(text, "0123456789") != strlen(text)) return 0;
    char *end;
    const unsigned long value = strtoul(text, &end, 10);
    return *end || value > max ? 0 : (size_t)value;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--calibrate") == 0) {
        calibrate();
        return 0;
    }
    const size_t factor = argc == 3 ? number(argv[1], 150) : 0;
    const size_t base = argc == 3 ? number(argv[2], MAX_BASE_STEPS) : 0;
    if ((factor != 100 && factor != 105 && factor != 110 && factor != 115
         && factor != 120 && factor != 130 && factor != 150) ||
        base < MIN_STEPS || base % MIN_STEPS != 0) {
        fprintf(stderr, "usage: %s --calibrate | FACTOR BASE_STEPS\n", argv[0]);
        return 2;
    }
    const size_t steps = (base / 100) * factor;
    uint64_t checksum = 0;
    uint64_t elapsed[BENCH_TIMING_REPS];
    for (size_t i = 0; i < WARMUPS; ++i)
        (void)batch(steps, UINT64_C(123456789) + i);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) {
        elapsed[i] = batch(steps, UINT64_C(987654321) + i);
        checksum += observed_state;
    }
    printf("{\"factor\":%zu,\"steps\":%zu,\"warmup_batches\":%u,\"elapsed_ns\":[",
           factor, steps, (unsigned)WARMUPS);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    printf("],\"checksum\":\"%016" PRIx64 "\"}\n", checksum);
    return 0;
}
