enum { RECURRENCE_CAP_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { size_t work, bytes; } RecurrenceWorkCap;
typedef struct {
    const MeshRecurrenceInput *model;
    MeshRequest request;
    const char *expected;
    size_t index, output_bytes, expanded_calls;
} RecurrenceWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, evaluating, exporting;
} RecurrenceWorkTrial;

static size_t recurrence_cap_resident(const RecurrenceWorkCase *test)
{
    /* Typed coefficients and initial values, all limb storage, and the
     * expected canonical bytes are shared across jobs. */
    return sizeof *test + sizeof *test->model + sizeof(MeshAttr) + CANONICAL_BYTES +
           2 * RATIONAL_RECURRENCE_ORDER * (sizeof(MeshNumberInput) + 2 * sizeof(uint32_t));
}

static int64_t recurrence_cap_dyadic_input(const MeshNumberInput *value, size_t scale)
{
    if (value->numerator.limb_count != 1 || !value->numerator.limbs ||
        value->denominator.limb_count != 1 || !value->denominator.limbs ||
        value->denominator.sign != 1 || *value->denominator.limbs != (UINT32_C(1) << scale) ||
        (value->numerator.sign != -1 && value->numerator.sign != 1) || !*value->numerator.limbs) exit(2);
    return (int64_t)value->numerator.sign * *value->numerator.limbs;
}

static RationalRecurrenceFixture recurrence_cap_unpack(const MeshRecurrenceInput *model, size_t index)
{
    const size_t order = model->order;
    RationalRecurrenceFixture f = {.index = index};
    if (model->domain != MESH_DOMAIN_Q || !order || order > RATIONAL_RECURRENCE_ORDER ||
        !model->coefficients || !model->initial) exit(2);
    for (size_t j = 0; j < order; ++j) {
        f.coefficients[j] = recurrence_cap_dyadic_input(&model->coefficients[j], order - j);
        f.initial[j] = recurrence_cap_dyadic_input(&model->initial[j], j + 1);
    }
    return f;
}

