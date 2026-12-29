#define _POSIX_C_SOURCE 200809L
#include "timing.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

enum { CLOCK_PROBES = 256, MAX_BATCH = 4096, TARGET_BATCH_NS = 50000 };

static FILE *sample_file;
static FILE *window_file;
static const char *specialist;
static size_t row, max_batch;
static bool initialized, precise;
static uint64_t origin, target_batch_ns;

static const struct {
    const char *name;
    uint64_t target_ns;
    size_t max_batch;
} timing_profiles[] = {
    {"quick", TARGET_BATCH_NS, MAX_BATCH},
    {"standard", 1000000, 131072},
    {"precise", 5000000, 524288},
    {"release", 10000000, 1048576},
};

static void fail(const char *message)
{
    fprintf(stderr, "benchmark timing: %s\n", message);
    exit(2);
}

#ifdef _WIN32
static LARGE_INTEGER clock_frequency(void)
{
    static LARGE_INTEGER frequency;
    if (!frequency.QuadPart && !QueryPerformanceFrequency(&frequency))
        fail("QueryPerformanceFrequency failed");
    return frequency;
}
#endif

uint64_t bench_time_ns(void)
{
#ifdef _WIN32
    LARGE_INTEGER count;
    if (!QueryPerformanceCounter(&count)) fail("QueryPerformanceCounter failed");
    const uint64_t frequency = (uint64_t)clock_frequency().QuadPart;
    const uint64_t ticks = (uint64_t)count.QuadPart;
    return (ticks / frequency) * UINT64_C(1000000000) +
        (uint64_t)((long double)(ticks % frequency) * 1e9L / frequency);
#elif defined(CLOCK_MONOTONIC)
    struct timespec stamp;
    if (clock_gettime(CLOCK_MONOTONIC, &stamp)) fail("clock_gettime failed");
    return (uint64_t)stamp.tv_sec * UINT64_C(1000000000) + (uint64_t)stamp.tv_nsec;
#else
    const clock_t ticks = clock();
    if (ticks == (clock_t)-1) fail("clock failed");
    return (uint64_t)((long double)ticks * 1e9L / CLOCKS_PER_SEC);
#endif
}

#if !defined(_WIN32) && defined(CLOCK_MONOTONIC)
static void close_windows(void)
{
    if (fclose(window_file)) {
        fputs("benchmark timing: could not write MESH_BENCH_WINDOWS\n", stderr);
        fflush(stderr);
        _Exit(2);
    }
}
#endif

void bench_timing_windows(const BenchWindow windows[BENCH_TIMING_REPS])
{
    static bool initialized_windows;
    if (!initialized_windows) {
        initialized_windows = true;
        const char *path = getenv("MESH_BENCH_WINDOWS");
        if (path && *path) {
#if defined(_WIN32) || !defined(CLOCK_MONOTONIC)
            fail("MESH_BENCH_WINDOWS requires CLOCK_MONOTONIC");
#else
            window_file = fopen(path, "a");
            if (!window_file) fail("could not open MESH_BENCH_WINDOWS");
            if (atexit(close_windows)) fail("could not register MESH_BENCH_WINDOWS cleanup");
#endif
        }
    }
    if (!window_file) return;

    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) {
        const BenchWindow window = windows[i];
        if (window.end_ns < window.start_ns) fail("clock moved backwards");
        if (fprintf(window_file, "%" PRIu64 " %" PRIu64 "\n", window.start_ns, window.end_ns) < 0)
            fail("could not write MESH_BENCH_WINDOWS");
    }
}

static uint64_t clock_resolution(const char **name)
{
#ifdef _WIN32
    *name = "QueryPerformanceCounter";
    const uint64_t frequency = (uint64_t)clock_frequency().QuadPart;
    return (UINT64_C(1000000000) + frequency - 1) / frequency;
#elif defined(CLOCK_MONOTONIC)
    *name = "CLOCK_MONOTONIC";
    struct timespec resolution;
    if (clock_getres(CLOCK_MONOTONIC, &resolution)) fail("clock_getres failed");
    return (uint64_t)resolution.tv_sec * UINT64_C(1000000000) + (uint64_t)resolution.tv_nsec;
#else
    *name = "clock";
    return (UINT64_C(1000000000) + CLOCKS_PER_SEC - 1) / CLOCKS_PER_SEC;
#endif
}

static int compare_ns(const void *left, const void *right)
{
    const uint64_t a = *(const uint64_t *)left, b = *(const uint64_t *)right;
    return (a > b) - (a < b);
}

