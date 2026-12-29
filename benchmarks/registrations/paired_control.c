/* Process-local paired timing controls for Linux registration benchmarks. */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static _Noreturn void fail(const char *message)
{
    fprintf(stderr, "paired control: %s\n", message);
    exit(2);
}

/* Use the same copy kernel with a working set that remains warm across arms. */
#define WORKLOAD_MEMORY_BYTES (2 * 1024 * 1024)
#include "workload_kernels.h"

enum { BATCHES = 3, WARMUPS = 3, MAX_PAIRS = 256, UNIT_INCREMENT = 20, MAX_UNITS = 1000000 };

static const char *const names[] = {"arithmetic", "memory", "allocation", "symbolic", "numerical"};
static const unsigned factors[] = {100, 105, 110, 115, 120, 130, 150};
enum { FACTORS = sizeof factors / sizeof *factors };

struct sample {
    uint64_t start, end, checksum;
    unsigned units;
};

struct calibration {
    struct sample samples[BATCHES];
    uint64_t elapsed;
    unsigned units;
};

struct fixture {
    unsigned factor, units;
    uint64_t checksum;
};

struct pair {
    /* Order follows the physical schedule. Adjacent samples share a batch index. */
    struct sample chronological[BATCHES][2];
    unsigned number, position, factor, first_arm;
};

static unsigned number(const char *argument, unsigned maximum)
{
    if (!*argument || strspn(argument, "0123456789") != strlen(argument))
        fail("invalid numeric argument");
    errno = 0;
    const unsigned long value = strtoul(argument, NULL, 10);
    if (errno || value > maximum) fail("numeric argument out of range");
    return (unsigned)value;
}

static enum workload workload_named(const char *name)
{
    for (enum workload work = ARITHMETIC; work < WORKLOADS; ++work)
        if (strcmp(name, names[work]) == 0) return work;
    fail("unknown workload");
}

static uint64_t monotonic_ns(void)
{
    struct timespec stamp;
    if (clock_gettime(CLOCK_MONOTONIC, &stamp) != 0) fail("cannot read monotonic clock");
    return (uint64_t)stamp.tv_sec * UINT64_C(1000000000) + (uint64_t)stamp.tv_nsec;
}

static uint64_t checksum(uint64_t result, unsigned units)
{
    /* Include the length so short cycles in the result do not hide a work delta. */
    return result ^ ((uint64_t)units * UINT64_C(0x9e3779b97f4a7c15));
}

static struct sample measure(struct state *state, enum workload work, unsigned units)
{
    reset_inputs(state);
    const uint64_t start = monotonic_ns();
    run_work(state, work, units);
    const uint64_t end = monotonic_ns();
    if (end <= start) fail("monotonic clock did not advance");
    return (struct sample){.start = start, .end = end, .units = units,
                           .checksum = checksum(state->checksum, units)};
}

static uint64_t median_elapsed(const struct sample samples[BATCHES])
{
    uint64_t a = samples[0].end - samples[0].start;
    uint64_t b = samples[1].end - samples[1].start;
    const uint64_t c = samples[2].end - samples[2].start;
    if (a > b) {
        const uint64_t swap = a;
        a = b;
        b = swap;
    }
    return c < a ? a : c > b ? b : c;
}

static struct calibration calibration_trial(struct state *state, enum workload work, unsigned units)
{
    struct calibration trial = {.units = units};
    for (size_t i = 0; i < BATCHES; ++i)
        trial.samples[i] = measure(state, work, units);
    trial.elapsed = median_elapsed(trial.samples);
    return trial;
}

static unsigned scaled_units(const struct calibration *trial, uint64_t target)
{
    const uint64_t nearest = (trial->units * target / trial->elapsed + UNIT_INCREMENT / 2)
                             / UNIT_INCREMENT * UNIT_INCREMENT;
    if (nearest < UNIT_INCREMENT) return UNIT_INCREMENT;
    if (nearest > MAX_UNITS) return MAX_UNITS;
    return (unsigned)nearest;
}

static uint64_t distance(uint64_t a, uint64_t b)
{
    return a >= b ? a - b : b - a;
}

static struct calibration calibrate(struct state *state, enum workload work, uint64_t target)
{
    /* Touch the workload before collecting calibration evidence. */
    reset_inputs(state);
    run_work(state, work, UNIT_INCREMENT);
    struct calibration trial = calibration_trial(state, work, UNIT_INCREMENT);
    while (trial.elapsed < target / 4 && trial.units <= MAX_UNITS / 2)
        trial = calibration_trial(state, work, trial.units * 2);

    struct calibration best = trial;
    for (int attempt = 0; attempt < 5 && distance(best.elapsed, target) > target / 10; ++attempt) {
        trial = calibration_trial(state, work, scaled_units(&trial, target));
        if (distance(trial.elapsed, target) < distance(best.elapsed, target)) best = trial;
    }
    if (best.elapsed < target / 2 || best.elapsed > target * 2)
        fail("could not calibrate workload near the requested batch duration");
    return best;
}

