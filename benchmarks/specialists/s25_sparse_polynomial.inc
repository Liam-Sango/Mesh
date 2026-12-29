typedef struct {
    MeshUnivariateInput polynomial;
    MeshNumberInput point;
    size_t degree, resident;
    int64_t expected;
} SparsePolynomialWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, evaluating, decoding;
} SparsePolynomialWorkTrial;

static int64_t sparse_polynomial_cap_integer(const MeshNumberInput *input)
{
    const MeshIntegerInput num = input->numerator;
    if ((num.sign != -1 && num.sign != 1) || num.limb_count != 1 || !num.limbs ||
        !*num.limbs || *num.limbs > UINT16_MAX || input->denominator.limb_count || input->positive_infinity) exit(2);
    return (int64_t)num.sign * *num.limbs;
}

static int64_t sparse_polynomial_horner(const MeshUnivariateInput *model, int64_t point,
                                        const int64_t *coefficients)
{
    const MeshPolynomialTermInput *terms = model->terms;
    if (point == -1) {
        int64_t result = 0;
        for (size_t i = 0; i < model->term_count; ++i)
            result += (terms[i].exponent & 1u) ? -coefficients[i] : coefficients[i];
        return result;
    }
    size_t i = model->term_count - 1;
    int64_t value = coefficients[i];
    while (i) {
        const uint64_t gap = terms[i].exponent - terms[i - 1].exponent;
        const int64_t scale = INT64_C(1) << gap;
        value = value * (point < 0 && (gap & 1u) ? -scale : scale) + coefficients[i - 1];
        --i;
    }
    return value;
}

static int64_t sparse_polynomial_dense_horner(const SparsePolynomialWorkCase *test, int64_t point,
                                              const int64_t *coefficients)
{
    const size_t degree = test->degree;
    int64_t *dense = calloc(degree + 1, sizeof *dense);
    if (!dense) exit(1);
    for (size_t i = 0; i < test->polynomial.term_count; ++i)
        dense[test->polynomial.terms[i].exponent] = coefficients[i];
    int64_t value = dense[degree];
    for (size_t i = degree; i; --i) value = point * value + dense[i - 1];
    free(dense);
    return value;
}

static RecurrenceWorkCap sparse_polynomial_reference_cap(const SparsePolynomialWorkCase *test, bool dense)
{
    const size_t terms = test->polynomial.term_count, degree = test->degree;
    const size_t cells = (degree + 1) * sizeof(int64_t);
    /* §02 mesh.work.v1 source-level ceilings. Both jobs validate and unpack
     * each typed signed coefficient and increasing exponent. Sparse Horner
     * allows gap subtraction, power-of-two shift, sign selection, product,
     * sum and loop control per term. Dense Horner zeroes every coefficient
     * byte, scatters stored terms and visits every dense slot, including
     * multiply/add, indexing and loop control. Count the i64 result write. */
    const size_t parsing = 512 + 96 * terms;
    const size_t evaluation = dense ? cells + 32 * terms + 40 * degree : 48 * terms;
    const size_t scratch = UNIVARIATE_TERMS * sizeof(int64_t) + (dense ? cells : 0);
    return (RecurrenceWorkCap){parsing + evaluation + sizeof(int64_t),
                               test->resident + scratch + 256 + sizeof(int64_t)};
}

static MeshApiStatus sparse_polynomial_reference_at_cap(const SparsePolynomialWorkCase *test, bool dense,
                                                         RecurrenceWorkCap bound, RecurrenceWorkCap cap,
                                                         int64_t *out)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const MeshUnivariateInput *model = &test->polynomial;
    const size_t terms = model->term_count;
    const int64_t point = sparse_polynomial_cap_integer(&test->point);
    if (model->domain != MESH_DOMAIN_Z || !terms || terms > UNIVARIATE_TERMS || !model->terms ||
        model->terms[0].exponent || model->terms[terms - 1].exponent != test->degree ||
        (point != -1 && ((point != 2 && point != -2) || test->degree > 23))) exit(2);
    int64_t coefficients[UNIVARIATE_TERMS];
    for (size_t i = 0; i < terms; ++i) {
        if (i && model->terms[i - 1].exponent >= model->terms[i].exponent) exit(2);
        coefficients[i] = sparse_polynomial_cap_integer(&model->terms[i].coefficient);
    }
    /* A partial Horner result is bounded by the sum of shifted magnitudes.
     * Here that is at most 16 * 65535 * 2^23, far inside signed i64. */
    *out = dense ? sparse_polynomial_dense_horner(test, point, coefficients)
                 : sparse_polynomial_horner(model, point, coefficients);
    return MESH_OK;
}

