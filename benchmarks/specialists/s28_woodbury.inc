enum { WOODBURY_SOLVE_N = 4, WOODBURY_SOLVE_R = 2, WOODBURY_SOLVE_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { int64_t data[WOODBURY_SOLVE_N][WOODBURY_SOLVE_N]; } WoodburySolveMatrix;
typedef struct {
    int64_t numerator[WOODBURY_SOLVE_N];
    uint64_t denominator;
} WoodburySolveVector;
typedef struct {
    MeshWoodburyInput model;
    WoodburyFixture fixture;
    size_t resident, output_bytes, lengths[WOODBURY_SOLVE_N];
    uint32_t forcing_scale;
    char expected[WOODBURY_SOLVE_N][CANONICAL_BYTES];
} WoodburySolveCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, solve, entries, exporting, emitted;
} WoodburySolveTrial;

static uint64_t woodbury_cap_bareiss(const WoodburySolveMatrix *matrix, const int64_t *rhs, size_t n, int64_t *numerators)
{
    if (n == 0 || n > WOODBURY_SOLVE_N) exit(2);
    int64_t work[WOODBURY_SOLVE_N][WOODBURY_SOLVE_N + 1];
    for (size_t i = 0; i < n; ++i) {
        memcpy(work[i], matrix->data[i], n * sizeof *work[i]);
        work[i][n] = rhs[i];
    }
    /* These fixtures have positive leading minors, so no pivoting is
     * necessary. Fraction-free elimination keeps the augmented entries
     * integral. The final diagonal is the common denominator, det(A). */
    int64_t previous = 1;
    for (size_t k = 0; k + 1 < n; ++k) {
        const int64_t pivot = work[k][k];
        if (pivot <= 0) exit(2);
        for (size_t i = k + 1; i < n; ++i) {
            for (size_t j = k + 1; j <= n; ++j) {
                const int64_t cross = pivot * work[i][j] - work[i][k] * work[k][j];
                if (cross % previous) exit(2);
                work[i][j] = cross / previous;
            }
            work[i][k] = 0;
        }
        previous = pivot;
    }
    const int64_t determinant = work[n - 1][n - 1];
    if (determinant <= 0) exit(2);
    for (size_t i = n; i-- > 0;) {
        int64_t tail = work[i][n] * determinant;
        for (size_t j = i + 1; j < n; ++j) tail -= work[i][j] * numerators[j];
        if (tail % work[i][i]) exit(2);
        numerators[i] = tail / work[i][i];
    }
    return (uint64_t)determinant;
}

static WoodburySolveVector woodbury_cap_structured(const WoodburySolveCase *test)
{
    const WoodburyFixture *f = &test->fixture;
    const size_t n = test->model.dimension, r = test->model.rank;
    WoodburySolveMatrix vtw = {0}, correction = {0};
    int64_t vtx[WOODBURY_SOLVE_R] = {0}, rhs[WOODBURY_SOLVE_R] = {0}, update[WOODBURY_SOLVE_R];
    for (size_t i = 0; i < r; ++i)
        for (size_t k = 0; k < n; ++k) {
            vtx[i] += f->v[k * r + i] * f->solved_f[k];
            for (size_t j = 0; j < r; ++j) vtw.data[i][j] += f->v[k * r + i] * f->solved_u[k * r + j];
        }
    for (size_t i = 0; i < r; ++i) {
        correction.data[i][i] = 1;
        for (size_t k = 0; k < r; ++k) {
            rhs[i] += f->c[i * r + k] * vtx[k];
            for (size_t j = 0; j < r; ++j) correction.data[i][j] += f->c[i * r + k] * vtw.data[k][j];
        }
    }
    const uint64_t determinant = woodbury_cap_bareiss(&correction, rhs, r, update);
    WoodburySolveVector solution = {.denominator = determinant * test->forcing_scale};
    for (size_t i = 0; i < n; ++i) {
        solution.numerator[i] = f->solved_f[i] * (int64_t)determinant;
        for (size_t j = 0; j < r; ++j) solution.numerator[i] -= f->solved_u[i * r + j] * update[j];
    }
    return solution;
}

