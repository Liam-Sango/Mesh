enum { BOX_CAP_AXES = 7, BOX_CAP_RANK = 3, BOX_CAP_TERMS = 4, BOX_CAP_BYTES = 1024 * 1024 };

typedef struct {
    size_t axes, rank, degree, monomials, terms;
    uint64_t labels[BOX_CAP_AXES];
    MeshUnivariateInput factors[BOX_CAP_AXES * BOX_CAP_RANK];
    MeshPolynomialTermInput coefficients[BOX_CAP_AXES * BOX_CAP_RANK][BOX_CAP_TERMS];
    uint32_t magnitudes[BOX_CAP_AXES * BOX_CAP_RANK][BOX_CAP_TERMS];
    MeshNumberInput endpoints[2][BOX_CAP_AXES];
    uint32_t endpoint_magnitudes[2][BOX_CAP_AXES];
    int64_t expected;
} BoxIntegralFixture;

typedef struct {
    CpWorkTrial trial;
    size_t stored, bits;
    double times[3];
} BoxIntegralTrial;

static const MeshRequest box_integral_request = {.operation_id = "calculus.box_integral"};
static const char box_integral_pin[] = "S26.cp.integral.v1";

static void box_integral_fixture(BoxIntegralFixture *f, size_t axes, size_t rank, size_t degree,
                                 unsigned width, uint32_t seed)
{
    if (!axes || axes > BOX_CAP_AXES || !rank || rank > BOX_CAP_RANK || !degree ||
        degree >= BOX_CAP_TERMS || !width || width > 8) exit(2);
    *f = (BoxIntegralFixture){.axes = axes, .rank = rank, .degree = degree, .monomials = 1};
    uint32_t state = seed;
    for (size_t i = 0; i < axes; ++i) {
        f->labels[i] = 7 + 11 * (axes - i);
        const size_t arity = degree + 1 - (degree > 1 && (i + seed) % 3 == 0);
        f->monomials *= arity;
        const int64_t lower = next_tensor_word(&state) & 1u ? -1 : 0;
        const int64_t endpoints[] = {lower, lower + 2};
        for (size_t side = 0; side < 2; ++side) {
            const int64_t point = endpoints[side];
            f->endpoint_magnitudes[side][i] = (uint32_t)(point < 0 ? -point : point);
            if (point)
                f->endpoints[side][i].numerator = (MeshIntegerInput){point < 0 ? -1 : 1, 1,
                                                                   &f->endpoint_magnitudes[side][i]};
        }
        for (size_t r = 0; r < rank; ++r) {
            const size_t k = r * axes + i;
            f->factors[k] = (MeshUnivariateInput){MESH_DOMAIN_Q, arity, f->coefficients[k]};
            f->terms += arity;
            for (size_t t = 0; t < arity; ++t) {
                const uint32_t word = next_tensor_word(&state);
                const uint64_t power = t + 1 == arity ? degree : t;
                const bool wide = i == 0 && t == 0;
                const uint32_t high_bit = UINT32_C(1) << (width - 1);
                const uint32_t scale = wide ? high_bit + word % high_bit : t == 0 ? 3 : 1;
                f->magnitudes[k][t] = (uint32_t)(power + 1) * scale;
                f->coefficients[k][t] = (MeshPolynomialTermInput){power,
                    {.numerator = {(word & 0x40u) ? -1 : 1, 1, &f->magnitudes[k][t]}}};
            }
        }
    }
}

static int64_t box_integral_integer(const MeshNumberInput *value)
{
    const MeshIntegerInput n = value->numerator;
    return n.sign ? n.sign * (int64_t)n.limbs[0] : 0;
}

static int64_t box_integral_power(int64_t value, uint64_t exponent)
{
    int64_t result = 1;
    for (uint64_t i = 0; i < exponent; ++i) result *= value;
    return result;
}

static int64_t box_integral_delta(const BoxIntegralFixture *f, size_t axis, uint64_t power)
{
    return box_integral_power(box_integral_integer(&f->endpoints[1][axis]), power) -
           box_integral_power(box_integral_integer(&f->endpoints[0][axis]), power);
}

