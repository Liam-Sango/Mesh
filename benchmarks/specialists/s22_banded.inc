enum { BANDED_WORK_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { size_t work, bytes; } BandedWorkCap;
typedef struct {
    const MeshBandedInput *matrix;
    const MeshNumericVectorInput *vector;
    const int64_t *expected;
} BandedWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, applying, exporting;
} BandedWorkTrial;

static size_t banded_work_resident(const BandedWorkCase *test)
{
    const size_t n = test->matrix->dimension, count = test->matrix->value_count + n;
    return sizeof *test + sizeof *test->matrix + sizeof *test->vector + sizeof(MeshRequest) +
           count * (sizeof(MeshNumberInput) + sizeof(uint32_t)) + n * sizeof(int64_t);
}

static BandedWorkCap banded_reference_cap(const BandedWorkCase *test, bool explicit)
{
    const size_t n = test->matrix->dimension, slots = test->matrix->value_count;
    const size_t unpacked = (slots + n) * sizeof(int64_t), output = n * sizeof(int64_t), cells = n * n;
    const size_t dense = explicit ? cells * sizeof(int64_t) : 0;
    /* §02 mesh.work.v1 source-level ceilings. Both references unpack
     * the original signed entries and check every padding slot. Allow
     * 80 units per typed slot/vector element for fixed-width validation,
     * index and loop control, plus writes by byte. The banded traversal
     * clips each row and permits 48 units per visited diagonal for data
     * movement, multiply/add and control. Dense construction visits and
     * writes every cell, even outside the band, then scans every cell
     * during apply. Allow 40 units per cell to construct and 48 to apply. */
    const size_t parsing = 256 + 80 * (slots + n) + 32 * n + unpacked;
    const size_t applying = explicit ? 88 * cells + 64 * n + dense : 48 * slots + 32 * n;
    return (BandedWorkCap){parsing + applying + output,
                           banded_work_resident(test) + unpacked + output + dense + 256};
}

static MeshApiStatus banded_reference_at_cap(const BandedWorkCase *test, bool explicit,
                                             BandedWorkCap bound, BandedWorkCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const MeshBandedInput *matrix = test->matrix;
    const MeshNumericVectorInput *vec = test->vector;
    const size_t n = matrix->dimension, lower = matrix->lower, upper = matrix->upper;
    const size_t width = lower + upper + 1, slots = n * width;
    if (!n || lower >= n || upper >= n || !matrix->values || matrix->value_count != slots ||
        matrix->domain != MESH_DOMAIN_Z || vec->domain != MESH_DOMAIN_Z ||
        !vec->entries || vec->axis_ids || vec->length != n) exit(2);
    int64_t *values = malloc((slots + 2 * n) * sizeof *values);
    if (!values) exit(1);
    int64_t *point = values + slots, *output = point + n;
    for (size_t row = 0; row < n; ++row) {
        point[row] = csr_work_integer(&vec->entries[row]);
        for (size_t k = 0; k < width; ++k) {
            const size_t i = row * width + k;
            values[i] = csr_work_integer(&matrix->values[i]);
            if ((row + k < lower || row + k >= n + lower) && values[i]) exit(2);
        }
    }
    const BandedFixture fixture = {n, lower, upper, values, point};
    if (explicit) {
        int64_t *dense = malloc(n * n * sizeof *dense);
        if (!dense) exit(1);
        banded_dense(&fixture, dense);
        dense_apply(dense, point, n, output);
        free(dense);
    } else {
        banded_apply(&fixture, output);
    }
    if (memcmp(output, test->expected, n * sizeof *output)) exit(2);
    free(values);
    return MESH_OK;
}

