enum { PIECEWISE_POINT_CELLS = 1024, PIECEWISE_POINT_BYTES = 4 * 1024 * 1024 };

typedef struct {
    size_t cells, degree, selected;
    uint32_t knot_denominator, point_numerator, point_denominator;
    MeshNumberInput *knots, query;
    MeshUnivariateInput *polynomials;
    MeshPolynomialTermInput *terms;
    uint32_t *magnitudes;
    int64_t expected;
} PiecewisePointFixture;

typedef struct {
    CpWorkTrial trial;
    size_t stored, bits;
    double times[3];
} PiecewisePointTrial;

static const MeshRequest piecewise_point_request = {.operation_id = "function.evaluate"};
static const char piecewise_point_pin[] = "S42.piecewise.evaluate.q.v1";

static MeshNumberInput piecewise_point_number(int64_t units, const uint32_t *denominator, uint32_t *magnitude)
{
    *magnitude = (uint32_t)(units < 0 ? -units : units);
    MeshNumberInput number = {0};
    if (units) {
        number.numerator = (MeshIntegerInput){units < 0 ? -1 : 1, 1, magnitude};
        if (denominator) number.denominator = (MeshIntegerInput){1, 1, denominator};
    }
    return number;
}

static void piecewise_point_fixture(PiecewisePointFixture *f, size_t cells, size_t degree, unsigned width, uint32_t seed)
{
    if (!cells || cells > PIECEWISE_POINT_CELLS || cells % 4 || !degree || degree > 4 ||
        !width || width > 8 || seed < 1 || seed > 3) exit(2);
    *f = (PiecewisePointFixture){.cells = cells, .degree = degree, .knot_denominator = (uint32_t)(8 * cells),
                                 .point_denominator = 4, .point_numerator = seed == 1 ? 3 : seed == 2 ? 2 : 4};
    f->selected = seed == 1 ? 3 * cells / 4 : seed == 2 ? cells / 2 : cells - 1;
    const size_t terms = cells * (degree + 1);
    f->knots = malloc((cells + 1) * sizeof *f->knots);
    f->polynomials = malloc(cells * sizeof *f->polynomials);
    f->terms = malloc(terms * sizeof *f->terms);
    f->magnitudes = malloc((cells + 1 + terms) * sizeof *f->magnitudes);
    if (!f->knots || !f->polynomials || !f->terms || !f->magnitudes) exit(1);
    f->query = (MeshNumberInput){.numerator = {1, 1, &f->point_numerator},
                                 .denominator = {1, 1, &f->point_denominator}};
    uint32_t state = seed;
    for (size_t i = 0; i <= cells; ++i) {
        int64_t knot = (int64_t)(8 * i);
        if (i && i < cells) knot += (int64_t)(next_tensor_word(&state) % 3) - 1;
        /* Force the point to the known cell without using either
         * reference locator. The other breakpoints have seeded jitter. */
        if (i == f->selected && seed == 1) knot = (int64_t)(8 * i) - 1;
        if (i == f->selected && seed == 2) knot = (int64_t)(8 * i);
        f->knots[i] = piecewise_point_number(knot, &f->knot_denominator, &f->magnitudes[i]);
    }
    for (size_t cell = 0; cell < cells; ++cell) {
        f->polynomials[cell] = (MeshUnivariateInput){MESH_DOMAIN_Q, degree + 1, f->terms + cell * (degree + 1)};
        int64_t power = 1, scale = 1;
        for (size_t d = 0; d <= degree; ++d) {
            const uint32_t draw = next_tensor_word(&state);
            const uint32_t high = UINT32_C(1) << (width - 1);
            const int64_t magnitude = high + draw % high;
            const int64_t coefficient = (draw & 0x100u) ? -magnitude : magnitude;
            const size_t index = cell * (degree + 1) + d;
            if (cell == f->selected) f->expected += coefficient * power;
            /* Scaling each degree-d integer coefficient by 4^d allows
             * exact public i64 decoding at all three quarter-grid points. */
            f->terms[index] = (MeshPolynomialTermInput){d,
                piecewise_point_number(coefficient * scale, NULL, &f->magnitudes[cells + 1 + index])};
            power *= f->point_numerator;
            scale *= 4;
        }
    }
}

