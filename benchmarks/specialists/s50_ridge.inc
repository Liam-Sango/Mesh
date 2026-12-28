enum { RIDGE_CAP_ROWS = 5, RIDGE_CAP_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct {
    MeshRidgeDesignInput model;
    RidgeFixture fixture;
    size_t resident, output_bytes, lengths[WOODBURY_SOLVE_N];
    uint32_t target_scale;
    char expected[WOODBURY_SOLVE_N][CANONICAL_BYTES];
} RidgeSolveCase;

static WoodburySolveVector ridge_cap_reduced(const RidgeSolveCase *test)
{
    const RidgeFixture *f = &test->fixture;
    const size_t n = f->rows, m = f->cols, r = f->rank;
    WoodburySolveMatrix gu = {0}, gv = {0}, normal = {0};
    int64_t rhs[WOODBURY_SOLVE_R] = {0}, projected[WOODBURY_SOLVE_R];
    for (size_t i = 0; i < r; ++i) {
        for (size_t k = 0; k < n; ++k) {
            rhs[i] += f->u[k * r + i] * f->y[k];
            for (size_t j = 0; j < r; ++j) gu.data[i][j] += f->u[k * r + i] * f->u[k * r + j];
        }
        for (size_t k = 0; k < m; ++k)
            for (size_t j = 0; j < r; ++j) gv.data[i][j] += f->v[k * r + i] * f->v[k * r + j];
    }
    for (size_t i = 0; i < r; ++i) {
        normal.data[i][i] = f->penalty;
        for (size_t k = 0; k < r; ++k)
            for (size_t j = 0; j < r; ++j) normal.data[i][j] += gu.data[i][k] * gv.data[k][j];
    }
    WoodburySolveVector solution = {0};
    solution.denominator = woodbury_cap_bareiss(&normal, rhs, r, projected) * test->target_scale;
    for (size_t i = 0; i < m; ++i)
        for (size_t j = 0; j < r; ++j) solution.numerator[i] += f->v[i * r + j] * projected[j];
    return solution;
}

static WoodburySolveVector ridge_cap_dense(const RidgeSolveCase *test)
{
    const RidgeFixture *f = &test->fixture;
    const size_t n = f->rows, m = f->cols, r = f->rank;
    int64_t design[RIDGE_CAP_ROWS][WOODBURY_SOLVE_N];
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j) {
            design[i][j] = 0;
            for (size_t k = 0; k < r; ++k) design[i][j] += f->u[i * r + k] * f->v[j * r + k];
        }
    WoodburySolveMatrix normal = {0};
    int64_t rhs[WOODBURY_SOLVE_N] = {0};
    for (size_t i = 0; i < m; ++i) {
        for (size_t k = 0; k < n; ++k) rhs[i] += design[k][i] * f->y[k];
        for (size_t j = 0; j <= i; ++j) {
            int64_t sum = i == j ? f->penalty : 0;
            for (size_t k = 0; k < n; ++k) sum += design[k][i] * design[k][j];
            normal.data[i][j] = normal.data[j][i] = sum;
        }
    }
    WoodburySolveVector solution = {0};
    solution.denominator = woodbury_cap_bareiss(&normal, rhs, m, solution.numerator) * test->target_scale;
    return solution;
}

static WoodburySolveVector ridge_cap_oracle(const RidgeSolveCase *test)
{
    const RidgeFixture *f = &test->fixture;
    const size_t n = f->rows, m = f->cols, r = f->rank;
    WoodburySolveMatrix gram = {0};
    int64_t rhs[WOODBURY_SOLVE_N] = {0};
    /* Accumulate the coefficients of the full loss gradient directly
     * from the factors, expanding each design-product term. Cramer's rule
     * with permutation determinants is independent of either elimination. */
    for (size_t i = 0; i < m; ++i) {
        gram.data[i][i] = f->penalty;
        for (size_t row = 0; row < n; ++row)
            for (size_t a = 0; a < r; ++a) {
                const int64_t left = f->u[row * r + a] * f->v[i * r + a];
                rhs[i] += left * f->y[row];
                for (size_t j = 0; j < m; ++j)
                    for (size_t b = 0; b < r; ++b) gram.data[i][j] += left * f->u[row * r + b] * f->v[j * r + b];
            }
    }
    const int64_t determinant = woodbury_cap_determinant(&gram, m, 0, 0);
    if (determinant <= 0) exit(2);
    WoodburySolveVector expected = {.denominator = (uint64_t)determinant * test->target_scale};
    for (size_t j = 0; j < m; ++j) {
        WoodburySolveMatrix with_rhs = gram;
        for (size_t i = 0; i < m; ++i) with_rhs.data[i][j] = rhs[i];
        expected.numerator[j] = woodbury_cap_determinant(&with_rhs, m, 0, 0);
    }
    return expected;
}

