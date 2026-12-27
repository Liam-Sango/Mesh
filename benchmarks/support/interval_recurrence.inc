enum { INTERVAL_RECURRENCE_ORDER = 32, INTERVAL_RECURRENCE_INDEX = 128 };

typedef struct { uint64_t lower, upper; } RecurrenceEndpoints;

typedef struct {
    size_t order, index, active;
    unsigned grid_bits;
    bool negate;
    size_t slots[INTERVAL_RECURRENCE_ORDER];
    RecurrenceEndpoints coefficients[INTERVAL_RECURRENCE_ORDER], initial[INTERVAL_RECURRENCE_ORDER];
} EnclosedRecurrenceFixture;

static uint64_t interval_recurrence_accumulate(uint64_t total, uint64_t coefficient, uint64_t value)
{
    if (coefficient && value > (UINT64_MAX - total) / coefficient) exit(2);
    return total + coefficient * value;
}

/* For a_n, let b_n = 2^(grid_bits*(n+1))*a_n. Scaling a coefficient
 * at slot j by 2^(grid_bits*(order-j)) makes the recurrence for b
 * integral at every endpoint. All coefficients and initial magnitudes
 * are nonnegative, so every resulting term is monotone in every input,
 * even when a coefficient appears multiple times. */
static RecurrenceEndpoints interval_recurrence_rolling(const EnclosedRecurrenceFixture *f)
{
    RecurrenceEndpoints window[INTERVAL_RECURRENCE_ORDER];
    memcpy(window, f->initial, f->order * sizeof *window);
    for (size_t n = f->order; n <= f->index; ++n) {
        const size_t first = n % f->order;
        RecurrenceEndpoints term = {0};
        for (size_t j = 0; j < f->active; ++j) {
            const RecurrenceEndpoints c = f->coefficients[j], previous = window[(first + f->slots[j]) % f->order];
            term.lower = interval_recurrence_accumulate(term.lower, c.lower, previous.lower);
            term.upper = interval_recurrence_accumulate(term.upper, c.upper, previous.upper);
        }
        window[first] = term;
    }
    return window[f->index % f->order];
}

static uint64_t interval_recurrence_expand(const EnclosedRecurrenceFixture *f, const uint64_t *coefficients,
                                           const uint64_t *initial, size_t index)
{
    if (index < f->order) return initial[index];
    uint64_t term = 0;
    for (size_t j = 0; j < f->active; ++j) {
        if (!coefficients[j]) continue;
        const uint64_t child = interval_recurrence_expand(f, coefficients, initial, index - f->order + f->slots[j]);
        term = interval_recurrence_accumulate(term, coefficients[j], child);
    }
    return term;
}

static RecurrenceEndpoints interval_recurrence_corners(const EnclosedRecurrenceFixture *f, uint64_t corners)
{
    RecurrenceEndpoints result = {UINT64_MAX, 0};
    for (uint64_t corner = 0; corner < corners; ++corner) {
        uint64_t coefficients[INTERVAL_RECURRENCE_ORDER], initial[INTERVAL_RECURRENCE_ORDER];
        for (size_t j = 0; j < f->active; ++j)
            coefficients[j] = (corner >> j) & 1u ? f->coefficients[j].upper : f->coefficients[j].lower;
        for (size_t j = 0; j < f->order; ++j)
            initial[j] = (corner >> (f->active + j)) & 1u ? f->initial[j].upper : f->initial[j].lower;
        /* Every reference to an input uses the same corner's value. */
        const uint64_t term = interval_recurrence_expand(f, coefficients, initial, f->index);
        if (term < result.lower) result.lower = term;
        if (term > result.upper) result.upper = term;
    }
    return result;
}

static uint64_t interval_recurrence_expansion_bound(const EnclosedRecurrenceFixture *f, uint64_t corners)
{
    uint64_t calls[INTERVAL_RECURRENCE_INDEX + 1];
    for (size_t n = 0; n <= f->index; ++n) {
        calls[n] = 1;
        if (n < f->order) continue;
        for (size_t j = 0; j < f->active; ++j) {
            const uint64_t child = calls[n - f->order + f->slots[j]];
            calls[n] = calls[n] <= UINT64_MAX - child ? calls[n] + child : UINT64_MAX;
        }
    }
    return calls[f->index] <= UINT64_MAX / corners ? calls[f->index] * corners : UINT64_MAX;
}