static int64_t box_integral_simpson(const BoxIntegralFixture *f)
{
    size_t points = 1;
    int64_t denominator = 1, weighted = 0;
    for (size_t i = 0; i < f->axes; ++i) {
        points *= 3;
        denominator *= 3;
    }
    /* Each box width is two. Tensor-product Simpson quadrature is exact
     * through degree three per axis and has denominator 3^axes. At all
     * sample points, the absolute sum of a narrow factor is at most 51,
     * and a wide factor at most 303. The whole weighted absolute sum
     * is at most 3*303*51^6*6^7, within i64. */
    for (size_t sample = 0; sample < points; ++sample) {
        size_t coordinates = sample;
        int64_t point[BOX_CAP_AXES], weight = 1, sum = 0;
        for (size_t i = 0; i < f->axes; ++i) {
            const size_t digit = coordinates % 3;
            coordinates /= 3;
            point[i] = box_integral_integer(&f->endpoints[0][i]) + (int64_t)digit;
            if (digit == 1) weight *= 4;
        }
        for (size_t r = 0; r < f->rank; ++r) {
            int64_t product = 1;
            for (size_t i = 0; i < f->axes; ++i) {
                const MeshUnivariateInput *factor = &f->factors[r * f->axes + i];
                int64_t value = 0;
                for (size_t t = factor->term_count; t-- > 0;) {
                    const MeshPolynomialTermInput *term = &factor->terms[t];
                    value += box_integral_integer(&term->coefficient) * box_integral_power(point[i], term->exponent);
                }
                product *= value;
            }
            sum += product;
        }
        weighted += weight * sum;
    }
    if (weighted % denominator) exit(2);
    return weighted / denominator;
}

static int64_t box_integral_factored(const BoxIntegralFixture *f)
{
    int64_t total = 0;
    for (size_t r = 0; r < f->rank; ++r) {
        int64_t product = 1;
        for (size_t i = 0; i < f->axes; ++i) {
            const MeshUnivariateInput *factor = &f->factors[r * f->axes + i];
            int64_t local = 0;
            for (size_t t = 0; t < factor->term_count; ++t) {
                const MeshPolynomialTermInput *term = &factor->terms[t];
                const int64_t power = (int64_t)term->exponent + 1;
                const int64_t c = box_integral_integer(&term->coefficient);
                if (c % power) exit(2);
                local += (c / power) * box_integral_delta(f, i, (uint64_t)power);
            }
            product *= local;
        }
        total += product;
    }
    return total;
}

static int64_t box_integral_expanded(const BoxIntegralFixture *f)
{
    int64_t *dense = calloc(f->monomials, sizeof *dense);
    if (!dense) exit(1);
    for (size_t r = 0; r < f->rank; ++r)
        for (size_t monomial = 0; monomial < f->monomials; ++monomial) {
            size_t coordinates = monomial;
            int64_t product = 1;
            for (size_t i = 0; i < f->axes; ++i) {
                const MeshUnivariateInput factor = f->factors[r * f->axes + i];
                product *= box_integral_integer(&factor.terms[coordinates % factor.term_count].coefficient);
                coordinates /= factor.term_count;
            }
            dense[monomial] += product;
        }
    int64_t total = 0;
    for (size_t monomial = 0; monomial < f->monomials; ++monomial) {
        size_t coordinates = monomial;
        int64_t numerator = 1, denominator = 1;
        for (size_t i = 0; i < f->axes; ++i) {
            const MeshUnivariateInput factor = f->factors[i];
            const uint64_t power = factor.terms[coordinates % factor.term_count].exponent + 1;
            coordinates /= factor.term_count;
            numerator *= box_integral_delta(f, i, power);
            denominator *= (int64_t)power;
        }
        if (dense[monomial] % denominator) exit(2);
        total += (dense[monomial] / denominator) * numerator;
    }
    free(dense);
    return total;
}

static size_t box_integral_resident(void)
{
    return sizeof(BoxIntegralFixture) + sizeof(MeshContinuousCpInput) + 2 * sizeof(MeshNumericVectorInput) +
           sizeof box_integral_request;
}

