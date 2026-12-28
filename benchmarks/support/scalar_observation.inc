typedef struct { size_t work, bytes, output; } ReductionLimit;
typedef struct { MeshApiStatus status; const char *stage; size_t work, peak; } ReductionTrial;

/* Every path measures the same end-to-end scalar observation. Each fixture
 * owns all descriptor storage until both budget sweeps and timing finish. */
typedef struct {
    const void *data;
    const char *pin;
    size_t size, seed;
    uint64_t answer;
    ReductionLimit (*bound)(const void *, bool);
    MeshApiStatus (*reference)(const void *, bool, ReductionLimit);
    ReductionTrial (*trial)(const void *, bool, ReductionLimit);
} ScalarObservation;

static size_t reduction_minimum(const ScalarObservation *c, bool pinned, ReductionLimit cap, bool memory)
{
    size_t *limit = memory ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(c->trial(c->data, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (c->trial(c->data, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void reduction_probe(const ScalarObservation *c, const char *label, ReductionLimit cap, const char *limit)
{
    if (!strcmp(limit, "bytes")) --cap.bytes;
    else if (!strcmp(limit, "work")) --cap.work;
    else --cap.output;
    const bool fixed = !strcmp(limit, "work") && bench_fixed_limits(&cap.work, &cap.bytes);
    const ReductionTrial direct = c->trial(c->data, true, cap), routed = c->trial(c->data, false, cap);
    const MeshApiStatus specialized = c->reference(c->data, false, cap);
    const MeshApiStatus dense = c->reference(c->data, true, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && specialized == MESH_OK && dense == MESH_OK && direct.status == MESH_OK && routed.status == MESH_OK) exit(2);
    if (!strcmp(limit, "output") && (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET)) exit(2);
    printf("work_caps_reduction_adjacent %s limit=%s work_cap=%zu byte_cap=%zu output_cap=%zu"
           " specialized=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, limit, cap.work, cap.bytes, cap.output, recurrence_cap_status(specialized),
           recurrence_cap_status(dense), recurrence_cap_status(direct.status),
           recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void measure_observation(const ScalarObservation *c)
{
    const ReductionLimit specialized = c->bound(c->data, false), dense = c->bound(c->data, true);
    ReductionLimit cap = {UINT32_MAX, 32 * 1024 * 1024, dense.output};
    CHECK(c->reference(c->data, false, cap));
    const size_t work = recurrence_cap_max(reduction_minimum(c, true, cap, false),
                                            reduction_minimum(c, false, cap, false));
    cap.work = recurrence_cap_max(work, recurrence_cap_max(specialized.work, dense.work));
    const size_t bytes = recurrence_cap_max(reduction_minimum(c, true, cap, true),
                                             reduction_minimum(c, false, cap, true));
    cap.bytes = recurrence_cap_max(bytes, recurrence_cap_max(specialized.bytes, dense.bytes));
    BenchTimes times = {0};
    ReductionTrial direct = {0}, routed = {0};
    MeshApiStatus structured, explicit_status;
    MEASURE_SET(true,
        MEASURE_CHECKED(times.direct, direct, c->trial(c->data, true, cap), direct.status),
        MEASURE_CHECKED(times.routed, routed, c->trial(c->data, false, cap), routed.status),
        MEASURE_CHECKED(times.structured, structured, c->reference(c->data, false, cap), structured),
        MEASURE_CHECKED(times.explicit_job, explicit_status, c->reference(c->data, true, cap), explicit_status));
    char label[192];
    int written = snprintf(label, sizeof label,
                           "implementation=%s size=%zu seed=%zu answer=%" PRIu64 " output=i64:%zu",
                           c->pin, c->size, c->seed, c->answer, cap.output);
    if (written < 0 || (size_t)written >= sizeof label) exit(2);
    print_times(&times, true);
    printf("work_caps_reduction %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output_cap=%zu"
           " specialized=ok explicit=ok direct=ok routed=ok specialized_upper_work=%zu explicit_upper_work=%zu"
           " specialized_upper_bytes=%zu explicit_upper_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_peak=%zu routed_peak=%zu", label, cap.work, cap.bytes, cap.output,
           specialized.work, dense.work, specialized.bytes, dense.bytes,
           direct.work, routed.work, direct.peak, routed.peak);
    puts("");
    bench_timing_next_row();
    reduction_probe(c, label, cap, "work");
    reduction_probe(c, label, cap, "bytes");
    reduction_probe(c, label, cap, "output");
}