static RecurrenceWorkCap ridge_solve_reference_cap(const RidgeSolveCase *test, bool explicit)
{
    const size_t n = test->fixture.rows, m = test->fixture.cols, r = test->fixture.rank;
    const size_t order = explicit ? m : r;
    /* §02 mesh.work.v1 source-level ceilings. A conventional job forms
     * both small Gram matrices, U^T y, their product, and V z. The dense
     * job builds X, the triangular half of its regularized Gram, and
     * X^T y. Allow 64 units per indexed multiply-accumulate and control
     * visit. Allow 96 per cell updated by fraction-free elimination, with
     * word multiply, remainder, exact division and control. For each
     * requested coordinate include gcd reduction and canonical text writes. */
    const size_t dense = 64 * (n * m * r + n * m * (m + 1) / 2 + n * m + m * m);
    const size_t reduced = 64 * ((n + m) * r * r + (n + m) * r + r * r * r);
    const size_t elimination = 96 * (order * order * order + order * order) + 256 * order;
    const size_t systems = explicit ? sizeof(WoodburySolveMatrix) + RIDGE_CAP_ROWS * WOODBURY_SOLVE_N * sizeof(int64_t) +
                                     WOODBURY_SOLVE_N * sizeof(int64_t)
                                   : 3 * sizeof(WoodburySolveMatrix) + 2 * WOODBURY_SOLVE_R * sizeof(int64_t);
    const size_t scratch = systems + WOODBURY_SOLVE_N * (WOODBURY_SOLVE_N + 1) * sizeof(int64_t) +
                           sizeof(WoodburySolveVector) + WOODBURY_SOLVE_N * CANONICAL_BYTES + 192;
    return (RecurrenceWorkCap){scratch + (explicit ? dense : reduced) + elimination + 4096 * m + test->output_bytes,
                               test->resident + scratch};
}

static MeshApiStatus ridge_solve_reference_at_cap(const RidgeSolveCase *test, bool explicit,
                                                  RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const WoodburySolveVector x = explicit ? ridge_cap_dense(test) : ridge_cap_reduced(test);
    char text[WOODBURY_SOLVE_N][CANONICAL_BYTES];
    for (size_t i = 0; i < test->fixture.cols; ++i) {
        const size_t length = woodbury_cap_write_fraction(text[i], x.numerator[i], x.denominator);
        if (length != test->lengths[i] || memcmp(text[i], test->expected[i], length)) exit(2);
    }
    return MESH_OK;
}

