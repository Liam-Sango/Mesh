enum { CSR_WORK_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { size_t work, bytes; } CsrWorkCap;
typedef struct {
    const MeshCsrInput *matrix;
    const MeshNumericVectorInput *vector;
    const int64_t *expected;
    size_t capacity;
} CsrWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, applying, exporting;
} CsrWorkTrial;

static size_t csr_work_resident(const CsrWorkCase *test)
{
    const MeshCsrInput *matrix = test->matrix;
    return sizeof *test + sizeof *matrix + sizeof *test->vector + sizeof(MeshRequest) +
           (matrix->rows + 1 + test->capacity) * sizeof(size_t) +
           (test->capacity + matrix->columns) * (sizeof(MeshNumberInput) + sizeof(uint32_t)) +
           matrix->rows * sizeof(int64_t);
}

static int64_t csr_work_integer(const MeshNumberInput *value)
{
    const MeshIntegerInput n = value->numerator;
    if (value->positive_infinity || value->denominator.sign || value->denominator.limb_count) exit(2);
    if (!n.sign && !n.limb_count) return 0;
    if ((n.sign != -1 && n.sign != 1) || n.limb_count != 1 || !n.limbs || !*n.limbs) exit(2);
    return (int64_t)n.sign * *n.limbs;
}

static void csr_work_check_layout(const CsrWorkCase *test)
{
    const MeshCsrInput *m = test->matrix;
    if (m->domain != MESH_DOMAIN_Z || !m->row_offsets ||
        (m->nnz && (!m->column_indices || !m->values)) ||
        m->row_offset_count != m->rows + 1 || m->column_index_count != m->nnz ||
        m->value_count != m->nnz || m->row_offsets[0] || m->row_offsets[m->rows] != m->nnz ||
        test->vector->domain != MESH_DOMAIN_Z || test->vector->length != m->columns ||
        test->vector->axis_ids || !test->vector->entries) exit(2);
    for (size_t i = 0; i < m->rows; ++i) {
        const size_t first = m->row_offsets[i], end = m->row_offsets[i + 1];
        if (first > end || end > m->nnz) exit(2);
        for (size_t k = first; k < end; ++k)
            if (m->column_indices[k] >= m->columns ||
                (k > first && m->column_indices[k - 1] >= m->column_indices[k])) exit(2);
    }
}

static CsrWorkCap csr_reference_cap(const CsrWorkCase *test, bool explicit)
{
    const MeshCsrInput *m = test->matrix;
    const size_t n = m->rows, p = m->columns, e = m->nnz, cells = n * p;
    const size_t output = n * sizeof(int64_t), point = p * sizeof(int64_t);
    /* §02 mesh.work.v1 source-level precharges. Both jobs check the
     * original CSR offsets/indices, decode signed integers and check the
     * input vector. Allow 32 units per row and 40 per nonzero for layout
     * validation, then 64 per typed entry including decode and storage.
     * A traversal visit allows 48 units for multiply/add, indexing,
     * control and data movement. Dense execution also charges every
     * zeroed byte and the CSR-to-dense scatter, including visiting
     * empty rows. Input and output copies/stores are byte-priced. */
    const size_t matrix = explicit ? cells * sizeof(int64_t) : 0;
    const size_t work = 256 + 32 * n + 40 * e + 64 * (p + e) + point + output +
                        (explicit ? matrix + 32 * n + 48 * (e + cells) : 32 * n + 48 * e);
    return (CsrWorkCap){work, csr_work_resident(test) + matrix + point + output + 256};
}

static MeshApiStatus csr_reference_at_cap(const CsrWorkCase *test, bool explicit, CsrWorkCap bound, CsrWorkCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    csr_work_check_layout(test);
    const MeshCsrInput *m = test->matrix;
    const size_t n = m->rows, p = m->columns;
    int64_t *point = malloc((p + n) * sizeof *point);
    int64_t *dense = explicit ? calloc(n * p, sizeof *dense) : NULL;
    if (!point || (explicit && !dense)) exit(1);
    int64_t *output = point + p;
    for (size_t j = 0; j < p; ++j) point[j] = csr_work_integer(&test->vector->entries[j]);
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t k = m->row_offsets[i]; k < m->row_offsets[i + 1]; ++k) {
            const int64_t value = csr_work_integer(&m->values[k]);
            const size_t column = m->column_indices[k];
            if (!value) exit(2);
            if (explicit) dense[i * p + column] = value;
            else sum += value * point[column];
        }
        if (explicit)
            for (size_t j = 0; j < p; ++j) sum += dense[i * p + j] * point[j];
        output[i] = sum;
    }
    if (memcmp(output, test->expected, n * sizeof *output)) exit(2);
    free(dense);
    free(point);
    return MESH_OK;
}

static CsrWorkTrial csr_mesh_at_cap(const CsrWorkCase *test, bool pinned, CsrWorkCap cap)
{
    const MeshRequest request = {.operation_id = "linear.apply"};
    const size_t bytes = test->matrix->rows * sizeof *test->expected;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = csr_work_resident(test);
    config.budget.output_bytes = bytes;
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *vector = NULL, *answer = NULL;
    MeshBlob blob = {0};
    CsrWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "linear.csr@1", test->matrix, sizeof *test->matrix, &matrix);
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
        trial.status = pinned ? mesh_call_specialist(ctx, "S21.csr.apply.v1", &request, operands, 2, NULL, &value)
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

