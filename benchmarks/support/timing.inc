/* Cases without phase instrumentation measure the complete checked trial.
 * Keep the last result for the same budget and answer checks as before. */
typedef struct {
    double direct[REPS], routed[REPS], structured[REPS], explicit_job[REPS];
} BenchTimes;

#define MEASURE(slot, target, expression)                  \
    do {                                                   \
        for (size_t rep_ = 0; rep_ < REPS; ++rep_) {       \
            double start_ = now();                         \
            (target) = (expression);                       \
            (slot)[rep_] = now() - start_;                 \
        }                                                  \
    } while (0)

static void print_times(BenchTimes *samples)
{
    printf("timings");
    report("direct", samples->direct);
    report("routed", samples->routed);
    report("structured", samples->structured);
    report("explicit", samples->explicit_job);
    puts("");
}
