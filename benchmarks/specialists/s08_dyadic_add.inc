enum { DYADIC_ADD_TERMS = 16 };

typedef struct {
    MeshDyadicCountInput input[2];
    size_t words, resident;
    int64_t expected;
} DyadicAddWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, adding, decoding;
} DyadicAddWorkTrial;

static void dyadic_add_validate(const DyadicAddWorkCase *test)
{
    for (size_t operand = 0; operand < 2; ++operand) {
        const MeshDyadicCountInput *input = &test->input[operand];
        if (input->term_count < 3 || input->term_count > DYADIC_ADD_TERMS || !input->terms) exit(2);
        uint64_t prior = 0;
        for (size_t i = 0; i < input->term_count; ++i) {
            const MeshDyadicTermInput *term = &input->terms[i];
            const MeshIntegerInput *c = &term->coefficient;
            if ((c->sign != -1 && c->sign != 1) || c->limb_count != 1 || !c->limbs ||
                !*c->limbs || *c->limbs >= (UINT32_C(1) << 19) || (i && term->exponent <= prior) ||
                term->exponent / 32 + 1 >= test->words) exit(2);
            if ((i < 2 && term->exponent > 18) || (i >= 2 && term->exponent < 64) ||
                (i > 2 && term->exponent - prior < 64)) exit(2);
            prior = term->exponent;
        }
    }
}

static int64_t dyadic_add_sparse(const DyadicAddWorkCase *test)
{
    const MeshDyadicCountInput *a = &test->input[0], *b = &test->input[1];
    size_t i = 0, j = 0;
    int64_t result = 0;
    while (i < a->term_count || j < b->term_count) {
        const MeshDyadicTermInput *x = i < a->term_count ? &a->terms[i] : NULL;
        const MeshDyadicTermInput *y = j < b->term_count ? &b->terms[j] : NULL;
        const uint64_t exponent = !y || (x && x->exponent < y->exponent) ? x->exponent : y->exponent;
        int64_t coefficient = 0;
        if (x && x->exponent == exponent) {
            coefficient = (int64_t)x->coefficient.sign * *x->coefficient.limbs;
            ++i;
        }
        if (y && y->exponent == exponent) {
            coefficient += (int64_t)y->coefficient.sign * *y->coefficient.limbs;
            ++j;
        }
        if (!coefficient) continue;
        if (exponent > 18) exit(2);
        result += coefficient * (INT64_C(1) << exponent);
    }
    return result;
}

static void dyadic_add_expand(const MeshDyadicCountInput *input, size_t words, uint32_t *value, uint32_t *negative)
{
    for (size_t i = 0; i < input->term_count; ++i) {
        const MeshDyadicTermInput *term = &input->terms[i];
        const size_t at = (size_t)(term->exponent / 32);
        uint32_t *out = term->coefficient.sign < 0 ? negative : value;
        const uint64_t shifted = (uint64_t)*term->coefficient.limbs << (term->exponent % 32);
        const uint64_t low = (uint64_t)out[at] + (uint32_t)shifted;
        const uint64_t high = (uint64_t)out[at + 1] + (shifted >> 32) + (low >> 32);
        /* High terms use disjoint two-word windows. The two low terms
         * together fit within their first two words. */
        if (high > UINT32_MAX) exit(2);
        out[at] = (uint32_t)low;
        out[at + 1] = (uint32_t)high;
    }
    uint64_t borrow = 0;
    for (size_t i = 0; i < words; ++i) {
        const uint64_t subtrahend = (uint64_t)negative[i] + borrow;
        const uint64_t minuend = value[i];
        value[i] = (uint32_t)(minuend - subtrahend);
        borrow = minuend < subtrahend;
    }
}