static CpWorkLimit box_integral_reference_limit(const BoxIntegralFixture *f, bool explicit)
{
    const size_t dense = explicit ? f->monomials * sizeof(int64_t) : 0;
    /* mesh.work.v1 ceilings include bounded integer powers, index and
     * loop control, and data moves. Factored integration allows 192
     * units per local monomial and 32 per factor. Dense construction
     * allows 104 per axis of each expanded coefficient, plus 40 to
     * merge it. A second scan allows 224 per axis and 64 per monomial. */
    const size_t factored = 192 * f->terms + 32 * f->axes * f->rank + 32 * f->rank;
    const size_t expanded = f->monomials * (f->rank * (104 * f->axes + 40) + 224 * f->axes + 64) + dense;
    return (CpWorkLimit){(explicit ? expanded : factored) + 256 + sizeof(int64_t),
                         box_integral_resident() + dense + 256 + sizeof(int64_t)};
}

static MeshApiStatus box_integral_reference_at_cap(const BoxIntegralFixture *f, bool explicit,
                                                    CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    const int64_t actual = explicit ? box_integral_expanded(f) : box_integral_factored(f);
    sink = actual;
    if (actual != f->expected) exit(2);
    return MESH_OK;
}

static MeshApiStatus box_integral_import(MeshContext *ctx, const BoxIntegralFixture *f, MeshValue **out)
{
    const MeshContinuousCpInput model = {MESH_DOMAIN_Q, f->axes, f->rank, f->labels, f->factors,
                                         f->axes * f->rank, NULL, NULL};
    MeshApiStatus status = mesh_value_import(ctx, "function.continuous_cp@1", &model, sizeof model, &out[0]);
    if (status != MESH_OK && out[0]) exit(2);
    for (size_t side = 0; status == MESH_OK && side < 2; ++side) {
        const MeshNumericVectorInput input = {MESH_DOMAIN_Q, f->axes, f->labels, f->endpoints[side]};
        status = mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &out[side + 1]);
        if (status != MESH_OK && out[side + 1]) exit(2);
    }
    return status;
}

static MeshApiStatus box_integral_context(CpWorkLimit cap, size_t bytes, MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = box_integral_resident();
    config.budget.output_bytes = bytes;
    return mesh_context_create(&config, ctx);
}