static MeshInterval interval_recurrence_encode(RecurrenceEndpoints value, unsigned scale, bool negate)
{
    /* Keep exact dyadics when converting the reference and all fixture
     * inputs to binary64. The largest exponent tested is 645. */
    if (value.upper > (UINT64_C(1) << 53) || value.lower > value.upper || scale > 645) exit(2);
    const double lower = ldexp((double)value.lower, -(int)scale), upper = ldexp((double)value.upper, -(int)scale);
    return negate ? (MeshInterval){-upper, -lower} : (MeshInterval){lower, upper};
}

static void interval_recurrence_verify(MeshInterval result, MeshInterval exact, double margin)
{
    if (!isfinite(result.lower) || !isfinite(result.upper) || result.lower > exact.lower ||
        result.upper < exact.upper || exact.lower - result.lower > margin || result.upper - exact.upper > margin) {
        fprintf(stderr, "interval recurrence got [%a,%a] for exact [%a,%a] with excess margin %a\n",
                result.lower, result.upper, exact.lower, exact.upper, margin);
        exit(2);
    }
}

static MeshApiStatus interval_recurrence_call(MeshContext *ctx, const MeshRequest *request, const MeshValue *const *input,
                                             const MeshPolicy *policy, bool pinned, MeshValue **out)
{
    if (pinned) return mesh_call_specialist(ctx, "S30.recurrence.term.v1", request, input, 1, policy, out);
    return mesh_call(ctx, request, input, 1, policy, out);
}

static bool interval_recurrence_budget_trial(const MeshRecurrenceInput *model, const MeshRequest *request,
                                            const MeshPolicy *policy, size_t cap, bool pinned, bool require_query)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap;
    config.budget.live_bytes = PROCESS_BYTES;
    config.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    MeshApiStatus status = mesh_value_import(ctx, "sequence.linear_recurrence@1", model, sizeof *model, &input);
    if (!require_query && status == MESH_BUDGET) {
        if (input) exit(2);
        CHECK(mesh_context_destroy(ctx));
        return false;
    }
    CHECK(status);
    const MeshValue *operands[] = {input};
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result = input;
    status = interval_recurrence_call(ctx, request, operands, policy, pinned, &result);
    if (status == MESH_BUDGET) {
        const MeshAccounting after = mesh_context_usage(ctx);
        if (result != input || before.live_bytes != after.live_bytes || before.emitted_bytes != after.emitted_bytes ||
            before.charged_work > after.charged_work) exit(2);
    } else {
        CHECK(status);
        if (result == input) exit(2);
        /* The boundary is for producing the value. Decoding is separately
         * verified and metered by the main comparison. */
        MeshValueInfo info;
        CHECK(mesh_value_describe(result, &info));
        if (info.domain != MESH_DOMAIN_INTERVAL || info.guarantee != MESH_PRECISION_ENCLOSED) exit(2);
        mesh_value_release(result);
    }
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
    return status == MESH_OK;
}

static void interval_recurrence_refusal(const char *label, const MeshRecurrenceInput *model, const MeshRequest *request,
                                       const MeshPolicy *policy, MeshInterval exact)
{
    size_t minimum[2];
    for (size_t mode = 0; mode < 2; ++mode) {
        size_t lo = 0, hi = UINT32_MAX;
        const bool pinned = mode == 0;
        if (!interval_recurrence_budget_trial(model, request, policy, hi, pinned, true)) exit(2);
        while (hi - lo > 1) {
            const size_t mid = lo + (hi - lo) / 2;
            if (interval_recurrence_budget_trial(model, request, policy, mid, pinned, false)) hi = mid;
            else lo = mid;
        }
        if (interval_recurrence_budget_trial(model, request, policy, lo, pinned, true) ||
            !interval_recurrence_budget_trial(model, request, policy, hi, pinned, true)) exit(2);
        minimum[mode] = hi;
    }
    printf("recurrence_interval_refusal %s typed_bits=64 direct_min_work=%zu routed_min_work=%zu"
           " direct_below=budget routed_below=budget exact_lo=%a exact_hi=%a\n",
           label, minimum[0], minimum[1], exact.lower, exact.upper);
}