static WoodburySolveVector woodbury_cap_dense(const WoodburySolveCase *test)
{
    const WoodburyFixture *f = &test->fixture;
    const size_t n = test->model.dimension, r = test->model.rank;
    WoodburySolveMatrix matrix = {0};
    int64_t uc[WOODBURY_SOLVE_N][WOODBURY_SOLVE_R] = {0};
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < r; ++j)
            for (size_t k = 0; k < r; ++k) uc[i][j] += f->u[i * r + k] * f->c[k * r + j];
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            matrix.data[i][j] = f->base[i * n + j];
            for (size_t k = 0; k < r; ++k) matrix.data[i][j] += uc[i][k] * f->v[j * r + k];
        }
    WoodburySolveVector solution = {0};
    solution.denominator = woodbury_cap_bareiss(&matrix, f->f, n, solution.numerator) * test->forcing_scale;
    return solution;
}

static int64_t woodbury_cap_determinant(const WoodburySolveMatrix *matrix, size_t n, size_t row, unsigned used)
{
    if (row == n) return 1;
    int64_t sum = 0, sign = 1;
    for (size_t j = 0; j < n; ++j) {
        const unsigned flag = 1u << j;
        if (used & flag) continue;
        sum += sign * matrix->data[row][j] * woodbury_cap_determinant(matrix, n, row + 1, used | flag);
        sign = -sign;
    }
    return sum;
}

static WoodburySolveVector woodbury_cap_oracle(const WoodburySolveCase *test)
{
    const WoodburyFixture *f = &test->fixture;
    const size_t n = test->model.dimension, r = test->model.rank;
    WoodburySolveMatrix matrix = {0};
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) {
            matrix.data[i][j] = f->base[i * n + j];
            for (size_t a = 0; a < r; ++a)
                for (size_t b = 0; b < r; ++b) matrix.data[i][j] += f->u[i * r + a] * f->c[a * r + b] * f->v[j * r + b];
        }
    /* Independent Cramer's-rule oracle: expand each determinant directly
     * over permutations. No reduced-system or elimination output is used. */
    const int64_t determinant = woodbury_cap_determinant(&matrix, n, 0, 0);
    if (determinant <= 0) exit(2);
    WoodburySolveVector solution = {.denominator = (uint64_t)determinant * test->forcing_scale};
    for (size_t j = 0; j < n; ++j) {
        WoodburySolveMatrix replaced = matrix;
        for (size_t i = 0; i < n; ++i) replaced.data[i][j] = f->f[i];
        solution.numerator[j] = woodbury_cap_determinant(&replaced, n, 0, 0);
    }
    return solution;
}

static size_t woodbury_cap_write_fraction(char *text, int64_t numerator, uint64_t denominator)
{
    const uint64_t magnitude = numerator < 0 ? (uint64_t)(-(numerator + 1)) + 1 : (uint64_t)numerator;
    uint64_t gcd = denominator;
    for (uint64_t r = magnitude % gcd; r;) {
        const uint64_t next = gcd % r;
        gcd = r;
        r = next;
    }
    size_t length = 0;
    if (numerator < 0) text[length++] = '-';
    length += recurrence_cap_decimal(text + length, magnitude / gcd);
    if (denominator != gcd) {
        text[length++] = '/';
        length += recurrence_cap_decimal(text + length, denominator / gcd);
    }
    return length;
}

