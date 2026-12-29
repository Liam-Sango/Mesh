enum { CP_WORK_CAP_AXES = 16, CP_WORK_CAP_SEARCH_BYTES = 128 * 1024 };

typedef struct { size_t work, bytes; } CpWorkLimit;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, summing, decoding;
} CpWorkTrial;

static size_t cp_cap_resident(const MeshCpI64Input *input)
{
    /* All methods start with the same typed source and independent oracle
     * buffer. Fixture generation and result comparison are outside the job. */
    return sizeof *input + 2 * input->axis_count * sizeof(uint64_t) +
           input->coefficient_count * sizeof(int64_t) + sizeof(int64_t);
}

/* §02 mesh.work.v1 source-level upper bounds for cp_total/cp_enumeration.
 * Per axis, 64 units cover two 8-byte factor reads, an accumulator write,
 * and up to 40 fixed-width arithmetic, bit, index and loop-control steps.
 * Thirty-two units per term/assignment cover setup, outer loop control and
 * accumulation. The final i64 write charges eight bytes. Both references
 * stream the scalar reduction, so the explicit path needs no dense table.
 * These precharged ceilings are not measured CPU instructions. */
static CpWorkLimit cp_reference_limit(const MeshCpI64Input *input, bool explicit)
{
    const size_t n = input->axis_count, rank = input->term_count;
    const size_t assignments = explicit ? (size_t)1 << n : 1;
    const size_t scratch = 2 * sizeof(int64_t) + 2 * sizeof(size_t) +
                           (explicit ? 2 * sizeof(uint64_t) : 0);
    return (CpWorkLimit){assignments * (64 * n * rank + 32 * (rank + 1)) + 64 + sizeof(int64_t),
                         cp_cap_resident(input) + scratch + sizeof(int64_t)};
}

static MeshApiStatus cp_reference_at_cap(const MeshCpI64Input *input, int64_t expected, bool explicit,
                                        CpWorkLimit needed, CpWorkLimit cap)
{
    if (cap.work < needed.work || cap.bytes < needed.bytes) return MESH_BUDGET;
    const int64_t result = explicit ? cp_enumeration(input->coefficients, input->axis_count, input->term_count)
                                    : cp_total(input->coefficients, input->axis_count, input->term_count);
    if (result != expected) exit(2);
    return MESH_OK;
}