static BandedWorkTrial banded_mesh_at_cap(const BandedWorkCase *test, bool pinned, BandedWorkCap cap)
{
    const MeshRequest request = {.operation_id = "linear.apply"};
    const size_t bytes = test->matrix->dimension * sizeof *test->expected;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = banded_work_resident(test);
    config.budget.output_bytes = bytes;
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *vector = NULL, *answer = NULL;
    MeshBlob blob = {0};
    BandedWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "linear.banded@1", test->matrix, sizeof *test->matrix, &matrix);
        if (trial.status != MESH_OK && matrix) exit(2);
        if (trial.status == MESH_OK) {
            trial.status = mesh_value_import(ctx, "vector.number@1", test->vector, sizeof *test->vector, &vector);
            if (trial.status != MESH_OK && vector) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {matrix, vector};
        MeshValue *value = matrix;
        trial.stage = "apply";
        trial.status = pinned ? mesh_call_specialist(ctx, "S22.banded.apply.v1", &request, operands, 2, NULL, &value)
                              : mesh_call(ctx, &request, operands, 2, NULL, &value);
        trial.applying = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != matrix) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, answer, "array/row-major-i64", NULL, 0, &blob);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (blob.size != bytes || memcmp(blob.data, test->expected, bytes)) exit(2);
            trial.stage = "complete";
        } else if (blob.data || blob.size || blob._owned) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? bytes : 0)) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(answer);
        mesh_value_release(vector);
        mesh_value_release(matrix);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t banded_mesh_minimum(const BandedWorkCase *test, bool pinned, BandedWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(banded_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (banded_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void banded_cap_adjacent(const char *label, const BandedWorkCase *test, BandedWorkCap cap,
                                BandedWorkCap band, BandedWorkCap dense, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const BandedWorkTrial direct = banded_mesh_at_cap(test, true, cap);
    const BandedWorkTrial routed = banded_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = banded_reference_at_cap(test, false, band, cap);
    const MeshApiStatus b = banded_reference_at_cap(test, true, dense, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_banded_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " banded=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void banded_work_cap_case(size_t n, size_t lower, size_t upper, unsigned width, uint32_t seed)
{
    /* At most 192 products of two signed 6-bit magnitudes can contribute
     * to each result in even the dense representation. */
    if (!n || n > 192 || lower >= n || upper >= n || !width || width > 6) exit(2);
    const size_t band = lower + upper + 1, slots = n * band;
    MatrixInput input = matrix_input(slots + n);
    int64_t *expected = calloc(n, sizeof *expected);
    if (!expected) exit(1);
    uint32_t state = seed;
    for (size_t row = 0; row < n; ++row)
        for (size_t k = 0; k < band; ++k)
            if (row + k >= lower && row + k < n + lower)
                matrix_entry(input, row * band + k, width, matrix_word(&state), 1, row == 0 && k == lower);
    for (size_t j = 0; j < n; ++j) matrix_entry(input, slots + j, width, matrix_word(&state), 0, j == 0);
    /* Independent column scatter uses signed coordinate differences and
     * the original signed data, while both references deserialize rows. */
    for (size_t col = 0; col < n; ++col)
        for (size_t row = 0; row < n; ++row) {
            const int64_t delta = (int64_t)col - (int64_t)row;
            if (delta >= -(int64_t)lower && delta <= (int64_t)upper)
                expected[row] += input.raw[row * band + (size_t)(delta + (int64_t)lower)] * input.raw[slots + col];
        }
    free(input.raw);
    const MeshBandedInput matrix = {MESH_DOMAIN_Z, n, lower, upper, input.entries, slots};
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Z, n, NULL, input.entries + slots};
    const BandedWorkCase test = {&matrix, &vector, expected};
    const BandedWorkCap band_bound = banded_reference_cap(&test, false), dense = banded_reference_cap(&test, true);
    const BandedWorkCap search = {UINT32_MAX, BANDED_WORK_SEARCH_BYTES};
    const size_t direct_work = banded_mesh_minimum(&test, true, search, false);
    const size_t routed_work = banded_mesh_minimum(&test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_work, routed_work),
                                           recurrence_cap_max(band_bound.work, dense.work));
    const BandedWorkCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = banded_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = banded_mesh_minimum(&test, false, fixed_work, true);
    const BandedWorkCap cap = {work, recurrence_cap_max(recurrence_cap_max(direct_bytes, routed_bytes),
                                                        recurrence_cap_max(band_bound.bytes, dense.bytes))};
    BenchTimes samples = {0};
    BandedWorkTrial direct = {.status = MESH_INTERNAL};
    BandedWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, banded_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, banded_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, banded_reference_at_cap(&test, false, band_bound, cap)),
        MEASURE(samples.explicit_job, checked3, banded_reference_at_cap(&test, true, dense, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    uint64_t checksum = 0;
    for (size_t i = 0; i < n; ++i) checksum = checksum * 31 + (uint64_t)expected[i];
    char label[140];
    snprintf(label, sizeof label, "n=%zu lower=%zu upper=%zu slots=%zu width=%u seed=%u",
             n, lower, upper, slots, width, (unsigned)seed);
    print_times(&samples, true);
    printf("work_caps_banded %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=%zu_i64:%zu checksum=%" PRIu64
           " banded=ok explicit=ok direct=ok routed=ok banded_upper_work=%zu explicit_upper_work=%zu"
           " banded_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_apply_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_apply_work=%zu routed_export_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, n, n * sizeof *expected, checksum, band_bound.work, dense.work, band_bound.bytes, dense.bytes,
           direct_work, routed_work, BANDED_WORK_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.applying, direct.exporting, routed.importing, routed.applying, routed.exporting,
           direct.peak, routed.peak);
    bench_timing_next_row();
    banded_cap_adjacent(label, &test, cap, band_bound, dense, false);
    banded_cap_adjacent(label, &test, cap, band_bound, dense, true);
    free(expected);
    free(input.magnitudes);
    free(input.entries);
}

static void run_banded_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        banded_work_cap_case(9, 2, 1, 4, seed);
        banded_work_cap_case(27, 3, 1, 5, seed);
        banded_work_cap_case(192, 1, 0, 6, seed);
    }
}