static RecurrenceWorkCap woodbury_solve_reference_cap(const WoodburySolveCase *test, bool explicit)
{
    const size_t n = test->model.dimension, r = test->model.rank;
    const size_t order = explicit ? n : r;
    /* §02 mesh.work.v1 source bounds include the matrix accumulations,
     * initialized and copied bytes, and branch and index steps. A dense job
     * forms UC and the complete updated A. Woodbury forms the r-square
     * correction and its RHS and uses the supplied base solutions. Each
     * eliminated cell allows 96 work units, including two products, the
     * exact division and checks. At most order^3 cells and order^2 backward
     * products are visited. Canonical output includes gcd and decimal
     * conversion for each coordinate, bounded on fixed-width inputs. */
    const size_t dense = 64 * (n * r * r + n * n * r + n * n);
    const size_t reduced = 64 * (n * r * r + n * r + r * r * r + r * r + n * r + n);
    const size_t elimination = 96 * (order * order * order + order * order) + 256 * order;
    const size_t system_bytes = sizeof(WoodburySolveMatrix) + WOODBURY_SOLVE_N * WOODBURY_SOLVE_R * sizeof(int64_t);
    const size_t scratch = (explicit ? system_bytes : 2 * sizeof(WoodburySolveMatrix) + 3 * WOODBURY_SOLVE_R * sizeof(int64_t)) +
                           WOODBURY_SOLVE_N * (WOODBURY_SOLVE_N + 1) * sizeof(int64_t) + sizeof(WoodburySolveVector) +
                           WOODBURY_SOLVE_N * CANONICAL_BYTES + 192;
    return (RecurrenceWorkCap){scratch + (explicit ? dense : reduced) + elimination + 4096 * n + test->output_bytes,
                               test->resident + scratch};
}

static MeshApiStatus woodbury_solve_reference_at_cap(const WoodburySolveCase *test, bool explicit,
                                                     RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const WoodburySolveVector x = explicit ? woodbury_cap_dense(test) : woodbury_cap_structured(test);
    char text[WOODBURY_SOLVE_N][CANONICAL_BYTES];
    for (size_t i = 0; i < test->model.dimension; ++i) {
        const size_t length = woodbury_cap_write_fraction(text[i], x.numerator[i], x.denominator);
        if (length != test->lengths[i] || memcmp(text[i], test->expected[i], length)) exit(2);
    }
    return MESH_OK;
}