static CpWorkTrial cp_mesh_at_cap(const MeshCpI64Input *input, int64_t expected, bool pinned, CpWorkLimit cap)
{
    const MeshRequest sum = {.operation_id = "function.sum"};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = cap.work;
    cfg.budget.live_bytes = cap.bytes;
    cfg.budget.resident_bytes = cp_cap_resident(input) + sizeof(int64_t);
    cfg.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *value = NULL, *sum_value = NULL;
    CpWorkTrial trial = {.status = mesh_context_create(&cfg, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "function.cp@1/i64-input", input, sizeof *input, &value);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && value) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *inputs[] = {value};
        trial.stage = "sum";
        trial.status = pinned ? mesh_call_specialist(ctx, "S15.cp.sum.v1", &sum, inputs, 1, NULL, &sum_value)
                              : mesh_call(ctx, &sum, inputs, 1, NULL, &sum_value);
        trial.summing = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && sum_value) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, sum_value, &decoded);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (decoded != expected) exit(2);
            trial.stage = "complete";
        } else if (decoded != INT64_MIN) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting actual = mesh_context_usage(ctx);
        trial.work = actual.charged_work;
        trial.peak = actual.peak_bytes;
        if (strcmp(actual.work_model, "mesh.work.v1") || actual.charged_work > cap.work || actual.peak_bytes > cap.bytes ||
            actual.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(sum_value);
        mesh_value_release(value);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t cp_mesh_minimum(const MeshCpI64Input *input, int64_t expected, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(cp_mesh_at_cap(input, expected, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (cp_mesh_at_cap(input, expected, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t cp_cap_max(size_t first, size_t second)
{
    return first > second ? first : second;
}

static const char *cp_cap_status(MeshApiStatus status)
{
    return status == MESH_OK ? "ok" : "budget";
}

static void cp_work_adjacent(const char *label, const MeshCpI64Input *input, int64_t expected,
                             CpWorkLimit cap, CpWorkLimit factored, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CpWorkTrial direct = cp_mesh_at_cap(input, expected, true, cap), routed = cp_mesh_at_cap(input, expected, false, cap);
    const MeshApiStatus a = cp_reference_at_cap(input, expected, false, factored, cap);
    const MeshApiStatus b = cp_reference_at_cap(input, expected, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_cp_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " factored=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void cp_work_cap_case(size_t n, uint32_t seed)
{
    const size_t rank = 2, count = 2 * n * rank;
    if (!n || n > CP_WORK_CAP_AXES) exit(2);
    uint64_t *axes = malloc(2 * n * sizeof *axes);
    int64_t *factors = malloc(count * sizeof *factors);
    if (!axes || !factors) exit(1);
    for (size_t i = 0; i < n; ++i) {
        axes[i] = 23 + 7 * (n - 1 - i);
        axes[n + i] = 2;
    }
    uint32_t state = seed;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t word = matrix_word(&state);
        factors[i] = (i & 1u) ? (int64_t)((word >> 24) & 1u) : 1;
    }
    /* Only the first coordinate in either term has magnitude 16. All
     * products, partial sums and the final sum fit i64 even at 16 axes. */
    factors[0] = 16;
    factors[2 * n] = -16;
    const MeshCpI64Input input = {axes, axes + n, n, rank, factors, count};
    const int64_t expected = cp_total(factors, n, rank);
    const CpWorkLimit factored = cp_reference_limit(&input, false), explicit = cp_reference_limit(&input, true);
    const CpWorkLimit search = {UINT32_MAX, CP_WORK_CAP_SEARCH_BYTES};
    const size_t direct_min_work = cp_mesh_minimum(&input, expected, true, search, false);
    const size_t routed_min_work = cp_mesh_minimum(&input, expected, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(direct_min_work, routed_min_work), cp_cap_max(factored.work, explicit.work));
    const CpWorkLimit fixed_work = {work, search.bytes};
    const size_t direct_min_bytes = cp_mesh_minimum(&input, expected, true, fixed_work, true);
    const size_t routed_min_bytes = cp_mesh_minimum(&input, expected, false, fixed_work, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(direct_min_bytes, routed_min_bytes), cp_cap_max(factored.bytes, explicit.bytes))};
    BenchTimes samples = {0};
    CpWorkTrial direct = {.status = MESH_INTERNAL};
    CpWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked1 = MESH_INTERNAL;
    MeshApiStatus checked2 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, cp_mesh_at_cap(&input, expected, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, cp_mesh_at_cap(&input, expected, false, cap)),
        MEASURE(samples.structured, checked1, cp_reference_at_cap(&input, expected, false, factored, cap)),
        MEASURE(samples.explicit_job, checked2, cp_reference_at_cap(&input, expected, true, explicit, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked1);
    CHECK(checked2);
    char label[126];
    snprintf(label, sizeof label, "axes=%zu rank=%zu width=5 seed=%u assignments=%zu", n, rank, (unsigned)seed, (size_t)1 << n);
    print_times(&samples, true);
    printf("work_caps_cp %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " factored=ok explicit=ok direct=ok routed=ok factored_upper_work=%zu explicit_upper_work=%zu"
           " factored_peak_bytes=%zu explicit_peak_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_sum_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_sum_work=%zu routed_decode_work=%zu direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, sizeof expected, expected, factored.work, explicit.work, factored.bytes, explicit.bytes,
           direct_min_work, routed_min_work, CP_WORK_CAP_SEARCH_BYTES, direct_min_bytes, routed_min_bytes, direct.work, routed.work,
           direct.importing, direct.summing, direct.decoding, routed.importing, routed.summing, routed.decoding, direct.peak, routed.peak);
    bench_timing_next_row();
    cp_work_adjacent(label, &input, expected, cap, factored, explicit, false);
    cp_work_adjacent(label, &input, expected, cap, factored, explicit, true);
    free(factors);
    free(axes);
}

static void run_cp_work_cap_comparisons(void)
{
    const size_t axes[] = {4, 8, 16};
    for (uint32_t seed = 1; seed <= seed_count; ++seed)
        for (size_t i = 0; i < sizeof axes / sizeof *axes; ++i)
            cp_work_cap_case(axes[i], seed);
}
