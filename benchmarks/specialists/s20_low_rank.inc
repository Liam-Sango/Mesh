enum { LOW_RANK_CAP_BYTES = 128 * 1024, LOW_RANK_CAP_DIMENSION = 64 };

typedef struct { size_t work, bytes; } LowRankReferenceBound;

typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t accounted, peak, importing, applying, exporting;
} LowRankCapTrial;

static size_t low_rank_cap_resident(const LowRankFixture *f)
{
    /* The same raw factors, input vector and verification buffer are
     * resident for all jobs. Reference verification work is outside the job. */
    return sizeof *f + (2 * f->n * f->rank + 2 * f->n) * sizeof(int64_t);
}

/* §02 mesh.work.v1 source-level upper bounds for the existing fixed-width
 * reference loops. Each dot-product visit allows 64 units: up to four
 * 8-byte data moves and another 32 units for fixed-width arithmetic,
 * pointer/index calculations, loop tests and increments. Row and cell
 * visits allow 32 units for outer loop control, indices, setup and closing
 * tests. Initialization and writes of the dense and output arrays charge
 * their byte sizes explicitly. A fixed 64 covers setup and dispatch.
 * These are precharged ceilings, not measured CPU instructions. */
static LowRankReferenceBound low_rank_reference_bound(const LowRankFixture *f, bool dense)
{
    const size_t n = f->n, output = n * sizeof(int64_t), resident = low_rank_cap_resident(f);
    if (!dense) {
        const size_t inner = LOW_RANK_MAX * sizeof(int64_t);
        return (LowRankReferenceBound){64 * (2 * n * f->rank) + 32 * (2 * n + 1) + inner + output + 64,
                                      resident + inner + output};
    }
    const size_t cells = n * n, matrix = cells * sizeof(int64_t);
    return (LowRankReferenceBound){64 * (cells * f->rank + cells) + 32 * (cells + 2 * n + 1) + matrix + output + 64,
                                  resident + matrix + output};
}

static MeshApiStatus low_rank_reference_at_cap(const LowRankFixture *f, bool dense, const int64_t *expected,
                                              LowRankReferenceBound bound, size_t work_cap, size_t byte_cap)
{
    if (work_cap < bound.work || byte_cap < bound.bytes) return MESH_BUDGET;
    const size_t output_bytes = f->n * sizeof *expected;
    int64_t *output = malloc(output_bytes);
    if (!output) exit(1);
    if (dense) {
        int64_t *matrix = malloc(f->n * output_bytes);
        if (!matrix) exit(1);
        low_rank_dense(f, matrix);
        dense_apply(matrix, f->x, f->n, output);
        free(matrix);
    } else {
        low_rank_apply(f, output);
    }
    if (memcmp(output, expected, output_bytes)) exit(2);
    free(output);
    return MESH_OK;
}

static size_t low_rank_encoding_work(size_t count)
{
    /* Per entry: read and encode one signed i64, store the magnitude,
     * initialize the input object and copy its numerator fields. Allow
     * two full object-sized byte copies plus 64 units for the word-level
     * operations, iteration/indexing and data moves. */
    return count * (64 + 2 * sizeof(MeshNumberInput) + sizeof(uint32_t)) +
           2 * (sizeof(MeshLowRankInput) + sizeof(MeshNumericVectorInput)) + 64;
}

