enum { RATIONAL_RECURRENCE_ORDER = 8, RATIONAL_RECURRENCE_INDEX = 61 };

typedef struct {
    int64_t coefficients[RATIONAL_RECURRENCE_ORDER];
    int64_t initial[RATIONAL_RECURRENCE_ORDER];
    size_t index;
} RationalRecurrenceFixture;

static uint64_t rational_recurrence_magnitude(int64_t value)
{
    return value < 0 ? (uint64_t)-(value + 1) + 1 : (uint64_t)value;
}

static int64_t rational_recurrence_product(int64_t a, int64_t b)
{
    const uint64_t magnitude = rational_recurrence_magnitude(a);
    if (magnitude && rational_recurrence_magnitude(b) > (uint64_t)INT64_MAX / magnitude) exit(2);
    return a * b;
}

static int64_t rational_recurrence_add(int64_t a, int64_t b)
{
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) exit(2);
    return a + b;
}

static void rational_recurrence_reduce(const int64_t *a, const int64_t *b, const int64_t *coefficients,
                                       size_t order, int64_t *result)
{
    int64_t terms[2 * RATIONAL_RECURRENCE_ORDER - 1] = {0};
    for (size_t i = 0; i < order; ++i)
        for (size_t j = 0; j < order; ++j)
            terms[i + j] = rational_recurrence_add(terms[i + j], rational_recurrence_product(a[i], b[j]));
    for (size_t degree = 2 * order - 1; degree-- > order;)
        for (size_t j = 0; j < order; ++j) {
            const size_t lower = degree - order + j;
            terms[lower] = rational_recurrence_add(terms[lower], rational_recurrence_product(terms[degree], coefficients[j]));
        }
    memcpy(result, terms, order * sizeof *result);
}

/* For a_n, b_n=2^(n+1)*a_n follows the integer recurrence in the fixture.
 * Compute x^n modulo its characteristic polynomial and apply those
 * coefficients to the initial b values. */
static int64_t rational_recurrence_conventional(const void *data, size_t order, size_t active)
{
    const RationalRecurrenceFixture *fixture = data;
    (void)active;
    int64_t power[RATIONAL_RECURRENCE_ORDER] = {0}, result[RATIONAL_RECURRENCE_ORDER] = {1};
    if (order == 1) power[0] = fixture->coefficients[0];
    else power[1] = 1;
    for (size_t n = fixture->index; n; n >>= 1) {
        if (n & 1u) rational_recurrence_reduce(result, power, fixture->coefficients, order, result);
        if (n > 1) rational_recurrence_reduce(power, power, fixture->coefficients, order, power);
    }
    int64_t term = 0;
    for (size_t i = 0; i < order; ++i)
        term = rational_recurrence_add(term, rational_recurrence_product(result[i], fixture->initial[i]));
    return term;
}

static int64_t rational_recurrence_expand(const RationalRecurrenceFixture *fixture, size_t order, size_t index)
{
    if (index < order) return fixture->initial[index];
    int64_t term = 0;
    for (size_t j = 0; j < order; ++j) {
        const int64_t coefficient = fixture->coefficients[j];
        if (coefficient) {
            const int64_t expanded = rational_recurrence_expand(fixture, order, index - order + j);
            term = rational_recurrence_add(term, rational_recurrence_product(coefficient, expanded));
        }
    }
    return term;
}

static int64_t rational_recurrence_explicit(const void *data, size_t order, size_t active)
{
    const RationalRecurrenceFixture *fixture = data;
    (void)active;
    return rational_recurrence_expand(fixture, order, fixture->index);
}

static uint64_t rational_recurrence_expanded_calls(const RationalRecurrenceFixture *fixture, size_t order)
{
    uint64_t calls[RATIONAL_RECURRENCE_INDEX + 1];
    for (size_t n = 0; n <= fixture->index; ++n) {
        calls[n] = 1;
        if (n < order) continue;
        for (size_t j = 0; j < order; ++j) {
            if (!fixture->coefficients[j]) continue;
            const uint64_t child = calls[n - order + j];
            calls[n] = calls[n] <= UINT64_MAX - child ? calls[n] + child : UINT64_MAX;
        }
    }
    return calls[fixture->index];
}