static void interval_recurrence_compare(const EnclosedRecurrenceFixture *f, const MeshRecurrenceInput *model,
                                        const MeshRequest *request, const char *label, double construction,
                                        size_t input_bytes, bool check_boundary)
{
    const uint64_t corners = UINT64_C(1) << (f->order + f->active);
    const uint64_t explicit_calls = interval_recurrence_expansion_bound(f, corners);
    const bool enumerate = explicit_calls <= UINT64_C(65536);
    const unsigned scale = f->grid_bits * (unsigned)(f->index + 1);
    const RecurrenceEndpoints reference = interval_recurrence_rolling(f);
    const MeshInterval exact = interval_recurrence_encode(reference, scale, f->negate);
    const double margin = fmax(fabs(exact.lower), fabs(exact.upper)) * 0x1p-40;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.use_abs_tolerance = true;
    policy.abs_tolerance = nextafter((exact.upper - exact.lower) + 2 * margin, INFINITY);
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = PROCESS_BYTES - input_bytes;
    config.budget.max_coefficient_bits = 64;
    MeshContext *ctx = NULL;
    MeshValue *input = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    double start = now();
    CHECK(mesh_value_import(ctx, "sequence.linear_recurrence@1", model, sizeof *model, &input));
    const double import = now() - start;
    const size_t import_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo info;
    CHECK(mesh_value_describe(input, &info));
    if (info.domain != MESH_DOMAIN_INTERVAL || info.coefficient_bits_upper != 64) exit(2);

    const MeshValue *operands[] = {input};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId source, output;
    start = now();
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &source));
    CHECK(mesh_graph_add(graph, request, &source, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, &policy, &plan));
    const double planning = now() - start;
    const size_t planning_work = mesh_context_usage(ctx).charged_work - import_work;
    MeshBlob explain = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explain));
    printf("route=%s\n", (const char *)explain.data);
    mesh_blob_release(ctx, &explain);

    double structured[REPS], structured_encoding[REPS], explicit_time[REPS], explicit_encoding[REPS];
    double mesh_calls[3][REPS], mesh_decodes[3][REPS];
    size_t work[3] = {0};
    double maximum_excess = 0;
    for (size_t repeat = 0; repeat < REPS; ++repeat) {
        start = now();
        const RecurrenceEndpoints rolling = interval_recurrence_rolling(f);
        structured[repeat] = now() - start;
        start = now();
        const MeshInterval conventional = interval_recurrence_encode(rolling, scale, f->negate);
        structured_encoding[repeat] = now() - start;
        if (rolling.lower != reference.lower || rolling.upper != reference.upper) exit(2);
        interval_recurrence_verify(conventional, exact, margin);
        if (enumerate) {
            start = now();
            const RecurrenceEndpoints corners_range = interval_recurrence_corners(f, corners);
            explicit_time[repeat] = now() - start;
            start = now();
            const MeshInterval explicit_range = interval_recurrence_encode(corners_range, scale, f->negate);
            explicit_encoding[repeat] = now() - start;
            if (corners_range.lower != reference.lower || corners_range.upper != reference.upper) exit(2);
            interval_recurrence_verify(explicit_range, exact, margin);
        }
        for (size_t method = 0; method < 3; ++method) {
            MeshValue *value = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            start = now();
            if (method == 2) CHECK(mesh_plan_run(ctx, plan, operands, 1, &value, 1));
            else CHECK(interval_recurrence_call(ctx, request, operands, &policy, method == 0, &value));
            mesh_calls[method][repeat] = now() - start;
            work[method] = mesh_context_usage(ctx).charged_work - before;
            MeshInterval result;
            start = now();
            CHECK(mesh_value_get_interval(ctx, value, &result));
            mesh_decodes[method][repeat] = now() - start;
            interval_recurrence_verify(result, exact, margin);
            maximum_excess = fmax(maximum_excess, fmax(exact.lower - result.lower, result.upper - exact.upper));
            mesh_value_release(value);
        }
    }
    const size_t peak = mesh_context_usage(ctx).peak_bytes;
    const size_t conventional_bytes = sizeof *f + INTERVAL_RECURRENCE_ORDER * sizeof(RecurrenceEndpoints) + sizeof(MeshInterval);
    if (peak > config.budget.live_bytes || conventional_bytes > config.budget.live_bytes) exit(2);
    printf("%s corners=%" PRIu64 " explicit_calls_upper=%" PRIu64 " input_bytes=%zu stored_bytes=%zu peak_bytes=%zu"
           " cap_bytes=%zu structured_payload_bytes=%zu output=interval:%zu result_lo=%a result_hi=%a"
           " abs_tolerance=%a excess_margin=%a max_excess=%a construction_us=%.3f import_us=%.3f plan_us=%.3f"
           " import_work=%zu plan_work=%zu direct_work=%zu routed_work=%zu reuse_work=%zu",
           label, corners, explicit_calls, input_bytes, info.stored_bytes, peak, (size_t)PROCESS_BYTES,
           input_bytes + conventional_bytes, sizeof(MeshInterval), exact.lower, exact.upper, policy.abs_tolerance, margin,
           maximum_excess, construction * 1e6, import * 1e6, planning * 1e6, import_work, planning_work, work[0], work[1], work[2]);
    report("structured", structured);
    report("structured_encode", structured_encoding);
    if (enumerate) {
        report("enumeration", explicit_time);
        report("enumeration_encode", explicit_encoding);
    } else {
        printf(" enumeration=not_run_analytic_upper_%" PRIu64 "_calls", explicit_calls);
    }
    const char *methods[] = {"direct", "routed", "reuse"};
    const char *decodes[] = {"direct_decode", "routed_decode", "reuse_decode"};
    for (size_t method = 0; method < 3; ++method) {
        report(methods[method], mesh_calls[method]);
        report(decodes[method], mesh_decodes[method]);
    }
    puts("");
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
    if (check_boundary) interval_recurrence_refusal(label, model, request, &policy, exact);
}