static int64_t piecewise_point_numerator(const MeshNumberInput *value)
{
    const MeshIntegerInput n = value->numerator;
    return n.sign ? n.sign * (int64_t)n.limbs[0] : 0;
}

static int64_t piecewise_point_denominator(const MeshNumberInput *value)
{
    return value->denominator.sign ? (int64_t)value->denominator.limbs[0] : 1;
}

static bool piecewise_point_before(const MeshNumberInput *x, const MeshNumberInput *knot)
{
    return piecewise_point_numerator(x) * piecewise_point_denominator(knot) <
           piecewise_point_numerator(knot) * piecewise_point_denominator(x);
}

static int64_t piecewise_point_indexed(const PiecewisePointFixture *f)
{
    size_t lower = 0, upper = f->cells;
    while (upper - lower > 1) {
        const size_t middle = lower + (upper - lower) / 2;
        if (piecewise_point_before(&f->query, &f->knots[middle])) upper = middle;
        else lower = middle;
    }
    if (lower != f->selected) exit(2);
    const MeshUnivariateInput *cell = &f->polynomials[lower];
    const int64_t n = piecewise_point_numerator(&f->query), d = piecewise_point_denominator(&f->query);
    int64_t total = 0;
    for (size_t i = cell->term_count; i-- > 0;) {
        if (total % d) exit(2);
        total = (total / d) * n + piecewise_point_numerator(&cell->terms[i].coefficient);
    }
    return total;
}

static int64_t piecewise_point_linear(const PiecewisePointFixture *f)
{
    size_t cell = 0;
    const int64_t point = piecewise_point_numerator(&f->query) * f->knot_denominator;
    const int64_t grid = piecewise_point_denominator(&f->query);
    for (; cell + 1 < f->cells; ++cell)
        if (point < grid * piecewise_point_numerator(&f->knots[cell + 1])) break;
    if (cell != f->selected) exit(2);
    const MeshUnivariateInput *poly = &f->polynomials[cell];
    const int64_t n = piecewise_point_numerator(&f->query), d = piecewise_point_denominator(&f->query);
    int64_t total = 0;
    for (size_t i = 0; i < poly->term_count; ++i) {
        const MeshPolynomialTermInput *term = &poly->terms[i];
        int64_t numerator = piecewise_point_numerator(&term->coefficient), denominator = 1;
        for (uint64_t j = 0; j < term->exponent; ++j) {
            numerator *= n;
            denominator *= d;
        }
        if (numerator % denominator) exit(2);
        total += numerator / denominator;
    }
    return total;
}

static size_t piecewise_point_resident(const PiecewisePointFixture *f)
{
    const size_t terms = f->cells * (f->degree + 1);
    return sizeof *f + sizeof(MeshPiecewisePolynomialInput) + sizeof piecewise_point_request +
           (f->cells + 1) * sizeof *f->knots + f->cells * sizeof *f->polynomials +
           terms * sizeof *f->terms + (f->cells + 1 + terms) * sizeof *f->magnitudes;
}

static CpWorkLimit piecewise_point_reference_limit(const PiecewisePointFixture *f, bool explicit)
{
    size_t probes = 0;
    for (size_t count = f->cells; count > 1; count = count / 2 + count % 2) ++probes;
    /* mesh.work.v1 caps include descriptor reads, word arithmetic, loop
     * controls and one i64 output. Allow 96 per indexed rational compare
     * and 80 per Horner step. The linear locator precomputes the common
     * scale, needs at most 48 per cell, and direct evaluation allows
     * 80 per term plus 48 per repeated integer power step. */
    const size_t terms = f->degree + 1;
    const size_t cost = explicit ? 48 * f->cells + 80 * terms + 24 * f->degree * terms
                                 : 96 * probes + 80 * terms;
    return (CpWorkLimit){cost + 192 + sizeof(int64_t), piecewise_point_resident(f) + 160 + sizeof(int64_t)};
}

