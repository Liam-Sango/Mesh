#ifndef MESH_BENCHMARK_TIMING_H
#define MESH_BENCHMARK_TIMING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { BENCH_TIMING_REPS = 7 };

typedef struct {
    uint64_t elapsed_ns[BENCH_TIMING_REPS];
    size_t iterations[BENCH_TIMING_REPS];
    size_t batch;
    const char *mode;
    bool observed;
    int status;
} BenchSeries;

typedef struct {
    uint64_t start_ns, end_ns;
} BenchWindow;

uint64_t bench_time_ns(void);
/* Publish completed measurement windows after the timed repetitions. */
void bench_timing_windows(const BenchWindow windows[BENCH_TIMING_REPS]);
double bench_timing_seconds(void);
bool bench_timing_precise(void);
size_t bench_timing_batch(size_t iterations, uint64_t elapsed_ns);
size_t bench_timing_phase_batch(size_t iterations, uint64_t elapsed_ns, uint64_t phase_ns);
void bench_timing_begin(const char *id);
void bench_timing_next_row(void);
void bench_timing_report(const char *name, const BenchSeries *series, bool publish_samples);
void bench_timing_close(void);

#if defined(__GNUC__) || defined(__clang__)
#define BENCH_KEEP(value) __asm__ __volatile__("" : : "m" (value) : "memory")
#else
extern void (*volatile bench_keep)(const void *);
#define BENCH_KEEP(value) bench_keep(&(value))
#endif

#endif