static size_t recurrence_cap_decimal(char *output, uint64_t value)
{
    char reverse[20];
    size_t length = 0;
    do {
        reverse[length++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    for (size_t i = 0; i < length; ++i) output[i] = reverse[length - 1 - i];
    return length;
}

static size_t recurrence_cap_write_fraction(char *output, int64_t numerator, size_t index)
{
    uint64_t magnitude = rational_recurrence_magnitude(numerator), denominator = UINT64_C(1) << (index + 1);
    size_t length = 0;
    if (numerator < 0) output[length++] = '-';
    while (denominator > 1 && !(magnitude & 1u)) {
        magnitude >>= 1;
        denominator >>= 1;
    }
    length += recurrence_cap_decimal(output + length, magnitude);
    if (denominator > 1) {
        output[length++] = '/';
        length += recurrence_cap_decimal(output + length, denominator);
    }
    return length;
}

static RecurrenceWorkCap recurrence_reference_cap(const RecurrenceWorkCase *test, bool explicit)
{
    const size_t order = test->model->order;
    size_t bits = 0, products = 0;
    for (size_t n = test->index; n; n >>= 1) {
        ++bits;
        products += (n & 1u) + (n > 1);
    }
    /* §02 mesh.work.v1 checked-source bounds for these finite fixtures.
     * Include both typed values per lag, condition checks, fixed-width
     * lifting and fixture initialization (256 per lag, plus fixed storage).
     * In polynomial powering each product visits order^2 convolution
     * pairs and order*(order-1) reduction pairs. Allow 96 per pair for
     * overflow-checked multiply/add, array indices and loop control.
     * Charge the zeroed convolution array and result copy by byte.
     * Each explicit dependency-call frame scans at most order entries,
     * including the coefficient check, argument index, checked arithmetic
     * and return. The oracle-derived number of frames counts repeated
     * dependencies. Decimal output allows 63 reductions by two, up to
     * 40 digits across both integers, and both writes and reversals. */
    const size_t initialization = 256 + 256 * order + sizeof(RationalRecurrenceFixture);
    const size_t output = 4096 + test->output_bytes;
    const size_t polynomial = (2 * RATIONAL_RECURRENCE_ORDER - 1) * sizeof(int64_t) +
                              order * sizeof(int64_t) + 96 * order * (2 * order - 1) + 64 * order + 128;
    const size_t computation = explicit ? test->expanded_calls * (64 + 96 * order)
                                        : products * polynomial + 64 * bits + 128 * order + 256;
    const size_t working_bytes = explicit ? 192 * (test->index + 1)
                                          : (4 * RATIONAL_RECURRENCE_ORDER - 1) * sizeof(int64_t);
    return (RecurrenceWorkCap){initialization + computation + output,
                              recurrence_cap_resident(test) + sizeof(RationalRecurrenceFixture) +
                              working_bytes + CANONICAL_BYTES + 256};
}

static MeshApiStatus recurrence_reference_at_cap(const RecurrenceWorkCase *test, bool explicit,
                                                 RecurrenceWorkCap bound, RecurrenceWorkCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    const RationalRecurrenceFixture f = recurrence_cap_unpack(test->model, test->index);
    const size_t order = test->model->order;
    const int64_t integer = explicit ? rational_recurrence_explicit(&f, order, order)
                                     : rational_recurrence_conventional(&f, order, order);
    char text[CANONICAL_BYTES];
    const size_t length = recurrence_cap_write_fraction(text, integer, test->index);
    if (length != test->output_bytes || memcmp(text, test->expected, length)) exit(2);
    return MESH_OK;
}

static RecurrenceWorkTrial recurrence_mesh_at_cap(const RecurrenceWorkCase *test, bool pinned, RecurrenceWorkCap cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = recurrence_cap_resident(test);
    config.budget.output_bytes = test->output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *answer = NULL;
    MeshBlob blob = {0};
    RecurrenceWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "sequence.linear_recurrence@1", test->model, sizeof *test->model, &model);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && model) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {model};
        MeshValue *value = model;
        trial.stage = "term";
        trial.status = pinned ? mesh_call_specialist(ctx, "S30.recurrence.term.v1", &test->request, operands, 1, NULL, &value)
                              : mesh_call(ctx, &test->request, operands, 1, NULL, &value);
        trial.evaluating = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != model) exit(2);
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
        mesh_value_release(model);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t recurrence_mesh_minimum(const RecurrenceWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(recurrence_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (recurrence_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static size_t recurrence_cap_max(size_t a, size_t b)
{
    return a > b ? a : b;
}

static const char *recurrence_cap_status(MeshApiStatus status)
{
    return status == MESH_OK ? "ok" : "budget";
}

static void recurrence_cap_adjacent(const char *label, const RecurrenceWorkCase *test, RecurrenceWorkCap cap,
                                    RecurrenceWorkCap polynomial, RecurrenceWorkCap explicit, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const RecurrenceWorkTrial direct = recurrence_mesh_at_cap(test, true, cap);
    const RecurrenceWorkTrial routed = recurrence_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = recurrence_reference_at_cap(test, false, polynomial, cap);
    const MeshApiStatus b = recurrence_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_recurrence_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " polynomial=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static void recurrence_work_cap_case(size_t order, size_t index, unsigned width, uint32_t seed)
{
    uint32_t state = seed, numerators[2 * RATIONAL_RECURRENCE_ORDER], denominators[2 * RATIONAL_RECURRENCE_ORDER];
    MeshNumberInput values[2 * RATIONAL_RECURRENCE_ORDER];
    const uint32_t mask = (UINT32_C(1) << width) - 1;
    for (size_t j = 0; j < 2 * order; ++j) {
        const uint32_t word = matrix_word(&state);
        numerators[j] = j ? 1 + (word >> 8) % mask : (mask + 1) / 2;
        denominators[j] = UINT32_C(1) << (j < order ? order - j : j - order + 1);
        const int sign = j && (word >> 31) ? 1 : -1;
        values[j] = (MeshNumberInput){.numerator = {sign, 1, &numerators[j]},
                                      .denominator = {1, 1, &denominators[j]}};
    }
    const MeshRecurrenceInput model = {MESH_DOMAIN_Q, order, values, values + order};
    const RationalRecurrenceFixture f = recurrence_cap_unpack(&model, index);
    const uint64_t calls = rational_recurrence_expanded_calls(&f, order);
    if (calls > 65536) exit(2);
    char expected[CANONICAL_BYTES];
    fraction_text(expected, rational_recurrence_conventional(&f, order, order), UINT64_C(1) << (index + 1));
    const MeshAttr at = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = index};
    const RecurrenceWorkCase test = {&model, {"sequence.term", &at, 1}, expected, index, strlen(expected), (size_t)calls};
    const RecurrenceWorkCap poly = recurrence_reference_cap(&test, false), explicit = recurrence_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, RECURRENCE_CAP_SEARCH_BYTES};
    const size_t direct_work = recurrence_mesh_minimum(&test, true, search, false);
    const size_t routed_work = recurrence_mesh_minimum(&test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_work, routed_work),
                                           recurrence_cap_max(poly.work, explicit.work));
    const RecurrenceWorkCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = recurrence_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = recurrence_mesh_minimum(&test, false, fixed_work, true);
    const RecurrenceWorkCap cap = {work, recurrence_cap_max(recurrence_cap_max(direct_bytes, routed_bytes),
                                                           recurrence_cap_max(poly.bytes, explicit.bytes))};
    BenchTimes samples = {0};
    RecurrenceWorkTrial direct = {.status = MESH_INTERNAL};
    RecurrenceWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, recurrence_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, recurrence_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, recurrence_reference_at_cap(&test, false, poly, cap)),
        MEASURE(samples.explicit_job, checked3, recurrence_reference_at_cap(&test, true, explicit, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    char label[150];
    snprintf(label, sizeof label, "order=%zu index=%zu width=%u seed=%u expanded_calls=%zu",
             order, index, width, (unsigned)seed, test.expanded_calls);
    print_times(&samples, true);
    printf("work_caps_recurrence %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=canonical:%zu result=%s"
           " polynomial=ok explicit=ok direct=ok routed=ok polynomial_upper_work=%zu explicit_upper_work=%zu"
           " polynomial_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_term_work=%zu direct_export_work=%zu"
           " routed_import_work=%zu routed_term_work=%zu routed_export_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, test.output_bytes, test.expected, poly.work, explicit.work, poly.bytes, explicit.bytes,
           direct_work, routed_work, RECURRENCE_CAP_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.evaluating, direct.exporting, routed.importing, routed.evaluating, routed.exporting,
           direct.peak, routed.peak);
    bench_timing_next_row();
    recurrence_cap_adjacent(label, &test, cap, poly, explicit, false);
    recurrence_cap_adjacent(label, &test, cap, poly, explicit, true);
}

static void run_recurrence_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        recurrence_work_cap_case(2, 5, 2, seed);
        recurrence_work_cap_case(2, 12, 2, seed);
        recurrence_work_cap_case(3, 6, 3, seed);
    }
}