static void rational_recurrence_cap(const ScalarCase *sample, const MeshRecurrenceInput *model)
{
    /* Order two, index two, 3-bit input: (3+4)*(2+1)*(2+1)*4. */
    const size_t expected_bound = 252;
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = expected_bound - 1;
    config.budget.work_units = SIZE_MAX / 2;
    config.budget.live_bytes = sample->byte_budget - sample->input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    CHECK(mesh_value_import(ctx, "sequence.linear_recurrence@1", model, sizeof *model, &value));
    MeshValueInfo info;
    CHECK(mesh_value_describe(value, &info));
    if (info.coefficient_bits_upper != 3) exit(2);
    const MeshValue *const inputs[] = {value};
    for (size_t mode = 0; mode < 2; ++mode) {
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *untouched = value;
        const MeshApiStatus status = mode ? mesh_call_specialist(ctx, sample->specialist, &sample->request, inputs,
                                                                1, NULL, &untouched)
                                          : mesh_call(ctx, &sample->request, inputs, 1, NULL, &untouched);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (status != MESH_BUDGET || untouched != value || before.live_bytes != after.live_bytes ||
            before.emitted_bytes != after.emitted_bytes) exit(2);
    }
    const int64_t answer = sample->structured(sample->fixture, sample->dimension, sample->structure);
    if (!sample->enumerate || sample->enumerate(sample->fixture, sample->dimension, sample->structure) != answer) exit(2);
    char exact[CANONICAL_BYTES];
    fraction_text(exact, answer, sample->denominator);
    printf("recurrence_rational_refusal %s cap_bits=%zu analytic_width_upper=%zu expected=%s direct=budget routed=budget\n",
           sample->description, config.budget.max_coefficient_bits, expected_bound, exact);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

static void rational_recurrence_case(size_t order, size_t index, size_t active, unsigned width, uint32_t seed,
                                     bool cap_case)
{
    if (!order || order > RATIONAL_RECURRENCE_ORDER || index > RATIONAL_RECURRENCE_INDEX ||
        !active || active > order || !width || width > 9) exit(2);
    const double start = now();
    uint32_t random = seed;
    const uint32_t leading = UINT32_C(1) << (width - 1);
    RationalRecurrenceFixture reference = {.index = index};
    MeshNumberInput inputs[2 * RATIONAL_RECURRENCE_ORDER] = {0};
    uint32_t numerators[2 * RATIONAL_RECURRENCE_ORDER], denominators[2 * RATIONAL_RECURRENCE_ORDER];
    for (size_t i = 0; i < active; ++i) {
        const size_t slot = active == 1 ? 0 : i * (order - 1) / (active - 1);
        const uint32_t word = matrix_word(&random);
        const uint32_t magnitude = i ? 1 : (leading + (word >> 8) % leading) | 1u;
        const int sign = i && (word >> 31) ? 1 : -1;
        numerators[slot] = magnitude;
        denominators[slot] = UINT32_C(1) << (order - slot);
        inputs[slot] = (MeshNumberInput){.numerator = {sign, 1, &numerators[slot]},
                                        .denominator = {1, 1, &denominators[slot]}};
        reference.coefficients[slot] = (int64_t)sign * magnitude;
    }
    for (size_t j = 0; j < order; ++j) {
        const uint32_t word = matrix_word(&random);
        const int sign = (word >> 31) ? 1 : -1;
        const size_t slot = order + j;
        const uint32_t magnitude = 1 + (word >> 8) % 3;
        numerators[slot] = magnitude;
        denominators[slot] = UINT32_C(1) << (j + 1);
        inputs[slot] = (MeshNumberInput){.numerator = {sign, 1, &numerators[slot]},
                                        .denominator = {1, 1, &denominators[slot]}};
        reference.initial[j] = (int64_t)sign * magnitude;
    }
    const MeshRecurrenceInput model = {MESH_DOMAIN_Q, order, inputs, inputs + order};
    const double construction = now() - start;
    const size_t input_bytes = 2 * order * sizeof *inputs + 2 * (order + active) * sizeof(uint32_t);
    const uint64_t expanded_calls = rational_recurrence_expanded_calls(&reference, order);
    char label[180], skipped[82];
    snprintf(label, sizeof label, "recurrence_rational order=%zu index=%zu active=%zu width=%u seed=%u expansion_calls=%" PRIu64,
             order, index, active, width, (unsigned)seed, expanded_calls);
    snprintf(skipped, sizeof skipped, "not_run_analytic_%" PRIu64 "_dependency_calls", expanded_calls);
    const MeshAttr at = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = index};
    const size_t scratch = (5 * RATIONAL_RECURRENCE_ORDER - 1) * sizeof(int64_t);
    ScalarCase sample = {label, "S30.recurrence.term.v1", {"sequence.term", &at, 1}, &reference,
                         order, active, input_bytes, PROCESS_BYTES, scratch, construction, 0,
                         rational_recurrence_conventional,
                         expanded_calls <= (UINT64_C(1) << 16) ? rational_recurrence_explicit : NULL, skipped,
                         UINT64_C(1) << (index + 1)};
    if (cap_case) rational_recurrence_cap(&sample, &model);
    else run_process_case(&sample, "sequence.linear_recurrence@1", &model, sizeof model);
}

static void run_process_variant_comparisons(void)
{
    const size_t orders[] = {3, 4, 6, 8}, indices[] = {4, 8, 12, 18, 24, 40};
    const unsigned widths[] = {3, 5, 9};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        rational_recurrence_case(1, 2, 1, 1, seed, false);
        rational_recurrence_case(1, 4, 1, 1, seed, false);
        rational_recurrence_case(1, 6, 1, 1, seed, false);
        rational_recurrence_case(1, 2, 1, 4, seed, false);
        rational_recurrence_case(1, 2, 1, 7, seed, false);
        rational_recurrence_case(2, 2, 2, 1, seed, false);
        rational_recurrence_case(2, 2, 2, 1, seed, true);
        if (SIZE_MAX <= UINT32_MAX) continue;
        for (size_t i = 0; i < sizeof orders / sizeof *orders; ++i)
            rational_recurrence_case(orders[i], orders[i] + 1, 2, 1, seed, false);
        for (size_t i = 0; i < sizeof indices / sizeof *indices; ++i)
            rational_recurrence_case(2, indices[i], 2, 1, seed, false);
        for (size_t active = 1; active <= 4; ++active)
            rational_recurrence_case(4, 8, active, 1, seed, false);
        for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
            rational_recurrence_case(2, 5, 2, widths[i], seed, false);
    }
}
