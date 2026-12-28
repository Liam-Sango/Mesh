enum { LOW_RANK_MAX = 4, MATRIX_APPLY_BYTES = 4 * 1024 * 1024 };

typedef struct {
    size_t n, rank;
    const int64_t *u, *v, *x;
} LowRankFixture;

static void low_rank_apply(const void *fixture, int64_t *result)
{
    const LowRankFixture *f = fixture;
    const size_t n = f->n, rank = f->rank;
    int64_t inner[LOW_RANK_MAX] = {0};
    for (size_t j = 0; j < n; ++j)
        for (size_t k = 0; k < rank; ++k)
            inner[k] += f->v[j * rank + k] * f->x[j];
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t k = 0; k < rank; ++k)
            sum += f->u[i * rank + k] * inner[k];
        result[i] = sum;
    }
}

static void low_rank_dense(const void *fixture, int64_t *matrix)
{
    const LowRankFixture *f = fixture;
    const size_t n = f->n, rank = f->rank;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            int64_t entry = 0;
            for (size_t k = 0; k < rank; ++k)
                entry += f->u[i * rank + k] * f->v[j * rank + k];
            matrix[i * n + j] = entry;
        }
}

static void dense_apply(const int64_t *matrix, const int64_t *x, size_t n, int64_t *result)
{
    for (size_t i = 0; i < n; ++i) {
        int64_t sum = 0;
        for (size_t j = 0; j < n; ++j)
            sum += matrix[i * n + j] * x[j];
        result[i] = sum;
    }
}

typedef void (*MatrixOracle)(const void *, int64_t *);
typedef struct {
    const char *description, *specialist;
    const void *fixture;
    const int64_t *x;
    size_t n, input_bytes, mesh_input_bytes, structured_scratch;
    double construction, import;
    MatrixOracle structured, build_dense;
} MatrixCase;

static MeshContext *matrix_context(size_t mesh_input_bytes, size_t n)
{
    if (mesh_input_bytes >= MATRIX_APPLY_BYTES)
        exit(1);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = MATRIX_APPLY_BYTES - mesh_input_bytes;
    config.budget.output_bytes = 3 * REPS * n * sizeof(int64_t) + 4096;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    return ctx;
}