static LowRankCapTrial low_rank_mesh_at_cap(const LowRankFixture *f, const int64_t *expected, bool pinned,
                                           size_t work_cap, size_t byte_cap)
{
    const size_t n = f->n, factor = n * f->rank, count = 2 * factor + n;
    const size_t output_bytes = n * sizeof *expected;
    const size_t encoding = low_rank_encoding_work(count);
    const size_t resident = low_rank_cap_resident(f) + count * (sizeof(MeshNumberInput) + sizeof(uint32_t)) +
                            sizeof(MeshLowRankInput) + sizeof(MeshNumericVectorInput);
    LowRankCapTrial trial = {.status = MESH_BUDGET, .stage = "encoding"};
    if (work_cap <= encoding || byte_cap < resident) return trial;

    MeshNumberInput *entries = calloc(count, sizeof *entries);
    uint32_t *magnitudes = malloc(count * sizeof *magnitudes);
    if (!entries || !magnitudes) exit(1);
    for (size_t i = 0; i < count; ++i) {
        const int64_t input = f->u[i]; /* Fixture storage is U, V, x in that order. */
        const int sign = input < 0 ? -1 : 1;
        magnitudes[i] = (uint32_t)(sign * input);
        if (input) entries[i].numerator = (MeshIntegerInput){sign, 1, &magnitudes[i]};
    }
    const MeshLowRankInput descriptor = {MESH_DOMAIN_Z, n, n, f->rank, entries, entries + factor, factor, factor};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Z, n, NULL, entries + 2 * factor};
    const MeshRequest apply = {.operation_id = "linear.apply"};
    MeshConfig config = mesh_config_default();
    /* Reserve the caller-side encoding upper bound before allowing Mesh
     * to spend the remaining shared budget on the public API stages. */
    config.budget.work_units = work_cap - encoding;
    config.budget.live_bytes = byte_cap;
    config.budget.resident_bytes = resident;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *operator = NULL, *vector = NULL, *result = NULL;
    MeshBlob blob = {0};
    trial.accounted = encoding;
    trial.peak = resident;
    trial.stage = "context";
    trial.status = mesh_context_create(&config, &ctx);
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "linear.low_rank@1", &descriptor, sizeof descriptor, &operator);
        if (trial.status == MESH_OK)
            trial.status = mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &vector);
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *inputs[] = {operator, vector};
        trial.stage = "apply";
        trial.status = pinned ? mesh_call_specialist(ctx, "S20.low_rank.apply.v1", &apply, inputs, 2, NULL, &result)
                              : mesh_call(ctx, &apply, inputs, 2, NULL, &result);
        trial.applying = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status != MESH_OK && result) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (blob.size != output_bytes || memcmp(blob.data, expected, output_bytes)) exit(2);
            trial.stage = "complete";
        } else if (blob.data || blob.size || blob._owned) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial.accounted += usage.charged_work;
        trial.peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || trial.peak > byte_cap || trial.accounted > work_cap ||
            usage.emitted_bytes != (trial.status == MESH_OK ? output_bytes : 0)) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(result);
        mesh_value_release(vector);
        mesh_value_release(operator);
        CHECK(mesh_context_destroy(ctx));
    }
    free(magnitudes);
    free(entries);
    return trial;
}

static size_t low_rank_mesh_minimum(const LowRankFixture *f, const int64_t *expected, bool pinned)
{
    size_t lo = 0, hi = UINT32_MAX;
    if (low_rank_mesh_at_cap(f, expected, pinned, hi, LOW_RANK_CAP_BYTES).status != MESH_OK) exit(2);
    while (hi - lo > 1) {
        const size_t mid = lo + (hi - lo) / 2;
        const LowRankCapTrial trial = low_rank_mesh_at_cap(f, expected, pinned, mid, LOW_RANK_CAP_BYTES);
        if (trial.status == MESH_OK) hi = mid;
        else lo = mid;
    }
    return hi;
}

