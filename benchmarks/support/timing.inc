/* Complete checked trials own their resources. Repeating a trial preserves
 * the per-trial work, allocation and output cap. */
typedef struct {
    BenchSeries direct, routed, structured, explicit_job;
} BenchTimes;

/* A calibration round precedes the seven reported rounds. Rotate the first
 * method each round in precise mode to spread within-round ordering effects. */
#define MEASURE_ROUNDS(methods, adaptive)                                             \
    for (int timing_rep_ = bench_timing_precise() && (adaptive) ? -1 : 0;              \
         timing_rep_ < REPS; ++timing_rep_)                                           \
        for (size_t timing_order_ = 0; timing_order_ < (methods); ++timing_order_)      \
            switch ((timing_order_ + (bench_timing_precise() && timing_rep_ >= 0       \
                                     ? (size_t)timing_rep_ : 0)) % (methods))

static void record_sample(BenchSeries *series, size_t rep, uint64_t elapsed, size_t count, const char *mode)
{
    series->elapsed_ns[rep] = elapsed;
    series->iterations[rep] = count;
    series->mode = mode;
}

/* A whole job gets one clock interval per batch. Separately measured phases
 * keep their individual intervals and are added across copies of the job. */
#define MEASURE_BATCH(whole, phases, phase_count, ...)                               \
    do {                                                                            \
        BenchSeries *const timing_whole_ = (whole);                                 \
        BenchSeries *const timing_phases_ = (phases);                               \
        const size_t timing_phase_count_ = (phase_count);                            \
        BenchSeries *const timing_control_ = timing_whole_ ? timing_whole_ : timing_phases_; \
        size_t timing_count_ = timing_control_->batch ? timing_control_->batch : 1;  \
        for (;;) {                                                                  \
            uint64_t timing_phase_ns_[4] = {0};                                      \
            const uint64_t timing_start_ = bench_time_ns();                         \
            for (size_t timing_iter_ = 0; timing_iter_ < timing_count_; ++timing_iter_) { \
                __VA_ARGS__;                                                        \
            }                                                                       \
            const uint64_t timing_elapsed_ = bench_time_ns() - timing_start_;        \
            if (timing_rep_ >= 0) {                                                 \
                if (timing_whole_)                                                  \
                    record_sample(timing_whole_, (size_t)timing_rep_, timing_elapsed_, timing_count_, "batched"); \
                for (size_t timing_p_ = 0; timing_p_ < timing_phase_count_; ++timing_p_) \
                    record_sample(&timing_phases_[timing_p_], (size_t)timing_rep_,    \
                                  timing_phase_ns_[timing_p_], timing_count_, "phase"); \
                break;                                                              \
            }                                                                       \
            uint64_t timing_shortest_ = timing_elapsed_;                            \
            for (size_t timing_p_ = 0; timing_p_ < timing_phase_count_; ++timing_p_)   \
                if (timing_phase_ns_[timing_p_] < timing_shortest_)                   \
                    timing_shortest_ = timing_phase_ns_[timing_p_];                   \
            const size_t timing_next_ = timing_phase_count_                          \
                ? bench_timing_phase_batch(timing_count_, timing_elapsed_, timing_shortest_) \
                : bench_timing_batch(timing_count_, timing_elapsed_);                \
            timing_control_->batch = timing_next_;                                  \
            if (timing_next_ == timing_count_) break;                               \
            timing_count_ = timing_next_;                                          \
        }                                                                           \
    } while (0)

/* The caller checks the final status against the fixture. A calibration,
 * refusal or earlier iteration must agree with it, even for infeasible cases. */
static void observe_status(BenchSeries *series, int status)
{
    if (series->observed && series->status != status) {
        fprintf(stderr, "benchmark status changed between repetitions\n");
        exit(2);
    }
    series->observed = true;
    series->status = status;
}

#define MEASURE_STATUS(slot, target, status, ...)                                    \
    MEASURE_BATCH(&(slot), NULL, 0, (target) = (__VA_ARGS__); BENCH_KEEP(target);     \
                  observe_status(timing_control_, (status)))
#define MEASURE(slot, target, ...) MEASURE_STATUS(slot, target, target, __VA_ARGS__)
#define MEASURE_TRIAL(slot, target, ...) MEASURE_STATUS(slot, target, (target).status, __VA_ARGS__)

#define MEASURE_CHECKED(slot, target, expression, status)                            \
    MEASURE_BATCH(&(slot), NULL, 0, (target) = (expression); BENCH_KEEP(target); CHECK(status))

#define MEASURE_SET(adaptive, first, second, third, fourth)                           \
    MEASURE_ROUNDS(4, adaptive) {                                                   \
    case 0: first; break;                                                           \
    case 1: second; break;                                                          \
    case 2: third; break;                                                           \
    case 3: fourth; break;                                                          \
    }

#define MEASURE_PHASES(whole, phases, count, target, outcome, expression, ...)                \
    MEASURE_BATCH(whole, phases, count,                                              \
        (target) = (expression);                                                    \
        BENCH_KEEP(target);                                                          \
        observe_status(timing_control_, (outcome));                                 \
        const double timing_durations_[] = {__VA_ARGS__};                            \
        for (size_t timing_p_ = 0; timing_p_ < timing_phase_count_; ++timing_p_)       \
            timing_phase_ns_[timing_p_] += (uint64_t)(timing_durations_[timing_p_] * 1e9 + 0.5))

static void print_times(const BenchTimes *samples, bool publish)
{
    printf("timings");
    bench_timing_report("direct", &samples->direct, publish);
    bench_timing_report("routed", &samples->routed, publish);
    bench_timing_report("structured", &samples->structured, publish);
    bench_timing_report("explicit", &samples->explicit_job, publish);
    puts("");
}

static void report_series(const char *name, const BenchSeries *samples)
{
    bench_timing_report(name, samples, true);
}