static int64_t dyadic_add_explicit(const DyadicAddWorkCase *test)
{
    const size_t words = test->words;
    uint32_t *left = calloc(3 * words, sizeof *left);
    if (!left) exit(1);
    uint32_t *right = left + words, *negative = right + words;
    dyadic_add_expand(&test->input[0], words, left, negative);
    memset(negative, 0, words * sizeof *negative);
    dyadic_add_expand(&test->input[1], words, right, negative);
    /* The provisioned sign word covers all input and output magnitudes.
     * Unsigned carry arithmetic yields their exact two's-complement sum. */
    uint64_t carry = 0;
    for (size_t i = 0; i < words; ++i) {
        const uint64_t total = (uint64_t)left[i] + right[i] + carry;
        left[i] = (uint32_t)total;
        carry = total >> 32;
    }
    const uint64_t low = (uint64_t)left[0] | ((uint64_t)left[1] << 32);
    const bool negative_result = (low >> 63) != 0;
    const uint32_t fill = negative_result ? UINT32_MAX : 0;
    for (size_t i = 2; i < words; ++i)
        if (left[i] != fill) exit(2);
    free(left);
    return negative_result ? -1 - (int64_t)~low : (int64_t)low;
}

static RecurrenceWorkCap dyadic_add_reference_cap(const DyadicAddWorkCase *test, bool explicit)
{
    const size_t terms = test->input[0].term_count + test->input[1].term_count;
    const size_t bytes = test->words * sizeof(uint32_t);
    /* §02 mesh.work.v1 source ceilings. Both jobs validate the supplied
     * signs, limbs, order and exponent windows. The merge reads and moves
     * at most one pair per loop and uses fixed-width arithmetic only for
     * coefficients and surviving terms. Explicit construction zeroes
     * three word arrays and resets one scratch array by byte. Charge at
     * most two scatter words per term, two signed operand scans, one
     * addition and one sign-extension scan, including carries, borrows,
     * array indices and loop control. Both jobs emit one i64. */
    const size_t parsing = 512 + 96 * terms;
    const size_t operation = explicit ? 4 * bytes + 64 * terms + 128 * test->words : 80 * terms;
    return (RecurrenceWorkCap){parsing + operation + sizeof(int64_t),
                               test->resident + (explicit ? 3 * bytes : 0) + 256 + sizeof(int64_t)};
}

static MeshApiStatus dyadic_add_reference_at_cap(const DyadicAddWorkCase *test, bool explicit, RecurrenceWorkCap bound,
                                                 RecurrenceWorkCap cap, int64_t *out)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    dyadic_add_validate(test);
    *out = explicit ? dyadic_add_explicit(test) : dyadic_add_sparse(test);
    return MESH_OK;
}

static MeshApiStatus dyadic_add_reference_trial(const DyadicAddWorkCase *test, bool explicit, RecurrenceWorkCap bound,
                                                RecurrenceWorkCap cap)
{
    int64_t result = INT64_MIN;
    const MeshApiStatus status = dyadic_add_reference_at_cap(test, explicit, bound, cap, &result);
    if (result != (status == MESH_OK ? test->expected : INT64_MIN)) exit(2);
    return status;
}