static WoodburySolveTrial ridge_solve_mesh_at_cap(const RidgeSolveCase *test, bool pinned,
                                                 RecurrenceWorkCap cap, size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *solution = NULL;
    MeshBlob text[WOODBURY_SOLVE_N] = {0};
    WoodburySolveTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "linear.design_low_rank@1", &test->model, sizeof test->model, &input);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && input) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
        trial.stage = "solve";
        trial.status = woodbury_solve_cap_call(ctx, pinned, "S50.ridge.v1", &solve, input, &solution);
        trial.solve = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) {
            MeshValueInfo info;
            CHECK(mesh_value_describe(solution, &info));
            if (strcmp(info.format_id, "vector.number@1") || info.domain != MESH_DOMAIN_Q ||
                info.guarantee != MESH_PRECISION_EXACT || !info.logical_axis_count_known ||
                info.logical_axis_count != test->fixture.cols) exit(2);
        }
    }
    for (size_t i = 0; i < test->fixture.cols && trial.status == MESH_OK; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *coordinate = NULL;
        const size_t start = mesh_context_usage(ctx).charged_work;
        trial.stage = "entry";
        trial.status = woodbury_solve_cap_call(ctx, pinned, "mesh.vector.entry.v1", &entry, solution, &coordinate);
        const MeshAccounting before = mesh_context_usage(ctx);
        trial.entries += before.charged_work - start;
        if (trial.status != MESH_OK) break;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, coordinate, "text/canonical", NULL, 0, &text[i]);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.exporting += after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) {
            if (text[i].size != test->lengths[i] || memcmp(text[i].data, test->expected[i], text[i].size)) exit(2);
            trial.emitted += text[i].size;
        } else if (text[i].data || text[i].size || text[i]._owned || after.live_bytes != before.live_bytes ||
                   after.emitted_bytes != before.emitted_bytes) {
            exit(2);
        }
        mesh_value_release(coordinate);
    }
    if (trial.status == MESH_OK) trial.stage = "complete";
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != trial.emitted || mesh_context_diagnostic(ctx).code != trial.status) exit(2);
        for (size_t i = 0; i < test->fixture.cols; ++i) {
            if (text[i].data && memcmp(text[i].data, test->expected[i], text[i].size)) exit(2);
            mesh_blob_release(ctx, &text[i]);
        }
        mesh_value_release(solution);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t ridge_solve_mesh_minimum(const RidgeSolveCase *test, bool pinned, RecurrenceWorkCap cap, bool by_bytes)
{
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(ridge_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (ridge_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(ridge_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    --*limit;
    if (ridge_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status != MESH_BUDGET) exit(2);
    return hi;
}

static void ridge_solve_cap_comparisons(const char *label, const RidgeSolveCase *test, double construction)
{
    const RecurrenceWorkCap structured = ridge_solve_reference_cap(test, false), dense = ridge_solve_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, RIDGE_CAP_SEARCH_BYTES};
    const size_t direct_min_work = ridge_solve_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = ridge_solve_mesh_minimum(test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_min_work, routed_min_work), recurrence_cap_max(structured.work, dense.work));
    const RecurrenceWorkCap work_only = {work, search.bytes};
    const size_t direct_min_bytes = ridge_solve_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = ridge_solve_mesh_minimum(test, false, work_only, true);
    const RecurrenceWorkCap common = {work, recurrence_cap_max(recurrence_cap_max(direct_min_bytes, routed_min_bytes),
                                                              recurrence_cap_max(structured.bytes, dense.bytes))};
    BenchSeries structured_times = {0}, dense_times = {0}, direct_times = {0}, routed_times = {0};
    WoodburySolveTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(structured_times, status, ridge_solve_reference_at_cap(test, false, structured, common), status),
        MEASURE_CHECKED(dense_times, status, ridge_solve_reference_at_cap(test, true, dense, common), status),
        MEASURE_CHECKED(direct_times, direct, ridge_solve_mesh_at_cap(test, true, common, test->output_bytes), direct.status),
        MEASURE_CHECKED(routed_times, routed, ridge_solve_mesh_at_cap(test, false, common, test->output_bytes), routed.status));
    printf("work_caps_ridge_solve %s model=mesh.work.v1 implementation=S50.ridge.v1"
           " work_cap=%zu byte_cap=%zu output=%zu_canonical_q:%zu result=", label, common.work, common.bytes,
           test->fixture.cols, test->output_bytes);
    for (size_t i = 0; i < test->fixture.cols; ++i) printf("%s%s", i ? "," : "", test->expected[i]);
    printf(" structured=ok dense=ok direct=ok routed=ok fixture_bytes=%zu construction_us=%.3f"
           " structured_upper_work=%zu dense_upper_work=%zu structured_upper_bytes=%zu dense_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_solve_work=%zu direct_entry_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_solve_work=%zu routed_entry_work=%zu routed_export_work=%zu",
           test->resident, construction * 1e6, structured.work, dense.work, structured.bytes, dense.bytes,
           direct_min_work, routed_min_work, RIDGE_CAP_SEARCH_BYTES,
           direct_min_bytes, routed_min_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.solve, direct.entries, direct.exporting,
           routed.importing, routed.solve, routed.entries, routed.exporting);
    report_series("structured", &structured_times);
    report_series("dense", &dense_times);
    report_series("direct_job", &direct_times);
    report_series("routed_job", &routed_times);
    putchar('\n');
    bench_timing_next_row();
    for (size_t edge = 0; edge < 2; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 0), common.bytes - (edge == 1)};
        const bool fixed = edge == 0 && bench_fixed_limits(&cap.work, &cap.bytes);
        direct = ridge_solve_mesh_at_cap(test, true, cap, test->output_bytes);
        routed = ridge_solve_mesh_at_cap(test, false, cap, test->output_bytes);
        const MeshApiStatus a = ridge_solve_reference_at_cap(test, false, structured, cap);
        const MeshApiStatus b = ridge_solve_reference_at_cap(test, true, dense, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_ridge_solve_adjacent %s limit=%s work_cap=%zu byte_cap=%zu structured=%s dense=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = ridge_solve_mesh_at_cap(test, true, common, test->output_bytes - 1);
    routed = ridge_solve_mesh_at_cap(test, false, common, test->output_bytes - 1);
    const size_t prefix = test->output_bytes - test->lengths[test->fixture.cols - 1];
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "export") || strcmp(routed.stage, "export") || direct.emitted != prefix || routed.emitted != prefix) exit(2);
    printf("work_caps_ridge_solve_output %s output_pass_bytes=%zu output_refusal_bytes=%zu prior_emitted_bytes=%zu"
           " direct=budget routed=budget\n", label, test->output_bytes, test->output_bytes - 1, prefix);
}