static void low_rank_work_cap_case(size_t n, uint32_t seed)
{
    /* At most 64*2 products of three signed 5-bit magnitudes contribute
     * to any output; both fixed-width reference paths are exact in i64. */
    if (!n || n > LOW_RANK_CAP_DIMENSION) exit(2);
    const unsigned width = 5;
    const size_t rank = 2, factor = n * rank, count = 2 * factor + n;
    MatrixInput input = matrix_input(count);
    uint32_t state = seed;
    for (size_t i = 0; i < count; ++i) matrix_entry(input, i, width, matrix_word(&state), 0, i == 0);
    free(input.entries);
    free(input.magnitudes);
    const LowRankFixture f = {n, rank, input.raw, input.raw + factor, input.raw + 2 * factor};
    int64_t *expected = malloc(n * sizeof *expected);
    if (!expected) exit(1);
    low_rank_apply(&f, expected);
    const LowRankReferenceBound factored = low_rank_reference_bound(&f, false), dense = low_rank_reference_bound(&f, true);
    const size_t pinned_min = low_rank_mesh_minimum(&f, expected, true), routed_min = low_rank_mesh_minimum(&f, expected, false);
    size_t shared_work = pinned_min > routed_min ? pinned_min : routed_min;
    if (dense.work > shared_work) shared_work = dense.work;
    if (factored.work > shared_work) shared_work = factored.work;
    const size_t encoding = low_rank_encoding_work(count);
    BenchTimes samples = {0};
    LowRankCapTrial pinned = {.status = MESH_INTERNAL};
    LowRankCapTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, pinned, low_rank_mesh_at_cap(&f, expected, true, shared_work, LOW_RANK_CAP_BYTES)),
        MEASURE_TRIAL(samples.routed, routed, low_rank_mesh_at_cap(&f, expected, false, shared_work, LOW_RANK_CAP_BYTES)),
        MEASURE(samples.structured, checked2, low_rank_reference_at_cap(&f, false, expected, factored, shared_work, LOW_RANK_CAP_BYTES)),
        MEASURE(samples.explicit_job, checked3, low_rank_reference_at_cap(&f, true, expected, dense, shared_work, LOW_RANK_CAP_BYTES)));
    CHECK(pinned.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    uint64_t checksum = 0;
    for (size_t i = 0; i < n; ++i) checksum = checksum * 31 + (uint64_t)expected[i];
    print_times(&samples, true);
    printf("work_caps_low_rank n=%zu rank=%zu width=%u seed=%u model=mesh.work.v1 work_cap=%zu byte_cap=%d"
           " output=%zu_i64:%zu checksum=%" PRIu64 " factored=ok dense=ok direct=ok routed=ok"
           " factored_upper_work=%zu dense_upper_work=%zu factored_peak_bytes=%zu dense_peak_bytes=%zu"
           " encode_upper_work=%zu direct_min_work=%zu routed_min_work=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_apply_work=%zu direct_export_work=%zu routed_import_work=%zu routed_apply_work=%zu routed_export_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           n, rank, width, (unsigned)seed, shared_work, LOW_RANK_CAP_BYTES, n, n * sizeof *expected, checksum,
           factored.work, dense.work, factored.bytes, dense.bytes, encoding, pinned_min, routed_min,
           pinned.accounted - encoding, routed.accounted - encoding, pinned.importing, pinned.applying, pinned.exporting,
           routed.importing, routed.applying, routed.exporting, pinned.peak, routed.peak);
    bench_timing_next_row();

    size_t adjacent = shared_work - 1, probe_bytes = LOW_RANK_CAP_BYTES;
    const bool fixed = bench_fixed_limits(&adjacent, &probe_bytes);
    const LowRankCapTrial direct_refusal = low_rank_mesh_at_cap(&f, expected, true, adjacent, probe_bytes);
    const LowRankCapTrial routed_refusal = low_rank_mesh_at_cap(&f, expected, false, adjacent, probe_bytes);
    const MeshApiStatus factored_status = low_rank_reference_at_cap(&f, false, expected, factored, adjacent, probe_bytes);
    const MeshApiStatus dense_status = low_rank_reference_at_cap(&f, true, expected, dense, adjacent, probe_bytes);
    if (fixed) bench_finish_probe();
    if (!fixed && ((direct_refusal.status == MESH_BUDGET) != (pinned_min == shared_work) ||
        (routed_refusal.status == MESH_BUDGET) != (routed_min == shared_work) ||
        (factored_status == MESH_BUDGET) != (factored.work == shared_work) ||
        (dense_status == MESH_BUDGET) != (dense.work == shared_work))) exit(2);
    printf("work_caps_low_rank_adjacent n=%zu rank=%zu width=%u seed=%u work_cap=%zu byte_cap=%zu"
           " factored=%s dense=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           n, rank, width, (unsigned)seed, adjacent, probe_bytes,
           factored_status == MESH_OK ? "ok" : "budget", dense_status == MESH_OK ? "ok" : "budget",
           direct_refusal.status == MESH_OK ? "ok" : "budget", routed_refusal.status == MESH_OK ? "ok" : "budget",
           direct_refusal.stage, routed_refusal.stage);
    free(expected);
    free(input.raw);
}

static void run_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        low_rank_work_cap_case(16, seed);
        low_rank_work_cap_case(LOW_RANK_CAP_DIMENSION, seed);
    }
}