static DyadicAddWorkTrial dyadic_add_mesh_at_cap(const DyadicAddWorkCase *test, bool pinned, RecurrenceWorkCap cap)
{
    const MeshRequest request = {.operation_id = "count.add"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *input[2] = {NULL, NULL}, *answer = NULL;
    DyadicAddWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        for (size_t i = 0; i < 2 && trial.status == MESH_OK; ++i) {
            trial.stage = i ? "import_right" : "import_left";
            trial.status = mesh_value_import(ctx, "count.dyadic_sparse@1", &test->input[i], sizeof test->input[i], &input[i]);
            if (trial.status != MESH_OK && input[i]) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {input[0], input[1]};
        MeshValue *result = input[0];
        trial.stage = "add";
        trial.status = pinned ? mesh_call_specialist(ctx, "S08.add.sparse.v1", &request, operands, 2, NULL, &result)
                              : mesh_call(ctx, &request, operands, 2, NULL, &result);
        trial.adding = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = result;
        else if (result != input[0]) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_Z || info.guarantee != MESH_PRECISION_EXACT ||
            strcmp(info.format_id, "count.dyadic_sparse@1")) exit(2);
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
        mesh_value_release(input[1]);
        mesh_value_release(input[0]);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t dyadic_add_mesh_minimum(const DyadicAddWorkCase *test, bool pinned, RecurrenceWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(dyadic_add_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (dyadic_add_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void dyadic_add_work_cap_case(size_t highest, size_t terms, unsigned width, uint32_t seed)
{
    MeshDyadicTermInput typed[2][DYADIC_ADD_TERMS];
    uint32_t magnitudes[2][DYADIC_ADD_TERMS], random = seed;
    const uint32_t leading = UINT32_C(1) << (width - 1), largest = 2 * leading - 1;
    DyadicAddWorkCase test = {.input = {{terms, typed[0]}, {terms, typed[1]}},
                              .words = (highest + width + 32 + 31) / 32,
                              .resident = sizeof test + sizeof(MeshRequest) + sizeof typed + sizeof magnitudes};
    for (size_t operand = 0; operand < 2; ++operand) {
        for (size_t i = 0; i < 2; ++i) {
            const uint32_t draw = matrix_word(&random);
            const size_t exponent = i ? (operand ? 12 : 5) + (draw >> 20) % 4 : 0;
            const int sign = (draw & 128u) ? -1 : 1;
            magnitudes[operand][i] = 1 + (draw >> 8) % largest;
            typed[operand][i] = (MeshDyadicTermInput){exponent, {sign, 1, &magnitudes[operand][i]}};
            test.expected += (int64_t)sign * magnitudes[operand][i] * (INT64_C(1) << exponent);
        }
    }
    /* High pairs have identical magnitudes and opposite signs by design.
     * Their net contribution is zero at every exponent, so the independent
     * oracle needs only the four signed low terms computed above. */
    for (size_t i = 2; i < terms; ++i) {
        const uint32_t draw = matrix_word(&random);
        const size_t exponent = i + 1 == terms ? highest : highest - 96 * (terms - 1 - i) - (draw >> 16) % 8;
        const int sign = (draw & 128u) ? -1 : 1;
        const uint32_t magnitude = i + 1 == terms ? leading + (draw >> 8) % leading : 1 + (draw >> 8) % largest;
        for (size_t operand = 0; operand < 2; ++operand) {
            magnitudes[operand][i] = magnitude;
            typed[operand][i] = (MeshDyadicTermInput){exponent, {operand ? -sign : sign, 1, &magnitudes[operand][i]}};
        }
    }
    const RecurrenceWorkCap sparse = dyadic_add_reference_cap(&test, false), explicit = dyadic_add_reference_cap(&test, true);
    const RecurrenceWorkCap search = {UINT32_MAX, 4 * 1024 * 1024};
    const size_t reference_work = recurrence_cap_max(sparse.work, explicit.work);
    const size_t initial_work = recurrence_cap_max(reference_work,
        recurrence_cap_max(dyadic_add_mesh_minimum(&test, true, search, false),
                           dyadic_add_mesh_minimum(&test, false, search, false)));
    const RecurrenceWorkCap fixed_work = {initial_work, search.bytes};
    const size_t bytes = recurrence_cap_max(recurrence_cap_max(sparse.bytes, explicit.bytes),
        recurrence_cap_max(dyadic_add_mesh_minimum(&test, true, fixed_work, true),
                           dyadic_add_mesh_minimum(&test, false, fixed_work, true)));
    const RecurrenceWorkCap fixed_bytes = {initial_work, bytes};
    const size_t work = recurrence_cap_max(reference_work,
        recurrence_cap_max(dyadic_add_mesh_minimum(&test, true, fixed_bytes, false),
                           dyadic_add_mesh_minimum(&test, false, fixed_bytes, false)));
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {work - (edge == 1), bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        DyadicAddWorkTrial direct = {.status = MESH_INTERNAL};
        DyadicAddWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, dyadic_add_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, dyadic_add_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, dyadic_add_reference_trial(&test, false, sparse, cap)),
            MEASURE(samples.explicit_job, b, dyadic_add_reference_trial(&test, true, explicit, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_dyadic_add%s exponent=%zu terms_per_operand=%zu width=%u seed=%" PRIu32
               " words_per_operand=%zu model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64
               " sparse=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " sparse_upper_work=%zu explicit_upper_work=%zu sparse_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_add_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_add_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", highest, terms, width, seed, test.words,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, test.expected,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, sparse.work, explicit.work,
               sparse.bytes, explicit.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.importing, direct.adding, direct.decoding, routed.importing, routed.adding, routed.decoding);
        if (!edge) bench_timing_next_row();
    }
}

static void run_dyadic_add_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        dyadic_add_work_cap_case(97, 3, 5, seed);
        dyadic_add_work_cap_case(8197, 8, 11, seed);
        dyadic_add_work_cap_case(4194307, 16, 19, seed);
    }
}