static MeshApiStatus sparse_polynomial_reference_trial(const SparsePolynomialWorkCase *test, bool dense,
                                                       RecurrenceWorkCap bound, RecurrenceWorkCap cap)
{
    int64_t result = INT64_MIN;
    const MeshApiStatus status = sparse_polynomial_reference_at_cap(test, dense, bound, cap, &result);
    if (result != (status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
    return status;
}

static SparsePolynomialWorkTrial sparse_polynomial_mesh_at_cap(const SparsePolynomialWorkCase *test, bool pinned,
                                                                RecurrenceWorkCap cap)
{
    const MeshRequest request = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *poly = NULL, *point = NULL, *answer = NULL;
    SparsePolynomialWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import_poly";
        trial.status = mesh_value_import(ctx, "polynomial.univariate@1", &test->polynomial, sizeof test->polynomial, &poly);
        if (trial.status != MESH_OK && poly) exit(2);
        if (trial.status == MESH_OK) {
            trial.stage = "import_point";
            trial.status = mesh_value_import(ctx, "scalar.rational@1", &test->point, sizeof test->point, &point);
            if (trial.status != MESH_OK && point) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {poly, point};
        MeshValue *result = poly;
        trial.stage = "evaluate";
        trial.status = pinned ? mesh_call_specialist(ctx, "S25.poly.evaluate.v1", &request, operands, 2, NULL, &result)
                              : mesh_call(ctx, &request, operands, 2, NULL, &result);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = result;
        else if (result != poly) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Q || info.guarantee != MESH_PRECISION_EXACT ||
            strcmp(info.format_id, "scalar.rational@1")) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t value = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &value);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (value != (trial.status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
        if (trial.status == MESH_OK) trial.stage = "complete";
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(point);
        mesh_value_release(poly);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t sparse_polynomial_mesh_minimum(const SparsePolynomialWorkCase *test, bool pinned,
                                             RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(sparse_polynomial_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (sparse_polynomial_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void sparse_polynomial_work_cap_case(size_t degree, size_t terms, unsigned width, int64_t point, uint32_t seed)
{
    MeshPolynomialTermInput typed[UNIVARIATE_TERMS];
    uint32_t magnitudes[UNIVARIATE_TERMS], state = seed;
    const uint32_t point_magnitude = (uint32_t)(point < 0 ? -point : point);
    const uint32_t leading = UINT32_C(1) << (width - 1), largest = 2 * leading - 1;
    SparsePolynomialWorkCase test = {
        .polynomial = {MESH_DOMAIN_Z, terms, typed}, .point = {.numerator = {point < 0 ? -1 : 1, 1, &point_magnitude}},
        .degree = degree,
        .resident = sizeof test + sizeof(MeshRequest) + sizeof typed + sizeof magnitudes + sizeof point_magnitude};
    int64_t parity_sums[2] = {0};
    for (size_t i = 0; i < terms; ++i) {
        uint64_t exponent = degree * i / (terms - 1);
        const uint32_t draw = matrix_word(&state);
        if (i && i + 1 < terms) {
            const size_t next = degree * (i + 1) / (terms - 1);
            exponent += (draw >> 8) % (next - exponent);
        }
        const int sign = i == 0 || (i + 1 < terms && (draw & 128u)) ? -1 : 1;
        magnitudes[i] = i + 1 == terms ? leading + (draw >> 16) % leading : 1 + (draw >> 16) % largest;
        typed[i] = (MeshPolynomialTermInput){exponent, {.numerator = {sign, 1, &magnitudes[i]}}};
        const int64_t coefficient = (int64_t)sign * magnitudes[i];
        if (point == -1) parity_sums[exponent % 2] += coefficient;
        else {
            int64_t power = 1;
            for (uint64_t k = 0; k < exponent; ++k) power *= point;
            test.expected += power * coefficient;
        }
    }
    if (point == -1) test.expected = parity_sums[0] - parity_sums[1];

    const RecurrenceWorkCap sparse = sparse_polynomial_reference_cap(&test, false);
    const RecurrenceWorkCap dense = sparse_polynomial_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 8 * 1024 * 1024};
    const size_t reference_work = recurrence_cap_max(sparse.work, dense.work);
    const size_t initial_work = recurrence_cap_max(reference_work,
        recurrence_cap_max(sparse_polynomial_mesh_minimum(&test, true, search, false),
                           sparse_polynomial_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed_work = {initial_work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(sparse.bytes, dense.bytes),
        recurrence_cap_max(sparse_polynomial_mesh_minimum(&test, true, fixed_work, true),
                           sparse_polynomial_mesh_minimum(&test, false, fixed_work, true)));
    const RecurrenceWorkCap fixed_bytes = {initial_work, bytes};
    const size_t work = recurrence_cap_max(reference_work,
        recurrence_cap_max(sparse_polynomial_mesh_minimum(&test, true, fixed_bytes, false),
                           sparse_polynomial_mesh_minimum(&test, false, fixed_bytes, false)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        SparsePolynomialWorkTrial direct = {.status = MESH_INTERNAL};
        SparsePolynomialWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, sparse_polynomial_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, sparse_polynomial_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, sparse_polynomial_reference_trial(&test, false, sparse, cap)),
            MEASURE(samples.explicit_job, b, sparse_polynomial_reference_trial(&test, true, dense, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_sparse_polynomial%s degree=%zu terms=%zu width=%u point=%" PRId64 " seed=%" PRIu32
               " model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64
               " sparse=%s dense=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " sparse_upper_work=%zu dense_upper_work=%zu sparse_upper_bytes=%zu dense_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_evaluate_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_evaluate_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", degree, terms, width, point, seed, edge == 1 ? "work" : edge == 2 ? "bytes" : "common",
               cap.work, cap.bytes, test.expected, recurrence_cap_status(a), recurrence_cap_status(b),
               recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage,
               sparse.work, dense.work, sparse.bytes, dense.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.importing, direct.evaluating, direct.decoding, routed.importing, routed.evaluating, routed.decoding);
        if (!edge) bench_timing_next_row();
    }
}

static void run_sparse_polynomial_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        sparse_polynomial_work_cap_case(7, 3, 5, 2, seed);
        sparse_polynomial_work_cap_case(23, 6, 10, -2, seed);
        sparse_polynomial_work_cap_case(524289, 12, 16, -1, seed);
    }
}
