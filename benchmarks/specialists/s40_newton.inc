enum { NEWTON_CAP_NODES = 32, NEWTON_CAP_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { size_t work, bytes; } NewtonWorkCap;
typedef struct {
    const MeshNewtonPolynomialInput *model;
    const MeshNumberInput *point;
    const char *expected;
    size_t degree, output_bytes;
} NewtonWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, evaluating, exporting;
} NewtonWorkTrial;

static size_t newton_cap_resident(const NewtonWorkCase *test)
{
    /* Shared typed nodes, coefficients and evaluation point with limb
     * storage, and the independent comparison text. */
    return sizeof *test + sizeof *test->model + sizeof *test->point + sizeof(MeshRequest) +
           CANONICAL_BYTES + 2 * NEWTON_CAP_NODES * (sizeof(MeshNumberInput) + sizeof(uint32_t)) + 2 * sizeof(uint32_t);
}

static int64_t newton_cap_integer(const MeshNumberInput *value)
{
    const MeshIntegerInput input = value->numerator;
    if (value->positive_infinity || value->denominator.sign || value->denominator.limb_count)
        exit(2);
    if (!input.sign && !input.limb_count) return 0;
    if ((input.sign != -1 && input.sign != 1) || input.limb_count != 1 || !input.limbs || !*input.limbs)
        exit(2);
    return (int64_t)input.sign * *input.limbs;
}

static size_t newton_cap_unpack(const NewtonWorkCase *test, NewtonFixture *f)
{
    const MeshNewtonPolynomialInput *model = test->model;
    const MeshNumberInput *point = test->point;
    const size_t count = model->length;
    if (model->domain != MESH_DOMAIN_Q || !count || count > NEWTON_CAP_NODES || !model->nodes ||
        !model->coefficients || point->positive_infinity || point->numerator.sign != 1 ||
        point->denominator.sign != 1 || point->numerator.limb_count != 1 || point->denominator.limb_count != 1 ||
        !point->numerator.limbs || !point->denominator.limbs || *point->numerator.limbs != 3 ||
        *point->denominator.limbs != 2) exit(2);
    memset(f, 0, sizeof *f);
    size_t degree = 0;
    for (size_t i = 0; i < count; ++i) {
        f->nodes[i] = newton_cap_integer(&model->nodes[i]);
        f->coefficients[i] = newton_cap_integer(&model->coefficients[i]);
        if (f->coefficients[i]) degree = i;
        for (size_t j = 0; j < i; ++j)
            if (f->nodes[i] == f->nodes[j]) exit(2);
    }
    return degree;
}

static NewtonWorkCap newton_reference_cap(const NewtonWorkCase *test, bool explicit)
{
    const size_t count = test->model->length, degree = test->degree, triangular = degree * (degree + 1) / 2;
    /* §02 mesh.work.v1 source-level ceilings. Unpack the typed integers and
     * point, zero the parsed code by byte, and compare every pair of nodes.
     * 128 per node and 16 per pair cover indices, comparisons and loop
     * control. Nested Newton evaluation scans the stored tail and takes
     * at most degree scalar steps, with the dyadic scale carried exactly.
     * Explicit conversion initializes its monomials and basis by byte,
     * visits triangular basis entries and triangular+degree coefficient
     * entries, then scans the entire resulting monomial array. Each
     * weighted power needs at most its exponent in fixed-width steps.
     * The decimal output allowance covers sign, normalization, digit
     * extraction and reversal, and writing the exact canonical bytes. */
    const size_t parsing = 512 + sizeof(NewtonFixture) + 128 * count + 16 * (count * (count - 1) / 2);
    const size_t materialized = (count + 8) * sizeof(int64_t);
    const size_t nested = 128 + 24 * count + 48 * degree;
    const size_t monomial = 256 + materialized + 48 * (2 * triangular + 2 * degree + count) + 16 * triangular;
    const size_t workspace = sizeof(NewtonFixture) + CANONICAL_BYTES + 256;
    return (NewtonWorkCap){parsing + (explicit ? monomial : nested) + 4096 + test->output_bytes,
                           newton_cap_resident(test) + workspace + (explicit ? materialized : 0)};
}