static void initialize(void)
{
    if (initialized) return;
    initialized = true;
    origin = bench_time_ns();
    target_batch_ns = TARGET_BATCH_NS;
    max_batch = MAX_BATCH;
    const char *mode = getenv("MESH_BENCH_PRECISE");
    precise = mode && strcmp(mode, "1") == 0;
    const char *profile = getenv("MESH_BENCH_TIMING_PROFILE");
    if (profile) {
        size_t index = 0;
        const size_t count = sizeof timing_profiles / sizeof *timing_profiles;
        while (index < count && strcmp(profile, timing_profiles[index].name) != 0)
            ++index;
        if (index == count) fail("invalid MESH_BENCH_TIMING_PROFILE");
        target_batch_ns = timing_profiles[index].target_ns;
        max_batch = timing_profiles[index].max_batch;
    }
    const char *path = getenv("MESH_BENCH_SAMPLES");
    if (!precise && (!path || !*path)) return;

    const char *clock_name;
    uint64_t resolution = clock_resolution(&clock_name);
    if (!resolution) resolution = 1;
    uint64_t probes[CLOCK_PROBES];
    for (size_t i = 0; i < CLOCK_PROBES; ++i) {
        const uint64_t start = bench_time_ns();
        const uint64_t end = bench_time_ns();
        if (end < start) fail("clock moved backwards");
        probes[i] = end - start;
    }
    qsort(probes, CLOCK_PROBES, sizeof *probes, compare_ns);
    const uint64_t overhead = probes[CLOCK_PROBES / 2];
    const uint64_t observed_tick = overhead > resolution ? overhead : resolution;
    if (observed_tick * 100 > target_batch_ns) target_batch_ns = observed_tick * 100;
    if (path && *path) {
#ifdef _MSC_VER
        if (fopen_s(&sample_file, path, "w")) sample_file = NULL;
#else
        sample_file = fopen(path, "w");
#endif
        if (!sample_file) fail("could not open MESH_BENCH_SAMPLES");
        fprintf(sample_file, "{\"type\":\"clock\",\"clock\":\"%s\",\"resolution_ns\":%" PRIu64
                ",\"read_overhead_ns\":%" PRIu64 ",\"target_batch_ns\":%" PRIu64
                ",\"max_batch\":%zu,\"precise\":%s", clock_name, resolution,
                overhead, target_batch_ns, max_batch, precise ? "true" : "false");
        if (profile) fprintf(sample_file, ",\"timing_profile\":\"%s\"", profile);
        fputs("}\n", sample_file);
    }
}

double bench_timing_seconds(void)
{
    initialize();
    return (double)(bench_time_ns() - origin) * 1e-9;
}

bool bench_timing_precise(void)
{
    initialize();
    return precise;
}

size_t bench_timing_batch(size_t iterations, uint64_t elapsed_ns)
{
    initialize();
    if (elapsed_ns >= target_batch_ns || iterations >= max_batch) return iterations;
    return iterations <= max_batch / 2 ? iterations * 2 : max_batch;
}

size_t bench_timing_phase_batch(size_t iterations, uint64_t elapsed_ns, uint64_t phase_ns)
{
    return elapsed_ns < UINT64_C(1000000) ? bench_timing_batch(iterations, phase_ns) : iterations;
}

void bench_timing_begin(const char *id)
{
    initialize();
    specialist = id;
    row = 0;
}

void bench_timing_next_row(void)
{
    ++row;
}

static int compare_seconds(const void *left, const void *right)
{
    const double a = *(const double *)left, b = *(const double *)right;
    return (a > b) - (a < b);
}

void bench_timing_report(const char *name, const BenchSeries *series, bool publish_samples)
{
    if (sample_file && specialist && publish_samples) {
        fprintf(sample_file, "{\"type\":\"metric\",\"id\":\"%s\",\"row\":%zu,\"name\":\"%s_us\",\"elapsed_ns\":[",
                specialist, row, name);
        for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
            fprintf(sample_file, "%s%" PRIu64, i ? "," : "", series->elapsed_ns[i]);
        fputs("],\"iterations\":[", sample_file);
        for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
            fprintf(sample_file, "%s%zu", i ? "," : "", series->iterations[i]);
        fprintf(sample_file, "],\"mode\":\"%s\"}\n", series->mode);
    }
    double microseconds[BENCH_TIMING_REPS];
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i) {
        if (!series->iterations[i]) fail("missing measured sample");
        microseconds[i] = (double)series->elapsed_ns[i] / series->iterations[i] * 1e-3;
    }
    qsort(microseconds, BENCH_TIMING_REPS, sizeof *microseconds, compare_seconds);
    printf(" %s_us=%.3f[%.3f,%.3f]", name, microseconds[BENCH_TIMING_REPS / 2],
           microseconds[0], microseconds[BENCH_TIMING_REPS - 1]);
}

void bench_timing_close(void)
{
    if (sample_file) {
        const int error = ferror(sample_file);
        if (fclose(sample_file) || error) fail("could not write MESH_BENCH_SAMPLES");
        sample_file = NULL;
    }
    specialist = NULL;
}

#if !defined(__GNUC__) && !defined(__clang__)
static const void *volatile kept;

static void retain_address(const void *value)
{
    kept = value;
}

/* An indirect call through a volatile pointer keeps the result accessible
 * even when the optimizer can see the fallback implementation. */
void (*volatile bench_keep)(const void *) = retain_address;
#endif