static MeshApiStatus piecewise_point_reference_at_cap(const PiecewisePointFixture *f, bool explicit,
                                                      CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    const int64_t result = explicit ? piecewise_point_linear(f) : piecewise_point_indexed(f);
    if (result != f->expected) exit(2);
    sink = result;
    return MESH_OK;
}

static MeshApiStatus piecewise_point_import(MeshContext *ctx, const PiecewisePointFixture *f, MeshValue *out[2])
{
    const MeshPiecewisePolynomialInput input = {MESH_DOMAIN_Q, f->cells, f->knots, f->polynomials};
    MeshApiStatus status = mesh_value_import(ctx, "field.piecewise_polynomial@1", &input, sizeof input, &out[0]);
    if (status != MESH_OK && out[0]) exit(2);
    if (status == MESH_OK) {
        status = mesh_value_import(ctx, "scalar.rational@1", &f->query, sizeof f->query, &out[1]);
        if (status != MESH_OK && out[1]) exit(2);
    }
    return status;
}

static MeshApiStatus piecewise_point_context(const PiecewisePointFixture *f, CpWorkLimit cap, size_t output,
                                               MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = piecewise_point_resident(f);
    config.budget.output_bytes = output;
    return mesh_context_create(&config, ctx);
}

static PiecewisePointTrial piecewise_point_mesh_at_cap(const PiecewisePointFixture *f, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *inputs[2] = {0}, *answer = NULL;
    PiecewisePointTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    trial->status = piecewise_point_context(f, cap, sizeof(int64_t), &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = piecewise_point_import(ctx, f, inputs);
        run.times[0] = now() - start;
        trial->importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial->status == MESH_OK) {
        for (size_t i = 0; i < 2; ++i) {
            MeshValueInfo info;
            CHECK(mesh_value_describe(inputs[i], &info));
            if (info.domain != MESH_DOMAIN_Q) exit(2);
            if (!i) run.bits = info.coefficient_bits_upper;
            run.stored += info.stored_bytes;
        }
        const MeshValue *args[] = {inputs[0], inputs[1]};
        MeshValue *value = inputs[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        trial->stage = "evaluate";
        const double start = now();
        trial->status = pinned ? mesh_call_specialist(ctx, piecewise_point_pin, &piecewise_point_request, args, 2, NULL, &value)
                               : mesh_call(ctx, &piecewise_point_request, args, 2, NULL, &value);
        run.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial->summing = after.charged_work - before.charged_work;
        if (trial->status == MESH_OK) answer = value;
        else if (value != inputs[0] || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes)
            exit(2);
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        int64_t decoded = INT64_MIN;
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "decode";
        const double start = now();
        trial->status = mesh_value_get_i64(ctx, answer, &decoded);
        run.times[2] = now() - start;
        trial->decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial->status == MESH_OK) {
            if (decoded != f->expected) exit(2);
            trial->stage = "complete";
        } else if (decoded != INT64_MIN) {
            exit(2);
        }
    }
    if (trial->status != MESH_BUDGET) CHECK(trial->status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial->work = used.charged_work;
        trial->peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || used.charged_work > cap.work || used.peak_bytes > cap.bytes ||
            used.emitted_bytes != (trial->status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(inputs[1]);
        mesh_value_release(inputs[0]);
        CHECK(mesh_context_destroy(ctx));
    }
    return run;
}

static size_t piecewise_point_minimum(const PiecewisePointFixture *f, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(piecewise_point_mesh_at_cap(f, pinned, cap).trial.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (piecewise_point_mesh_at_cap(f, pinned, cap).trial.status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void piecewise_point_explain(const PiecewisePointFixture *f, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *inputs[2] = {0};
    MeshNodeId slots[2], output;
    CHECK(piecewise_point_context(f, cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(piecewise_point_import(ctx, f, inputs));
    const MeshValue *operands[] = {inputs[0], inputs[1]};
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < 2; ++i) CHECK(mesh_graph_input(graph, i, &slots[i]));
    CHECK(mesh_graph_add(graph, &piecewise_point_request, slots, 2, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 2, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    if (!strstr(explanation.data, "implementation=S42.piecewise.evaluate.q.v1")) exit(2);
    printf("route=%s\n", piecewise_point_pin);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(inputs[1]);
    mesh_value_release(inputs[0]);
    CHECK(mesh_context_destroy(ctx));
}

static void piecewise_point_adjacent(const char *label, const PiecewisePointFixture *f, CpWorkLimit cap,
                                      CpWorkLimit indexed, CpWorkLimit linear, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CpWorkTrial direct = piecewise_point_mesh_at_cap(f, true, cap).trial,
                      routed = piecewise_point_mesh_at_cap(f, false, cap).trial;
    const MeshApiStatus a = piecewise_point_reference_at_cap(f, false, indexed, cap),
                        b = piecewise_point_reference_at_cap(f, true, linear, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_piecewise_point_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " indexed=%s linear=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void piecewise_point_work_case(size_t cells, size_t degree, unsigned width, uint32_t seed)
{
    const double start = now();
    PiecewisePointFixture f;
    piecewise_point_fixture(&f, cells, degree, width, seed);
    const double construction = now() - start;
    const CpWorkLimit indexed = piecewise_point_reference_limit(&f, false), linear = piecewise_point_reference_limit(&f, true);
    const CpWorkLimit search = {UINT32_MAX, PIECEWISE_POINT_BYTES};
    const size_t pin_work = piecewise_point_minimum(&f, true, search, false),
                 auto_work = piecewise_point_minimum(&f, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(indexed.work, linear.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = piecewise_point_minimum(&f, true, search_bytes, true),
                 auto_bytes = piecewise_point_minimum(&f, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(indexed.bytes, linear.bytes))};
    piecewise_point_explain(&f, search);
    PiecewisePointTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][3] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], piecewise_point_reference_at_cap(&f, false, indexed, cap)),
        MEASURE(baseline[1], status[1], piecewise_point_reference_at_cap(&f, true, linear, cap)),
        MEASURE_PHASES(NULL, times[0], 3, paths[0], paths[0].trial.status, piecewise_point_mesh_at_cap(&f, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2]),
        MEASURE_PHASES(NULL, times[1], 3, paths[1], paths[1].trial.status, piecewise_point_mesh_at_cap(&f, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2]));
    CHECK(status[0]);
    CHECK(status[1]);
    CHECK(paths[0].trial.status);
    CHECK(paths[1].trial.status);
    char label[160];
    snprintf(label, sizeof label, "cells=%zu degree=%zu bits=%zu seed=%" PRIu32 " point=%" PRIu32 "/4 selected=%zu",
             f.cells, f.degree, paths[0].bits, seed, f.point_numerator, f.selected);
    printf("work_caps_piecewise_point %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " indexed=ok linear=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " indexed_upper_work=%zu linear_upper_work=%zu indexed_upper_bytes=%zu linear_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, sizeof f.expected, f.expected, piecewise_point_resident(&f), paths[0].stored,
           construction * 1e6, indexed.work, linear.work, indexed.bytes, linear.bytes,
           pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("indexed", &baseline[0]);
    report_series("linear", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "evaluate", "decode"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_evaluate_work=%zu %s_decode_work=%zu",
               names[path], trial->work, names[path], trial->peak, names[path], trial->importing,
               names[path], trial->summing, names[path], trial->decoding);
        for (size_t stage = 0; stage < 3; ++stage) {
            char metric[32];
            snprintf(metric, sizeof metric, "%s_%s", names[path], stages[stage]);
            report_series(metric, &times[path][stage]);
        }
    }
    putchar('\n');
    bench_timing_next_row();
    piecewise_point_adjacent(label, &f, cap, indexed, linear, false);
    piecewise_point_adjacent(label, &f, cap, indexed, linear, true);
    free(f.magnitudes);
    free(f.terms);
    free(f.polynomials);
    free(f.knots);
}

static void run_piecewise_point_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        piecewise_point_work_case(8, 1, 4, seed);
        piecewise_point_work_case(64, 2, 6, seed);
        piecewise_point_work_case(1024, 4, 8, seed);
    }
}