static void compare_apply(MeshContext *ctx, MeshValue *operator, MeshValue *vector, const MatrixCase *c)
{
    const size_t n = c->n, output_bytes = n * sizeof(int64_t);
    const size_t dense_bytes = n * n * sizeof(int64_t);
    const size_t dense_peak = c->input_bytes + dense_bytes + output_bytes;
    const size_t structured_peak = c->input_bytes + output_bytes + c->structured_scratch;
    int64_t *expected = malloc(output_bytes), *actual = malloc(output_bytes);
    if (!expected || !actual)
        exit(1);
    c->structured(c->fixture, expected);
    int64_t checksum = 0;
    for (size_t i = 0; i < n; ++i)
        checksum += expected[i];

    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo operator_info, vector_info;
    CHECK(mesh_value_describe(operator, &operator_info));
    CHECK(mesh_value_describe(vector, &vector_info));

    const MeshValue *args[] = {operator, vector};
    const MeshRequest apply = {.operation_id = "linear.apply"};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId inputs[2], out;
    double t0 = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &inputs[0]));
    CHECK(mesh_graph_input(graph, 1, &inputs[1]));
    CHECK(mesh_graph_add(graph, &apply, inputs, 2, &out));
    CHECK(mesh_graph_set_outputs(graph, &out, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 2, NULL, &plan));
    const double planning = now() - t0;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);

    double conventional[REPS], construction_dense[REPS], apply_dense[REPS], calls[3][REPS], decode[3][REPS];
    size_t work[3] = {0};
    for (size_t i = 0; i < REPS; ++i) {
        t0 = now();
        c->structured(c->fixture, actual);
        conventional[i] = now() - t0;
        if (memcmp(actual, expected, output_bytes)) exit(2);
        if (dense_peak <= MATRIX_APPLY_BYTES) {
            t0 = now();
            int64_t *matrix = malloc(dense_bytes);
            if (!matrix) exit(1);
            c->build_dense(c->fixture, matrix);
            construction_dense[i] = now() - t0;
            t0 = now();
            dense_apply(matrix, c->x, n, actual);
            apply_dense[i] = now() - t0;
            if (memcmp(actual, expected, output_bytes)) exit(2);
            free(matrix);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *result = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            t0 = now();
            if (method == 0) CHECK(mesh_call_specialist(ctx, c->specialist, &apply, args, 2, NULL, &result));
            else if (method == 1) CHECK(mesh_call(ctx, &apply, args, 2, NULL, &result));
            else CHECK(mesh_plan_run(ctx, plan, args, 2, &result, 1));
            calls[method][i] = now() - t0;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            MeshBlob blob = {0};
            t0 = now();
            CHECK(mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob));
            decode[method][i] = now() - t0;
            if (blob.size != output_bytes || memcmp(blob.data, expected, output_bytes)) exit(2);
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
        }
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    if (usage.peak_bytes > MATRIX_APPLY_BYTES - c->mesh_input_bytes || structured_peak > MATRIX_APPLY_BYTES)
        exit(2);
    printf("%s logical_cells=%zu input_bytes=%zu stored_bytes=%zu "
           "peak_bytes=%zu mesh_input_bytes=%zu structured_peak_bytes=%zu explicit_required_bytes=%zu cap_bytes=%d "
           "output=%zu_i64:%zu checksum=%lld construction_us=%.3f import_us=%.3f plan_us=%.3f "
           "import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           c->description, n * n, c->input_bytes, operator_info.stored_bytes + vector_info.stored_bytes,
           usage.peak_bytes, c->mesh_input_bytes, structured_peak, dense_peak, MATRIX_APPLY_BYTES, n, output_bytes,
           (long long)checksum, c->construction * 1e6, c->import * 1e6, planning * 1e6, import_work, planning_work,
           work[0], work[1], work[2]);
    report("structured", conventional);
    if (dense_peak <= MATRIX_APPLY_BYTES) {
        report("dense_construction", construction_dense);
        report("dense_apply", apply_dense);
    } else {
        printf(" dense=refused_by_byte_cap");
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *exports[] = {"direct_export", "routed_export", "reuse_export"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], calls[method]);
        report(exports[method], decode[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    free(actual);
    free(expected);
}

typedef struct {
    int64_t *raw;
    uint32_t *magnitudes;
    MeshNumberInput *entries;
} MatrixInput;

static MatrixInput matrix_input(size_t count)
{
    MatrixInput input = {calloc(count, sizeof *input.raw), malloc(count * sizeof *input.magnitudes),
                         calloc(count, sizeof *input.entries)};
    if (!input.raw || !input.magnitudes || !input.entries)
        exit(1);
    return input;
}

static uint32_t matrix_word(uint32_t *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static void matrix_entry(MatrixInput input, size_t i, unsigned width, uint32_t word, int nonzero, int full_width)
{
    const uint32_t max = (UINT32_C(1) << width) - 1;
    const uint32_t bits = word >> 16;
    uint32_t magnitude = nonzero ? 1 + bits % max : bits & max;
    if (full_width)
        magnitude = (max + 1) / 2;
    input.magnitudes[i] = magnitude;
    if (magnitude) {
        const int sign = word & 128u ? -1 : 1;
        input.raw[i] = sign * (int64_t)magnitude;
        input.entries[i].numerator = (MeshIntegerInput){sign, 1, &input.magnitudes[i]};
    }
}

static void matrix_assign(MatrixInput input, size_t i, int64_t value)
{
    if (value > UINT32_MAX || value < -(int64_t)UINT32_MAX)
        exit(2);
    input.raw[i] = value;
    input.magnitudes[i] = (uint32_t)(value < 0 ? -value : value);
    input.entries[i].numerator = value
        ? (MeshIntegerInput){value < 0 ? -1 : 1, 1, input.magnitudes + i} : (MeshIntegerInput){0};
}

static void release_matrix_input(MatrixInput input)
{
    free(input.entries);
    free(input.magnitudes);
    free(input.raw);
}

static void run_matrix_case(MatrixCase *c, MatrixInput input, size_t matrix_coeffs,
                            const char *format, const void *descriptor, size_t descriptor_size)
{
    const MeshNumericVectorInput point = {MESH_DOMAIN_Z, c->n, NULL, input.entries + matrix_coeffs};
    c->mesh_input_bytes = c->input_bytes +
                          (matrix_coeffs + c->n) * (sizeof *input.magnitudes + sizeof *input.entries);
    MeshContext *ctx = matrix_context(c->mesh_input_bytes, c->n);
    MeshValue *operator = NULL, *vector = NULL;
    const double t0 = now();
    CHECK(mesh_value_import(ctx, format, descriptor, descriptor_size, &operator));
    CHECK(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &vector));
    c->import = now() - t0;
    free(input.entries);
    free(input.magnitudes);
    compare_apply(ctx, operator, vector, c);
    mesh_value_release(vector);
    mesh_value_release(operator);
    CHECK(mesh_context_destroy(ctx));
    free(input.raw);
}

static void low_rank_case(size_t n, size_t rank, unsigned width, uint32_t seed)
{
    const size_t factor = n * rank, count = 2 * factor + n;
    const double t0 = now();
    MatrixInput input = matrix_input(count);
    uint32_t state = seed;
    for (size_t i = 0; i < count; ++i)
        matrix_entry(input, i, width, matrix_word(&state), 0, i == 0);
    const double construction = now() - t0;
    const LowRankFixture f = {n, rank, input.raw, input.raw + factor, input.raw + 2 * factor};
    const MeshLowRankInput model = {MESH_DOMAIN_Z, n, n, rank, input.entries, input.entries + factor, factor, factor};
    char label[128];
    snprintf(label, sizeof label, "low_rank n=%zu rank=%zu width=%u seed=%u", n, rank, width, (unsigned)seed);
    MatrixCase c = {label, "S20", &f, f.x, n, count * sizeof *input.raw, 0, LOW_RANK_MAX * sizeof(int64_t),
                    construction, 0, low_rank_apply, low_rank_dense};
    run_matrix_case(&c, input, 2 * factor, "linear.low_rank@1", &model, sizeof model);
}

typedef struct {
    size_t n;
    const size_t *offsets, *columns;
    const int64_t *values, *x;
} CsrFixture;

static void csr_apply(const void *fixture, int64_t *result)
{
    const CsrFixture *f = fixture;
    for (size_t row = 0; row < f->n; ++row) {
        int64_t sum = 0;
        for (size_t k = f->offsets[row]; k < f->offsets[row + 1]; ++k)
            sum += f->values[k] * f->x[f->columns[k]];
        result[row] = sum;
    }
}

static void csr_dense(const void *fixture, int64_t *matrix)
{
    const CsrFixture *f = fixture;
    memset(matrix, 0, f->n * f->n * sizeof *matrix);
    for (size_t row = 0; row < f->n; ++row)
        for (size_t k = f->offsets[row]; k < f->offsets[row + 1]; ++k)
            matrix[row * f->n + f->columns[k]] = f->values[k];
}

static void csr_case(size_t n, size_t support, unsigned width, uint32_t seed)
{
    const size_t nnz = n * support, count = nnz + n;
    const double t0 = now();
    MatrixInput input = matrix_input(count);
    size_t *offsets = malloc((n + 1) * sizeof *offsets), *columns = malloc(nnz * sizeof *columns);
    if (!offsets || !columns)
        exit(1);
    uint32_t state = seed;
    for (size_t row = 0; row < n; ++row) {
        offsets[row] = row * support;
        for (size_t k = 0; k < support; ++k) {
            const size_t first = k * n / support, end = (k + 1) * n / support;
            const size_t index = offsets[row] + k;
            columns[index] = first + (matrix_word(&state) >> 16) % (end - first);
            matrix_entry(input, index, width, matrix_word(&state), 1, index == 0);
        }
    }
    offsets[n] = nnz;
    for (size_t i = nnz; i < count; ++i)
        matrix_entry(input, i, width, matrix_word(&state), 0, 0);
    const double construction = now() - t0;
    const size_t bytes = count * sizeof *input.raw + (n + 1 + nnz) * sizeof *columns;
    const CsrFixture f = {n, offsets, columns, input.raw, input.raw + nnz};
    const MeshCsrInput model = {MESH_DOMAIN_Z, n, n, nnz, offsets, columns, n + 1, nnz, input.entries, nnz};
    char label[128];
    snprintf(label, sizeof label, "csr n=%zu support=%zu width=%u seed=%u", n, support, width, (unsigned)seed);
    MatrixCase c = {label, "S21", &f, f.x, n, bytes, 0, 0, construction, 0, csr_apply, csr_dense};
    run_matrix_case(&c, input, nnz, "linear.csr@1", &model, sizeof model);
    free(columns);
    free(offsets);
}

typedef struct {
    size_t n, lower, upper;
    const int64_t *values, *x;
} BandedFixture;

static void banded_apply(const void *fixture, int64_t *result)
{
    const BandedFixture *f = fixture;
    const size_t band = f->lower + f->upper + 1;
    for (size_t row = 0; row < f->n; ++row) {
        const size_t first = row < f->lower ? f->lower - row : 0;
        const size_t end = row + f->upper < f->n ? band : f->n + f->lower - row;
        int64_t sum = 0;
        for (size_t diag = first; diag < end; ++diag)
            sum += f->values[row * band + diag] * f->x[row + diag - f->lower];
        result[row] = sum;
    }
}

static void banded_dense(const void *fixture, int64_t *matrix)
{
    const BandedFixture *f = fixture;
    const size_t band = f->lower + f->upper + 1;
    for (size_t row = 0; row < f->n; ++row)
        for (size_t col = 0; col < f->n; ++col)
            matrix[row * f->n + col] = row <= col + f->lower && col <= row + f->upper
                ? f->values[row * band + col + f->lower - row] : 0;
}

static void banded_case(size_t n, size_t lower, unsigned width, uint32_t seed)
{
    const size_t upper = lower - 1, band = lower + upper + 1, coeffs = n * band, count = coeffs + n;
    const double t0 = now();
    MatrixInput input = matrix_input(count);
    uint32_t state = seed;
    for (size_t row = 0; row < n; ++row)
        for (size_t diag = 0; diag < band; ++diag)
            if (row + diag >= lower && row + diag < n + lower)
                matrix_entry(input, row * band + diag, width, matrix_word(&state), 1, row == 0 && diag == lower);
    for (size_t i = coeffs; i < count; ++i)
        matrix_entry(input, i, width, matrix_word(&state), 0, 0);
    const double construction = now() - t0;
    const BandedFixture f = {n, lower, upper, input.raw, input.raw + coeffs};
    const MeshBandedInput model = {MESH_DOMAIN_Z, n, lower, upper, input.entries, coeffs};
    char label[128];
    snprintf(label, sizeof label, "banded n=%zu lower=%zu upper=%zu width=%u seed=%u",
             n, lower, upper, width, (unsigned)seed);
    MatrixCase c = {label, "S22", &f, f.x, n, count * sizeof *input.raw, 0, 0, construction, 0,
                    banded_apply, banded_dense};
    run_matrix_case(&c, input, coeffs, "linear.banded@1", &model, sizeof model);
}

/* The active axes form a suffix. They are divided into disjoint signed OR
 * clauses, and those clauses are conjoined. */
static int64_t bdd_total(const void *fixture, size_t n, size_t count)
{
    const int64_t *clauses = fixture;
    int64_t result = INT64_C(1) << (n - (size_t)clauses[0]);
    for (size_t j = 0; j < count; ++j)
        result *= (INT64_C(1) << clauses[1 + 2 * j]) - 1;
    return result;
}

static int64_t bdd_enumeration(const void *fixture, size_t n, size_t count)
{
    const int64_t *clauses = fixture;
    int64_t accepted = 0;
    for (uint64_t point = 0; point < (UINT64_C(1) << n); ++point) {
        uint64_t tail = point >> (n - (size_t)clauses[0]);
        size_t satisfied = 0;
        for (size_t j = 0; j < count; ++j) {
            const size_t length = (size_t)clauses[1 + 2 * j];
            const uint64_t mask = (UINT64_C(1) << length) - 1;
            const uint64_t negatives = (uint64_t)clauses[2 + 2 * j];
            satisfied += ((tail ^ negatives) & mask) != 0;
            tail >>= length;
        }
        accepted += satisfied == count;
    }
    return accepted;
}

static void bdd_case(size_t n, size_t active, size_t clause_cap, uint32_t seed)
{
    enum { MAX_AXES = 60, BDD_BYTES = 4 * 1024 * 1024 };
    uint64_t axes[MAX_AXES];
    MeshBddNode nodes[MAX_AXES];
    int64_t clauses[1 + 2 * MAX_AXES];
    uint32_t state = seed;
    size_t clause_count = 0;
    double t0 = now();
    clauses[0] = (int64_t)active;
    for (size_t left = active; left > 0;) {
        const size_t limit = left < clause_cap ? left : clause_cap;
        const size_t length = clause_count == 0 ? limit : 1 + (matrix_word(&state) >> 16) % limit;
        const uint32_t mask = (UINT32_C(1) << length) - 1;
        clauses[1 + 2 * clause_count] = (int64_t)length;
        clauses[2 + 2 * clause_count] = (matrix_word(&state) >> 16) & mask;
        ++clause_count;
        left -= length;
    }
    const size_t bytes = n * sizeof *axes + active * sizeof *nodes + (1 + 2 * clause_count) * sizeof *clauses;
    size_t level = n, count = 0, next_clause = 1;
    for (size_t j = clause_count; j > 0; --j) {
        const size_t base = 1 + 2 * (j - 1), length = (size_t)clauses[base];
        const uint64_t negatives = (uint64_t)clauses[base + 1];
        size_t next_literal = 0;
        for (size_t k = length; k > 0; --k) {
            const int negated = (negatives >> (k - 1)) & 1;
            nodes[count] = (MeshBddNode){--level, negated ? next_clause : next_literal,
                                         negated ? next_literal : next_clause};
            next_literal = count + 2;
            ++count;
        }
        next_clause = next_literal;
    }
    for (size_t i = 0; i < n; ++i)
        axes[i] = UINT64_C(1000) + 7 * i;
    const double construction = now() - t0;
    const MeshBddInput model = {n, count, next_clause, axes, nodes};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = BDD_BYTES - bytes;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshValue *value = NULL;
    t0 = now();
    CHECK(mesh_value_import(ctx, "bool.robdd@1", &model, sizeof model, &value));
    const double import = now() - t0;
    char label[160];
    snprintf(label, sizeof label,
             "bdd n=%zu support=%zu clause_cap=%zu clauses=%zu nodes=%zu width=1 seed=%u logical=2^%zu",
             n, active, clause_cap, clause_count, count, (unsigned)seed, n);
    const ScalarCase c = {label, "S32", {"constraints.count", NULL, 0}, clauses, n, clause_count, bytes, BDD_BYTES,
                          sizeof(int64_t), construction, import, bdd_total, n <= 16 ? bdd_enumeration : NULL, NULL, 0};
    compare_scalar(ctx, value, &c);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}