static MeshApiStatus newton_reference_at_cap(const NewtonWorkCase *test, bool explicit, NewtonWorkCap bound, NewtonWorkCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    NewtonFixture f;
    const size_t degree = newton_cap_unpack(test, &f);
    if (degree != test->degree) exit(2);
    const size_t count = test->model->length;
    const int64_t numerator = explicit ? monomial_newton_value(&f, count, degree) : nested_newton_value(&f, count, degree);
    char output[CANONICAL_BYTES];
    /* The selected point makes the denominator 2^degree. */
    const size_t length = recurrence_cap_write_fraction(output, numerator, degree - 1);
    if (length != test->output_bytes || memcmp(output, test->expected, length)) exit(2);
    return MESH_OK;
}

static NewtonWorkTrial newton_mesh_at_cap(const NewtonWorkCase *test, bool pinned, NewtonWorkCap cap)
{
    const MeshRequest request = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = newton_cap_resident(test);
    config.budget.output_bytes = test->output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *polynomial = NULL, *point = NULL, *answer = NULL;
    MeshBlob blob = {0};
    NewtonWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "polynomial.newton@1", test->model, sizeof *test->model, &polynomial);
        if (trial.status != MESH_OK && polynomial) exit(2);
        if (trial.status == MESH_OK) {
            trial.status = mesh_value_import(ctx, "scalar.rational@1", test->point, sizeof *test->point, &point);
            if (trial.status != MESH_OK && point) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {polynomial, point};
        MeshValue *value = polynomial;
        trial.stage = "evaluate";
        trial.status = pinned ? mesh_call_specialist(ctx, "S40.evaluate.v1", &request, operands, 2, NULL, &value)
                              : mesh_call(ctx, &request, operands, 2, NULL, &value);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != polynomial) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial.stage = "export";
        trial.status = mesh_value_export(ctx, answer, "text/canonical", NULL, 0, &blob);
        trial.exporting = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (blob.size != test->output_bytes || memcmp(blob.data, test->expected, blob.size)) exit(2);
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
            used.emitted_bytes != (trial.status == MESH_OK ? test->output_bytes : 0)) exit(2);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(answer);
        mesh_value_release(point);
        mesh_value_release(polynomial);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t newton_mesh_minimum(const NewtonWorkCase *test, bool pinned, NewtonWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(newton_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (newton_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void newton_cap_adjacent(const char *label, const NewtonWorkCase *test, NewtonWorkCap cap,
                                NewtonWorkCap nested, NewtonWorkCap monomial, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const NewtonWorkTrial direct = newton_mesh_at_cap(test, true, cap);
    const NewtonWorkTrial routed = newton_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = newton_reference_at_cap(test, false, nested, cap);
    const MeshApiStatus b = newton_reference_at_cap(test, true, monomial, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_newton_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " nested=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static int64_t newton_cap_basis_sum(const NewtonFixture *f, size_t degree)
{
    /* Sum the Newton basis terms directly, aligning their dyadic powers.
     * Only the first seven nodes can enter a term. Their magnitudes are
     * at most 15, and coefficients have magnitudes <= 511. The sum of
     * absolute magnitudes after clearing denominators is below 8*511*35^7,
     * also bounding intermediate coefficients and powers in both references. */
    int64_t numerator = 0, basis = 1, scale = INT64_C(1) << degree;
    for (size_t i = 0; i <= degree; ++i) {
        numerator += f->coefficients[i] * basis * scale;
        if (i < degree) {
            basis *= 3 - 2 * f->nodes[i];
            scale /= 2;
        }
    }
    return numerator;
}

static void newton_work_cap_case(size_t count, size_t degree, unsigned width, uint32_t seed)
{
    if (!degree || degree > 7 || degree >= count || count > NEWTON_CAP_NODES || !width || width > 9) exit(2);
    uint32_t state = seed, node_limb[NEWTON_CAP_NODES], coefficient_limb[NEWTON_CAP_NODES];
    MeshNumberInput nodes[NEWTON_CAP_NODES], coefficients[NEWTON_CAP_NODES] = {0};
    const uint32_t mask = (UINT32_C(1) << width) - 1;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t word = matrix_word(&state);
        node_limb[i] = (uint32_t)(2 * i + 2) + ((word >> 16) & 1u);
        nodes[i] = (MeshNumberInput){.numerator = {i % 2 ? -1 : 1, 1, &node_limb[i]}};
        if (i <= degree) {
            coefficient_limb[i] = i == degree ? (mask + 1) / 2 : 1 + (word >> 8) % mask;
            coefficients[i].numerator = (MeshIntegerInput){word >> 31 ? -1 : 1, 1, &coefficient_limb[i]};
        }
    }
    const uint32_t three = 3, two = 2;
    const MeshNumberInput point = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshNewtonPolynomialInput model = {MESH_DOMAIN_Q, count, nodes, coefficients};
    char expected[CANONICAL_BYTES];
    NewtonWorkCase test = {&model, &point, expected, degree, 0};
    {
        NewtonFixture input;
        if (newton_cap_unpack(&test, &input) != degree) exit(2);
        fraction_text(expected, newton_cap_basis_sum(&input, degree), UINT64_C(1) << degree);
    }
    test.output_bytes = strlen(expected);
    const NewtonWorkCap nested = newton_reference_cap(&test, false), monomial = newton_reference_cap(&test, true);
    const NewtonWorkCap search = {UINT32_MAX, NEWTON_CAP_SEARCH_BYTES};
    const size_t direct_work = newton_mesh_minimum(&test, true, search, false);
    const size_t routed_work = newton_mesh_minimum(&test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_work, routed_work),
                                           recurrence_cap_max(nested.work, monomial.work));
    const NewtonWorkCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = newton_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = newton_mesh_minimum(&test, false, fixed_work, true);
    const NewtonWorkCap cap = {work, recurrence_cap_max(recurrence_cap_max(direct_bytes, routed_bytes),
                                                        recurrence_cap_max(nested.bytes, monomial.bytes))};
    BenchTimes samples = {0};
    NewtonWorkTrial direct = {.status = MESH_INTERNAL};
    NewtonWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, newton_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, newton_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, newton_reference_at_cap(&test, false, nested, cap)),
        MEASURE(samples.explicit_job, checked3, newton_reference_at_cap(&test, true, monomial, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    char label[140];
    snprintf(label, sizeof label, "nodes=%zu degree=%zu width=%u seed=%u point=3/2", count, degree, width, (unsigned)seed);
    print_times(&samples, true);
    printf("work_caps_newton %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=canonical:%zu result=%s"
           " nested=ok explicit=ok direct=ok routed=ok nested_upper_work=%zu explicit_upper_work=%zu"
           " nested_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_evaluate_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_evaluate_work=%zu routed_export_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, test.output_bytes, test.expected, nested.work, monomial.work, nested.bytes, monomial.bytes,
           direct_work, routed_work, NEWTON_CAP_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.evaluating, direct.exporting, routed.importing, routed.evaluating, routed.exporting,
           direct.peak, routed.peak);
    bench_timing_next_row();
    newton_cap_adjacent(label, &test, cap, nested, monomial, false);
    newton_cap_adjacent(label, &test, cap, nested, monomial, true);
}

static void run_newton_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        newton_work_cap_case(4, 3, 4, seed);
        newton_work_cap_case(9, 7, 9, seed);
        newton_work_cap_case(32, 7, 8, seed);
    }
}