static BoxIntegralTrial box_integral_mesh_at_cap(const BoxIntegralFixture *f, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *inputs[3] = {0}, *answer = NULL;
    BoxIntegralTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    trial->status = box_integral_context(cap, sizeof(int64_t), &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = box_integral_import(ctx, f, inputs);
        run.times[0] = now() - start;
        trial->importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial->status == MESH_OK) {
        for (size_t i = 0; i < 3; ++i) {
            MeshValueInfo info;
            CHECK(mesh_value_describe(inputs[i], &info));
            if (info.domain != MESH_DOMAIN_Q) exit(2);
            if (i == 0) {
                if (info.rank_upper != f->rank) exit(2);
                run.bits = info.coefficient_bits_upper;
            }
            run.stored += info.stored_bytes;
        }
        const MeshValue *args[] = {inputs[0], inputs[1], inputs[2]};
        MeshValue *result = inputs[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        trial->stage = "integrate";
        const double start = now();
        trial->status = pinned ? mesh_call_specialist(ctx, box_integral_pin, &box_integral_request, args, 3, NULL, &result)
                               : mesh_call(ctx, &box_integral_request, args, 3, NULL, &result);
        run.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial->summing = after.charged_work - before.charged_work;
        if (trial->status == MESH_OK) answer = result;
        else if (result != inputs[0] || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes)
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
        const MeshAccounting usage = mesh_context_usage(ctx);
        trial->work = usage.charged_work;
        trial->peak = usage.peak_bytes;
        if (strcmp(usage.work_model, "mesh.work.v1") || usage.charged_work > cap.work || usage.peak_bytes > cap.bytes ||
            usage.emitted_bytes != (trial->status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        for (size_t i = 0; i < 3; ++i) mesh_value_release(inputs[i]);
        CHECK(mesh_context_destroy(ctx));
    }
    return run;
}

static size_t box_integral_minimum(const BoxIntegralFixture *f, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    CHECK(box_integral_mesh_at_cap(f, pinned, cap).trial.status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (box_integral_mesh_at_cap(f, pinned, cap).trial.status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void box_integral_explain(const BoxIntegralFixture *f, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *inputs[3] = {0};
    MeshNodeId slots[3], output;
    CHECK(box_integral_context(cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(box_integral_import(ctx, f, inputs));
    const MeshValue *args[] = {inputs[0], inputs[1], inputs[2]};
    CHECK(mesh_graph_create(ctx, &graph));
    for (size_t i = 0; i < 3; ++i) CHECK(mesh_graph_input(graph, i, &slots[i]));
    CHECK(mesh_graph_add(graph, &box_integral_request, slots, 3, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, args, 3, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    if (!strstr(explanation.data, "implementation=S26.cp.integral.v1")) exit(2);
    printf("route=%s\n", box_integral_pin);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    for (size_t i = 0; i < 3; ++i) mesh_value_release(inputs[i]);
    CHECK(mesh_context_destroy(ctx));
}

static void box_integral_adjacent(const char *label, const BoxIntegralFixture *f, CpWorkLimit cap,
                                  CpWorkLimit factored, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const CpWorkTrial direct = box_integral_mesh_at_cap(f, true, cap).trial,
                      routed = box_integral_mesh_at_cap(f, false, cap).trial;
    const MeshApiStatus a = box_integral_reference_at_cap(f, false, factored, cap),
                        b = box_integral_reference_at_cap(f, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_continuous_integral_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " factored=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, cp_cap_status(a), cp_cap_status(b),
           cp_cap_status(direct.status), cp_cap_status(routed.status), direct.stage, routed.stage);
}

static void box_integral_work_case(size_t axes, size_t rank, size_t degree, unsigned width, uint32_t seed)
{
    const double start = now();
    BoxIntegralFixture f;
    box_integral_fixture(&f, axes, rank, degree, width, seed);
    const double construction = now() - start;
    f.expected = box_integral_simpson(&f);
    const CpWorkLimit factored = box_integral_reference_limit(&f, false), explicit = box_integral_reference_limit(&f, true);
    const CpWorkLimit search = {UINT32_MAX, BOX_CAP_BYTES};
    const size_t pin_work = box_integral_minimum(&f, true, search, false),
                 auto_work = box_integral_minimum(&f, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(factored.work, explicit.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = box_integral_minimum(&f, true, search_bytes, true),
                 auto_bytes = box_integral_minimum(&f, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(factored.bytes, explicit.bytes))};
    box_integral_explain(&f, search);
    BoxIntegralTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][3] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], box_integral_reference_at_cap(&f, false, factored, cap)),
        MEASURE(baseline[1], status[1], box_integral_reference_at_cap(&f, true, explicit, cap)),
        MEASURE_PHASES(NULL, times[0], 3, paths[0], paths[0].trial.status, box_integral_mesh_at_cap(&f, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2]),
        MEASURE_PHASES(NULL, times[1], 3, paths[1], paths[1].trial.status, box_integral_mesh_at_cap(&f, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2]));
    CHECK(status[0]);
    CHECK(status[1]);
    CHECK(paths[0].trial.status);
    CHECK(paths[1].trial.status);
    char label[148];
    snprintf(label, sizeof label, "axes=%zu rank=%zu degree=%zu bits=%zu seed=%" PRIu32 " monomials=%zu",
             f.axes, f.rank, f.degree, paths[0].bits, seed, f.monomials);
    printf("work_caps_continuous_integral %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " factored=ok explicit=ok direct=ok routed=ok input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " factored_upper_work=%zu explicit_upper_work=%zu factored_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           label, cap.work, cap.bytes, sizeof f.expected, f.expected, box_integral_resident(), paths[0].stored,
           construction * 1e6, factored.work, explicit.work, factored.bytes, explicit.bytes,
           pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("factored", &baseline[0]);
    report_series("explicit", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "integrate", "decode"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_integrate_work=%zu %s_decode_work=%zu",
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
    box_integral_adjacent(label, &f, cap, factored, explicit, false);
    box_integral_adjacent(label, &f, cap, factored, explicit, true);
}

static void run_continuous_integral_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        box_integral_work_case(2, 1, 1, 4, seed);
        box_integral_work_case(4, 2, 2, 6, seed);
        box_integral_work_case(7, 3, 3, 8, seed);
    }
}