static void ridge_cap_build_factor(MatrixInput input, size_t offset, size_t n, size_t rank, uint32_t max, uint32_t *random)
{
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < rank; ++j) {
            if (i < rank && i != j) continue;
            const uint32_t draw = matrix_word(random);
            const int64_t magnitude = i ? 1 + (draw >> 8) % max : max;
            matrix_assign(input, offset + i * rank + j, draw >> 31 ? -magnitude : magnitude);
        }
}

static void ridge_solve_work_cap_case(size_t n, size_t m, size_t r, unsigned factor_width, unsigned target_width,
                                     unsigned shift, uint32_t seed)
{
    if (!n || n > RIDGE_CAP_ROWS || !m || m > WOODBURY_SOLVE_N || !r || r > WOODBURY_SOLVE_R || r >= m || r >= n ||
        !factor_width || factor_width > (r == 1 ? 2u : 1u) || target_width < 2 || target_width > 6 || shift > 2) exit(2);
    if (r == 1 && (n > 4 || m > 3)) exit(2);
    const double start = now();
    const size_t v = n * r, y = v + m * r, lambda = y + n, count = lambda + 1;
    MatrixInput input = matrix_input(count);
    uint32_t random = seed;
    const uint32_t max = (UINT32_C(1) << factor_width) - 1, top = UINT32_C(1) << (target_width - 1);
    /* The first rank rows of U and V provide independent pivots. For rank
     * two the Gram diagonals both exceed the magnitude of their respective
     * off-diagonals, so the first reduced pivot is positive. The positive
     * penalty makes the full normal matrix positive definite. With signed
     * unit rank-two factors, each dense design entry has magnitude <= 2;
     * the normal-matrix entries, minors and cross-products fit in int64_t.
     * The rank-one fixtures with 2-bit factors have at most three columns. */
    ridge_cap_build_factor(input, 0, n, r, max, &random);
    ridge_cap_build_factor(input, v, m, r, max, &random);
    matrix_assign(input, lambda, 2 + (matrix_word(&random) >> 8) % 3);
    RidgeSolveCase test = {.model = {MESH_DOMAIN_Q, n, m, r, input.entries, input.entries + v,
                                     input.entries + y, input.entries[lambda]},
                           .fixture = {input.raw, input.raw + v, input.raw + y, n, m, r, input.raw[lambda]},
                           .resident = sizeof test + count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes),
                           .target_scale = UINT32_C(1) << shift};
    for (size_t i = 0; i < n; ++i) {
        const int64_t magnitude = (top + (matrix_word(&random) >> 8) % top) | 1u;
        matrix_assign(input, y + i, (i + seed) % 2 ? -magnitude : magnitude);
        if (shift) input.entries[y + i].denominator = (MeshIntegerInput){1, 1, &test.target_scale};
    }
    const double construction = now() - start;
    const WoodburySolveVector exact = ridge_cap_oracle(&test);
    for (size_t i = 0; i < m; ++i) {
        fraction_text(test.expected[i], exact.numerator[i], exact.denominator);
        test.lengths[i] = strlen(test.expected[i]);
        test.output_bytes += test.lengths[i];
    }
    char label[208];
    snprintf(label, sizeof label, "rows=%zu cols=%zu rank=%zu factor_width=%u target_width=%u target_shift=%u lambda=%" PRId64 " seed=%" PRIu32,
             n, m, r, factor_width, target_width, shift, test.fixture.penalty, seed);
    ridge_solve_cap_comparisons(label, &test, construction);
    release_matrix_input(input);
}

static void run_ridge_solve_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        ridge_solve_work_cap_case(3, 2, 1, 2, 3, 1, seed);
        ridge_solve_work_cap_case(4, 3, 1, 2, 5, 2, seed);
        ridge_solve_work_cap_case(5, 4, 2, 1, 6, 0, seed);
    }
}