static void interval_recurrence_case(size_t order, size_t index, size_t active, unsigned grid_bits, unsigned span,
                                     uint32_t seed, bool check_boundary)
{
    if (!order || order > INTERVAL_RECURRENCE_ORDER || index > INTERVAL_RECURRENCE_INDEX || !active ||
        active > order || order + active >= 64 || !grid_bits || grid_bits > 5 || !span || span > 4) exit(2);
    /* Long fixtures use coefficients in [0,1] in the normalized
     * recurrence to keep their exact reference numerators representable. */
    if (index > 24 && span != 1) exit(2);
    const double start = now();
    uint32_t random = seed;
    EnclosedRecurrenceFixture reference = {.order = order, .index = index, .active = active,
                                            .grid_bits = grid_bits, .negate = seed == 2};
    MeshNumberInput coefficients[INTERVAL_RECURRENCE_ORDER] = {0}, initial[INTERVAL_RECURRENCE_ORDER] = {0};
    for (size_t j = 0; j < active; ++j) {
        const size_t slot = active == 1 ? 0 : j * (order - 1) / (active - 1);
        const uint64_t lower = index > 24 ? 0 : 1 + (matrix_word(&random) >> 31);
        reference.slots[j] = slot;
        reference.coefficients[j] = (RecurrenceEndpoints){lower, lower + span};
        coefficients[slot].interval = interval_recurrence_encode(reference.coefficients[j], grid_bits * (unsigned)(order - slot), false);
    }
    for (size_t j = 0; j < order; ++j) {
        const uint64_t lower = 1 + (matrix_word(&random) >> 8) % 3;
        reference.initial[j] = (RecurrenceEndpoints){lower, lower + 1};
        initial[j].interval = interval_recurrence_encode(reference.initial[j], grid_bits * (unsigned)(j + 1), reference.negate);
    }
    const MeshRecurrenceInput model = {MESH_DOMAIN_INTERVAL, order, coefficients, initial};
    const double construction = now() - start;
    const MeshAttr at = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = index};
    const MeshRequest request = {"sequence.term", &at, 1};
    char label[185];
    snprintf(label, sizeof label,
             "recurrence_interval order=%zu index=%zu active=%zu grid_bits=%u span=%u seed=%u initial=%s",
             order, index, active, grid_bits, span, (unsigned)seed, reference.negate ? "negative" : "positive");
    interval_recurrence_compare(&reference, &model, &request, label, construction, 2 * order * sizeof *initial, check_boundary);
}

static void run_interval_recurrence_comparisons(void)
{
    const size_t orders[] = {1, 2, 4, 8, 16, 32}, indices[] = {8, 12, 16, 24, 48, 96, 128};
    const size_t sparsities[] = {1, 3, 4, 8};
    const unsigned grids[] = {1, 3, 5}, spans[] = {2, 4};
    const size_t dimensions = sizeof orders / sizeof *orders - (SIZE_MAX <= UINT32_MAX);
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < dimensions; ++i)
            interval_recurrence_case(orders[i], orders[i] + 2, orders[i] == 1 ? 1 : 2, 2, 1, seed, orders[i] == 2);
        for (size_t i = 0; i < sizeof indices / sizeof *indices; ++i)
            interval_recurrence_case(8, indices[i], 2, 2, 1, seed, false);
        for (size_t i = 0; i < sizeof sparsities / sizeof *sparsities; ++i)
            interval_recurrence_case(8, 16, sparsities[i], 2, 1, seed, false);
        for (size_t i = 0; i < sizeof grids / sizeof *grids; ++i)
            interval_recurrence_case(4, 8, 2, grids[i], 1, seed, false);
        for (size_t i = 0; i < sizeof spans / sizeof *spans; ++i)
            interval_recurrence_case(4, 8, 2, 2, spans[i], seed, false);
    }
}