/* These references compute final states without the timed kernels' allocation,
   copy, or full polynomial product. Numerical stages alternate vector banks. */
static uint64_t reference_checksum(const struct state *state, enum workload work, unsigned units)
{
    uint64_t result = 1;
    switch (work) {
    case ARITHMETIC:
        for (uint64_t step = 0; step < (uint64_t)units * 4096; ++step)
            result = (result ^ (result >> 17)) * UINT64_C(6364136223846793005) + 1;
        break;
    case MEMORY: {
        const unsigned blocks = MEMORY_BYTES / COPY_BYTES;
        for (unsigned unit = 0; unit < units; ++unit) {
            const size_t index = (unit % blocks) * COPY_BYTES + result % COPY_BYTES;
            result += (unsigned char)(index ^ (index >> 5) ^ (index >> 18));
        }
        break;
    }
    case ALLOCATION:
        for (unsigned unit = 0; unit < units; ++unit)
            for (unsigned block = 0; block < 64; ++block)
                result += (result % 256) ^ block;
        break;
    case SYMBOLIC: {
        int32_t left[TERMS];
        for (size_t i = 0; i < TERMS; ++i)
            left[i] = (int32_t)(i * 3 % 17) - 8;
        for (unsigned unit = 0; unit < units; ++unit) {
            const size_t term = result % TERMS;
            const size_t degree = 2 * term + 3;
            int32_t coefficient = 0;
            for (size_t j = 1; j < TERMS && 3 * j <= degree; j += 2) {
                const size_t i = (degree - 3 * j) / 2;
                if (i < TERMS) coefficient += left[i] * state->right[j];
            }
            result += (uint64_t)coefficient;
            left[term] = (left[term] + 16) % 17 - 8;
        }
        break;
    }
    case NUMERICAL: {
        double vectors[2][DIM];
        for (size_t i = 0; i < DIM; ++i)
            vectors[0][i] = (double)(i + 1) / DIM;
        for (unsigned unit = 0; unit < units; ++unit) {
            for (size_t iter = 0; iter < 4; ++iter) {
                const double *vector = vectors[iter % 2];
                double *next = vectors[1 - iter % 2];
                for (size_t i = 0; i < DIM; ++i) {
                    double sum = 0;
                    for (size_t j = 0; j < DIM; ++j)
                        sum += state->matrix[i][j] * vector[j];
                    next[i] = (double)(i + 1) / (2 * DIM) + sum / 2;
                }
            }
            result += (uint64_t)(vectors[0][result % DIM] * 1000000);
        }
        break;
    }
    case WORKLOADS:
        fail("invalid reference workload");
    }
    return checksum(result, units);
}

static struct fixture prepare(struct state *state, enum workload work, unsigned base, unsigned factor)
{
    const unsigned units = base * factor / 100;
    return (struct fixture){.factor = factor, .units = units,
                            .checksum = reference_checksum(state, work, units)};
}

static void verify(uint64_t actual, const struct fixture *fixture)
{
    if (actual != fixture->checksum) fail("workload checksum differs from reference");
}

static void warmup(struct state *state, enum workload work, const struct fixture *baseline,
                   const struct fixture *candidate, unsigned first_arm)
{
    const struct fixture *arms[] = {baseline, candidate};
    for (unsigned batch = 0; batch < WARMUPS; ++batch) {
        for (unsigned position = 0; position < 2; ++position) {
            const struct fixture *fixture = arms[(first_arm + batch + position) % 2];
            reset_inputs(state);
            run_work(state, work, fixture->units);
            verify(checksum(state->checksum, fixture->units), fixture);
        }
    }
}

static struct pair capture(struct state *state, enum workload work, const struct fixture *baseline,
                            const struct fixture *candidate, unsigned row, unsigned position,
                            unsigned index)
{
    const struct fixture *arms[] = {baseline, candidate};
    struct pair pair = {.number = row + 1, .position = position + 1,
                        .factor = candidate->factor, .first_arm = (row + index) % 2};
    for (unsigned batch = 0; batch < BATCHES; ++batch) {
        for (unsigned slot = 0; slot < 2; ++slot) {
            const struct fixture *fixture = arms[(pair.first_arm + batch + slot) % 2];
            const struct sample sample = measure(state, work, fixture->units);
            verify(sample.checksum, fixture);
            pair.chronological[batch][slot] = sample;
        }
    }
    return pair;
}

static void write_windows(const struct pair *pairs, size_t count)
{
    const char *path = getenv("MESH_BENCH_WINDOWS");
    if (!path || !*path) return;
    FILE *stream = fopen(path, "a");
    if (!stream) fail("cannot open MESH_BENCH_WINDOWS");
    for (size_t i = 0; i < count; ++i) {
        for (size_t batch = 0; batch < BATCHES; ++batch) {
            for (size_t slot = 0; slot < 2; ++slot) {
                const struct sample sample = pairs[i].chronological[batch][slot];
                if (fprintf(stream, "%" PRIu64 " %" PRIu64 "\n", sample.start, sample.end) < 0)
                    fail("cannot write MESH_BENCH_WINDOWS");
            }
        }
    }
    if (fclose(stream) != 0) fail("cannot close MESH_BENCH_WINDOWS");
}