static size_t csr_mesh_minimum(const CsrWorkCase *test, bool pinned, CsrWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(csr_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (csr_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void csr_cap_adjacent(const char *label, const CsrWorkCase *test, CsrWorkCap cap,
                             CsrWorkCap sparse, CsrWorkCap dense, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CsrWorkTrial direct = csr_mesh_at_cap(test, true, cap);
    const CsrWorkTrial routed = csr_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = csr_reference_at_cap(test, false, sparse, cap);
    const MeshApiStatus b = csr_reference_at_cap(test, true, dense, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_csr_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " sparse=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void csr_work_cap_case(size_t rows, size_t columns, size_t support, unsigned width, uint32_t seed)
{
    /* The bounded shapes use signed one-limb values. Even a full dense
     * row of 173 products of two 7-bit magnitudes fits in signed i64. */
    if (rows < 2 || rows > 97 || columns < support || columns > 173 || !support || !width || width > 7) exit(2);
    const size_t capacity = rows * support;
    MatrixInput input = matrix_input(capacity + columns);
    size_t *offsets = malloc((rows + 1 + capacity) * sizeof *offsets);
    int64_t *expected = calloc(rows, sizeof *expected);
    if (!offsets || !expected) exit(1);
    size_t *indices = offsets + rows + 1, nnz = 0;
    uint32_t state = seed;
    for (size_t r = 0; r < rows; ++r) {
        offsets[r] = nnz;
        const size_t used = r < 2 ? r : (matrix_word(&state) >> 12) % (support + 1);
        for (size_t j = 0; j < used; ++j) {
            const size_t start = j * columns / used, finish = (j + 1) * columns / used;
            indices[nnz] = start + (matrix_word(&state) >> 16) % (finish - start);
            matrix_entry(input, nnz, width, matrix_word(&state), 1, nnz == 0);
            ++nnz;
        }
    }
    offsets[rows] = nnz;
    for (size_t j = 0; j < columns; ++j) matrix_entry(input, capacity + j, width, matrix_word(&state), 0, j == 0);
    /* Independent column-wise scatter uses the original signed magnitudes,
     * while both references deserialize and traverse rows. */
    for (size_t j = 0; j < columns; ++j)
        for (size_t i = 0; i < rows; ++i)
            for (size_t k = offsets[i]; k < offsets[i + 1]; ++k)
                if (indices[k] == j) expected[i] += input.raw[k] * input.raw[capacity + j];
    free(input.raw);
    const MeshCsrInput matrix = {MESH_DOMAIN_Z, rows, columns, nnz, offsets, indices, rows + 1, nnz, input.entries, nnz};
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Z, columns, NULL, input.entries + capacity};
    const CsrWorkCase test = {&matrix, &vector, expected, capacity};
    const CsrWorkCap sparse = csr_reference_cap(&test, false), dense = csr_reference_cap(&test, true);
    const CsrWorkCap search = {UINT32_MAX, CSR_WORK_SEARCH_BYTES};
    const size_t direct_work = csr_mesh_minimum(&test, true, search, false);
    const size_t routed_work = csr_mesh_minimum(&test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_work, routed_work),
                                           recurrence_cap_max(sparse.work, dense.work));
    const CsrWorkCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = csr_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = csr_mesh_minimum(&test, false, fixed_work, true);
    const CsrWorkCap cap = {work, recurrence_cap_max(recurrence_cap_max(direct_bytes, routed_bytes),
                                                     recurrence_cap_max(sparse.bytes, dense.bytes))};
    BenchTimes samples = {0};
    CsrWorkTrial direct = {.status = MESH_INTERNAL};
    CsrWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, csr_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, csr_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, csr_reference_at_cap(&test, false, sparse, cap)),
        MEASURE(samples.explicit_job, checked3, csr_reference_at_cap(&test, true, dense, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    uint64_t checksum = 0;
    for (size_t i = 0; i < rows; ++i) checksum = checksum * 31 + (uint64_t)expected[i];
    char label[144];
    snprintf(label, sizeof label, "rows=%zu columns=%zu support_cap=%zu nnz=%zu width=%u seed=%u",
             rows, columns, support, nnz, width, (unsigned)seed);
    print_times(&samples, true);
    printf("work_caps_csr %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=%zu_i64:%zu checksum=%" PRIu64
           " sparse=ok explicit=ok direct=ok routed=ok sparse_upper_work=%zu explicit_upper_work=%zu"
           " sparse_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_apply_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_apply_work=%zu routed_export_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, rows, rows * sizeof *expected, checksum, sparse.work, dense.work, sparse.bytes, dense.bytes,
           direct_work, routed_work, CSR_WORK_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.applying, direct.exporting, routed.importing, routed.applying, routed.exporting,
           direct.peak, routed.peak);
    bench_timing_next_row();
    csr_cap_adjacent(label, &test, cap, sparse, dense, false);
    csr_cap_adjacent(label, &test, cap, sparse, dense, true);
    free(expected);
    free(offsets);
    free(input.magnitudes);
    free(input.entries);
}

static void run_csr_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        csr_work_cap_case(7, 13, 4, 4, seed);
        csr_work_cap_case(31, 23, 5, 5, seed);
        csr_work_cap_case(97, 173, 3, 7, seed);
    }
}