static MeshApiStatus woodbury_solve_cap_call(MeshContext *ctx, bool pinned, const char *pin, const MeshRequest *request,
                                             MeshValue *input, MeshValue **out)
{
    MeshValue *answer = input;
    const MeshValue *args[] = {input};
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, pin, request, args, 1, NULL, &answer)
                                        : mesh_call(ctx, request, args, 1, NULL, &answer);
    if (status == MESH_OK) *out = answer;
    else {
        const MeshAccounting after = mesh_context_usage(ctx);
        if (answer != input || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    return status;
}

static WoodburySolveTrial woodbury_solve_mesh_at_cap(const WoodburySolveCase *test, bool pinned,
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
        trial.status = mesh_value_import(ctx, "system.woodbury@1", &test->model, sizeof test->model, &input);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && input) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshRequest solve = {.operation_id = "system.solve_updated"};
        trial.stage = "solve";
        trial.status = woodbury_solve_cap_call(ctx, pinned, "S28.solve.v1", &solve, input, &solution);
        trial.solve = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) {
            MeshValueInfo info;
            CHECK(mesh_value_describe(solution, &info));
            if (strcmp(info.format_id, "vector.number@1") || info.domain != MESH_DOMAIN_Q ||
                info.guarantee != MESH_PRECISION_EXACT || !info.logical_axis_count_known ||
                info.logical_axis_count != test->model.dimension) exit(2);
        }
    }
    for (size_t i = 0; i < test->model.dimension && trial.status == MESH_OK; ++i) {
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
        for (size_t i = 0; i < test->model.dimension; ++i) {
            if (text[i].data && memcmp(text[i].data, test->expected[i], text[i].size)) exit(2);
            mesh_blob_release(ctx, &text[i]);
        }
        mesh_value_release(solution);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t woodbury_solve_mesh_minimum(const WoodburySolveCase *test, bool pinned, RecurrenceWorkCap cap, bool by_bytes)
{
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(woodbury_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (woodbury_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(woodbury_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status);
    --*limit;
    if (woodbury_solve_mesh_at_cap(test, pinned, cap, test->output_bytes).status != MESH_BUDGET) exit(2);
    return hi;
}

static void woodbury_solve_cap_comparisons(const char *label, const WoodburySolveCase *test, double construction)
{
    const RecurrenceWorkCap structured = woodbury_solve_reference_cap(test, false), dense = woodbury_solve_reference_cap(test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, WOODBURY_SOLVE_SEARCH_BYTES};
    const size_t direct_min_work = woodbury_solve_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = woodbury_solve_mesh_minimum(test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_min_work, routed_min_work), recurrence_cap_max(structured.work, dense.work));
    const RecurrenceWorkCap work_only = {work, search.bytes};
    const size_t direct_min_bytes = woodbury_solve_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = woodbury_solve_mesh_minimum(test, false, work_only, true);
    const RecurrenceWorkCap common = {work, recurrence_cap_max(recurrence_cap_max(direct_min_bytes, routed_min_bytes),
                                                              recurrence_cap_max(structured.bytes, dense.bytes))};
    BenchSeries structured_times = {0}, dense_times = {0}, direct_times = {0}, routed_times = {0};
    WoodburySolveTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(structured_times, status, woodbury_solve_reference_at_cap(test, false, structured, common), status),
        MEASURE_CHECKED(dense_times, status, woodbury_solve_reference_at_cap(test, true, dense, common), status),
        MEASURE_CHECKED(direct_times, direct, woodbury_solve_mesh_at_cap(test, true, common, test->output_bytes), direct.status),
        MEASURE_CHECKED(routed_times, routed, woodbury_solve_mesh_at_cap(test, false, common, test->output_bytes), routed.status));
    printf("work_caps_woodbury_solve %s model=mesh.work.v1 implementation=S28.solve.v1"
           " work_cap=%zu byte_cap=%zu output=%zu_canonical_q:%zu result=", label, common.work, common.bytes,
           test->model.dimension, test->output_bytes);
    for (size_t i = 0; i < test->model.dimension; ++i) printf("%s%s", i ? "," : "", test->expected[i]);
    printf(" structured=ok dense=ok direct=ok routed=ok fixture_bytes=%zu construction_us=%.3f"
           " structured_upper_work=%zu dense_upper_work=%zu structured_upper_bytes=%zu dense_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_solve_work=%zu direct_entry_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_solve_work=%zu routed_entry_work=%zu routed_export_work=%zu",
           test->resident, construction * 1e6, structured.work, dense.work, structured.bytes, dense.bytes,
           direct_min_work, routed_min_work, WOODBURY_SOLVE_SEARCH_BYTES,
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
        direct = woodbury_solve_mesh_at_cap(test, true, cap, test->output_bytes);
        routed = woodbury_solve_mesh_at_cap(test, false, cap, test->output_bytes);
        const MeshApiStatus a = woodbury_solve_reference_at_cap(test, false, structured, cap);
        const MeshApiStatus b = woodbury_solve_reference_at_cap(test, true, dense, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_woodbury_solve_adjacent %s limit=%s work_cap=%zu byte_cap=%zu structured=%s dense=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = woodbury_solve_mesh_at_cap(test, true, common, test->output_bytes - 1);
    routed = woodbury_solve_mesh_at_cap(test, false, common, test->output_bytes - 1);
    const size_t prefix = test->output_bytes - test->lengths[test->model.dimension - 1];
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "export") || strcmp(routed.stage, "export") || direct.emitted != prefix || routed.emitted != prefix) exit(2);
    printf("work_caps_woodbury_solve_output %s output_pass_bytes=%zu output_refusal_bytes=%zu prior_emitted_bytes=%zu"
           " direct=budget routed=budget\n", label, test->output_bytes, test->output_bytes - 1, prefix);
}

static void woodbury_solve_work_cap_case(size_t n, size_t r, unsigned width, unsigned shift, uint32_t seed)
{
    if (n < 2 || n > WOODBURY_SOLVE_N || !r || r > WOODBURY_SOLVE_R || r >= n || width < 2 || width > 6 || shift > 2) exit(2);
    const double start = now();
    const size_t u = n * n, v = u + n * r, c = v + n * r, f = c + r * r, w = f + n, x = w + n * r;
    const size_t count = x + n;
    MatrixInput input = matrix_input(count);
    WoodburySolveCase test = {.model = {MESH_DOMAIN_Q, n, r, input.entries, input.entries + u, input.entries + v,
                                       input.entries + c, input.entries + f, input.entries + w, input.entries + x},
                              .fixture = {input.raw, input.raw + u, input.raw + v, input.raw + c,
                                          input.raw + f, input.raw + w, input.raw + x, NULL},
                              .resident = sizeof test + count * (sizeof *input.raw + sizeof *input.entries + sizeof *input.magnitudes),
                              .forcing_scale = UINT32_C(1) << shift};
    uint32_t random = seed;
    const uint32_t high = UINT32_C(1) << (width - 1);
    /* A=A0(I+W C W^T) with positive diagonal A0 and positive definite C.
     * The leading principal minors of A are positive. For the rank-two
     * correction, |(W^T W)[0,1]| <= (W^T W)[0,0] because W entries are
     * 0 or ±1. C's first diagonal exceeds its off-diagonal magnitude, so
     * the first correction pivot and the determinant are positive. This
     * construction also provides exact base solves. All integer minors
     * fit easily in 64 bits at this coefficient width and n <= 4. */
    for (size_t i = 0; i < r; ++i)
        for (size_t j = 0; j < r; ++j)
            matrix_assign(input, c + i * r + j, i == j ? 2 + (int64_t)((i + seed) % 2) : -1);
    for (size_t i = 0; i < n; ++i) {
        const int64_t diagonal = 1 + (matrix_word(&random) >> 8) % 3;
        matrix_assign(input, i * n + i, diagonal);
        for (size_t j = 0; j < r; ++j) {
            if (i < r && i != j) continue;
            const int64_t value = (matrix_word(&random) >> 31) ? -1 : 1;
            matrix_assign(input, w + i * r + j, value);
            matrix_assign(input, v + i * r + j, value);
            matrix_assign(input, u + i * r + j, diagonal * value);
        }
        const int64_t magnitude = (high + (matrix_word(&random) >> 8) % high) | 1u;
        const int64_t forcing = (i + seed) % 2 ? -magnitude : magnitude;
        matrix_assign(input, x + i, forcing);
        matrix_assign(input, f + i, diagonal * forcing);
        if (shift) {
            input.entries[x + i].denominator = (MeshIntegerInput){1, 1, &test.forcing_scale};
            input.entries[f + i].denominator = (MeshIntegerInput){1, 1, &test.forcing_scale};
        }
    }
    const double construction = now() - start;
    const WoodburySolveVector exact = woodbury_cap_oracle(&test);
    for (size_t i = 0; i < n; ++i) {
        fraction_text(test.expected[i], exact.numerator[i], exact.denominator);
        test.lengths[i] = strlen(test.expected[i]);
        test.output_bytes += test.lengths[i];
    }
    char label[176];
    snprintf(label, sizeof label, "n=%zu rank=%zu width=%u forcing_shift=%u seed=%" PRIu32, n, r, width, shift, seed);
    woodbury_solve_cap_comparisons(label, &test, construction);
    release_matrix_input(input);
}

static void run_woodbury_solve_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        woodbury_solve_work_cap_case(2, 1, 3, 1, seed);
        woodbury_solve_work_cap_case(3, 1, 5, 2, seed);
        woodbury_solve_work_cap_case(4, 2, 6, 0, seed);
    }
}