static void print_sample(struct sample sample)
{
    printf("{\"start_ns\":%" PRIu64 ",\"end_ns\":%" PRIu64 ",\"units\":%u,\"checksum\":\"%016" PRIx64 "\"}",
           sample.start, sample.end, sample.units, sample.checksum);
}

static void print_pair(const struct pair *pair)
{
    printf("{\"pair\":%u,\"factor\":%u,\"fixture_position\":%u,\"order\":\"%s\"",
           pair->number, pair->factor, pair->position, pair->first_arm ? "BA" : "AB");
    for (unsigned arm = 0; arm < 2; ++arm) {
        fputs(arm ? ",\"candidate\":[" : ",\"baseline\":[", stdout);
        for (unsigned batch = 0; batch < BATCHES; ++batch) {
            if (batch) putchar(',');
            print_sample(pair->chronological[batch][(pair->first_arm + batch + arm) % 2]);
        }
        putchar(']');
    }
    putchar('}');
}

int main(int argc, char **argv)
{
    if (argc < 6 || argc > 5 + FACTORS || strcmp(argv[1], "--series") != 0)
        fail("usage: mesh_benchmark_paired_control --series WORKLOAD TARGET_NS PAIRS FACTOR [FACTOR ...]");
    const enum workload work = workload_named(argv[2]);
    const unsigned target = number(argv[3], 20000000);
    if (target != 1000000 && target != 5000000 && target != 10000000 && target != 20000000)
        fail("target must be 1000000, 5000000, 10000000 or 20000000 ns");
    const unsigned pairs = number(argv[4], MAX_PAIRS);
    if (pairs < 2 || pairs % 2 != 0) fail("pair count must be even and between 2 and 256");

    const unsigned count = (unsigned)(argc - 5);
    struct fixture requested[FACTORS];
    for (unsigned i = 0; i < count; ++i) {
        const unsigned factor = number(argv[5 + i], 150);
        size_t allowed = 0;
        while (allowed < FACTORS && factor != factors[allowed]) ++allowed;
        if (allowed == FACTORS) fail("invalid work factor");
        for (unsigned j = 0; j < i; ++j)
            if (requested[j].factor == factor) fail("duplicate work factor");
        requested[i].factor = factor;
    }

    struct state state;
    initialize(&state);
    const struct calibration cal = calibrate(&state, work, target);
    const struct fixture baseline = prepare(&state, work, cal.units, 100);
    for (size_t i = 0; i < BATCHES; ++i) verify(cal.samples[i].checksum, &baseline);
    for (unsigned i = 0; i < count; ++i) {
        requested[i] = requested[i].factor == 100 ? baseline
                       : prepare(&state, work, cal.units, requested[i].factor);
        if (requested[i].factor != 100 && requested[i].checksum == baseline.checksum)
            fail("baseline and candidate share a reference checksum");
        for (unsigned j = 0; j < i; ++j)
            if (requested[i].checksum == requested[j].checksum)
                fail("distinct factors share a reference checksum");
        warmup(&state, work, &baseline, &requested[i], i % 2);
    }

    const unsigned captures_count = pairs * count;
    struct pair *captures = calloc(captures_count, sizeof *captures);
    if (!captures) fail("cannot allocate native observations");
    for (unsigned row = 0; row < pairs; ++row) {
        for (unsigned position = 0; position < count; ++position) {
            const unsigned index = (position + row) % count;
            captures[row * count + position] = capture(&state, work, &baseline, &requested[index],
                                                       row, position, index);
        }
    }
    write_windows(captures, captures_count);

    printf("{\"workload\":\"%s\",\"target_batch_ns\":%u,\"base_units\":%u,\"calibrated_batch_ns\":%" PRIu64
           ",\"warmup_batches\":%u,\"batches_per_arm\":%u,\"pair_count\":%u,\"calibration_batches\":[",
           names[work], target, cal.units, cal.elapsed, WARMUPS, BATCHES, pairs);
    for (size_t i = 0; i < BATCHES; ++i) {
        if (i) putchar(',');
        print_sample(cal.samples[i]);
    }
    printf("],\"reference_checksums\":{\"100\":\"%016" PRIx64 "\"", baseline.checksum);
    for (unsigned i = 0; i < count; ++i) {
        if (requested[i].factor != 100)
            printf(",\"%u\":\"%016" PRIx64 "\"", requested[i].factor, requested[i].checksum);
    }
    fputs("},\"pairs\":[", stdout);
    for (unsigned i = 0; i < captures_count; ++i) {
        if (i) putchar(',');
        print_pair(&captures[i]);
    }
    puts("]}");
    if (fflush(stdout) != 0) fail("cannot write native observations");
    free(captures);
    free(state.source);
    free(state.target);
    return 0;
}
