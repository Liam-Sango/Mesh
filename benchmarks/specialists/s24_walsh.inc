enum { WALSH_CAP_TERMS = 24, WALSH_CAP_SEARCH_BYTES = 2 * 1024 * 1024 };

typedef struct { size_t work, bytes; } WalshWorkLimit;
typedef struct {
    MeshSymbolicInput operands[2];
    MeshRequest request;
    size_t resident;
    int64_t expected;
} WalshWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, inner_mean, decoding;
} WalshWorkTrial;
typedef struct {
    uint64_t support;
    uint32_t magnitude;
    int sign;
} WalshWorkTerm;

static int walsh_cap_compare_term(const void *a, const void *b)
{
    const WalshWorkTerm *left = a, *right = b;
    return (left->support > right->support) - (left->support < right->support);
}

static int64_t walsh_cap_coefficient(const MeshSymbolicInput *input, size_t index)
{
    const MeshIntegerInput value = input->coefficients[index].numerator;
    return (int64_t)value.sign * value.limbs[0];
}

static int64_t walsh_cap_sparse_dot(const MeshSymbolicInput operands[2])
{
    size_t left = 0, right = 0;
    int64_t sum = 0;
    while (left < operands[0].term_count && right < operands[1].term_count) {
        const uint64_t a = operands[0].supports[left], b = operands[1].supports[right];
        if (a == b) sum += walsh_cap_coefficient(&operands[0], left) * walsh_cap_coefficient(&operands[1], right);
        left += a <= b;
        right += a >= b;
    }
    return sum;
}

static bool walsh_cap_odd_parity(uint64_t bits)
{
    bits ^= bits >> 32;
    bits ^= bits >> 16;
    bits ^= bits >> 8;
    bits ^= bits >> 4;
    bits ^= bits >> 2;
    bits ^= bits >> 1;
    return (bits & 1u) != 0;
}

static int64_t walsh_cap_assignment_mean(const MeshSymbolicInput operands[2])
{
    const uint64_t assignments = UINT64_C(1) << operands[0].axis_count;
    int64_t sum = 0;
    for (uint64_t x = 0; x < assignments; ++x) {
        int64_t points[2] = {0};
        for (size_t j = 0; j < 2; ++j)
            for (size_t i = 0; i < operands[j].term_count; ++i) {
                const int64_t coefficient = walsh_cap_coefficient(&operands[j], i);
                points[j] += walsh_cap_odd_parity(x & operands[j].supports[i]) ? -coefficient : coefficient;
            }
        sum += points[0] * points[1];
    }
    if (sum % (int64_t)assignments) exit(2);
    return sum / (int64_t)assignments;
}

static WalshWorkLimit walsh_reference_limit(const WalshWorkCase *test, bool enumerate)
{
    const size_t terms = test->operands[0].term_count + test->operands[1].term_count;
    const size_t assignments = (size_t)1 << test->operands[0].axis_count;
    /* §02 mesh.work.v1 source-level ceilings on sorted, one-word masks and
     * signed one-limb inputs. A sparse merge advances at least one cursor
     * per visit. Allow 64 units per visit for the two lookups, comparisons,
     * cursor/loop steps and two coefficient loads plus multiply/add on a
     * match. Explicit enumeration allows 64 units per term for indexing,
     * coefficient load, the mask AND, six shift/XOR pairs, sign and sum.
     * It allows 64 per assignment for point initialization, loop control
     * and accumulation. The fixed allowance covers setup, terminal tests,
     * exact division and writing the eight-byte scalar. Both stream using
     * just a few local scalars, with 192 bytes for working storage. The
     * typed fixture is built once and provided to all four paths. */
    const size_t computation = enumerate ? assignments * (64 + 64 * terms) : 64 * terms;
    return (WalshWorkLimit){128 + computation + sizeof(int64_t), test->resident + 192 + sizeof(int64_t)};
}

static MeshApiStatus walsh_reference_at_cap(const WalshWorkCase *test, bool enumerate,
                                             WalshWorkLimit need, WalshWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    const int64_t scalar = enumerate ? walsh_cap_assignment_mean(test->operands) : walsh_cap_sparse_dot(test->operands);
    if (scalar != test->expected) exit(2);
    return MESH_OK;
}

static WalshWorkTrial walsh_mesh_at_cap(const WalshWorkCase *test, bool pinned, WalshWorkLimit cap, size_t output_bytes)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = test->resident;
    config.budget.output_bytes = output_bytes;
    MeshContext *ctx = NULL;
    MeshValue *operands[2] = {NULL, NULL}, *result = NULL;
    WalshWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        for (size_t i = 0; i < 2 && trial.status == MESH_OK; ++i) {
            trial.status = mesh_value_import(ctx, "function.walsh@1", &test->operands[i], sizeof test->operands[i], &operands[i]);
            if (trial.status != MESH_OK && operands[i]) exit(2);
        }
        trial.importing = mesh_context_usage(ctx).charged_work;
    }
    if (trial.status == MESH_OK) {
        const MeshValue *args[] = {operands[0], operands[1]};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *answer = operands[0];
        trial.stage = "inner_mean";
        trial.status = pinned ? mesh_call_specialist(ctx, "S24.walsh.inner_mean.v1", &test->request, args, 2, NULL, &answer)
                              : mesh_call(ctx, &test->request, args, 2, NULL, &answer);
        const MeshAccounting after = mesh_context_usage(ctx);
        trial.inner_mean = after.charged_work - before.charged_work;
        if (trial.status == MESH_OK) result = answer;
        else if (answer != operands[0] || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) exit(2);
    }
    if (trial.status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t scalar = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, result, &scalar);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (scalar != test->expected) exit(2);
            trial.stage = "complete";
        } else if (scalar != INT64_MIN) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0) ||
            mesh_context_diagnostic(ctx).code != trial.status) exit(2);
        mesh_value_release(result);
        mesh_value_release(operands[1]);
        mesh_value_release(operands[0]);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t walsh_mesh_minimum(const WalshWorkCase *test, bool pinned, WalshWorkLimit cap, bool by_bytes)
{
    size_t *limit = by_bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(walsh_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (walsh_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    *limit = hi;
    CHECK(walsh_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status);
    --*limit;
    if (walsh_mesh_at_cap(test, pinned, cap, sizeof(int64_t)).status != MESH_BUDGET) exit(2);
    return hi;
}

static size_t walsh_cap_max(size_t a, size_t b)
{
    return a > b ? a : b;
}

static const char *walsh_cap_status(MeshApiStatus status)
{
    return status == MESH_OK ? "ok" : "budget";
}

static void walsh_cap_comparisons(const char *label, const WalshWorkCase *test, double construction)
{
    const WalshWorkLimit sparse = walsh_reference_limit(test, false), explicit = walsh_reference_limit(test, true);
    const WalshWorkLimit search = {UINT32_MAX, WALSH_CAP_SEARCH_BYTES};
    const size_t direct_min_work = walsh_mesh_minimum(test, true, search, false);
    const size_t routed_min_work = walsh_mesh_minimum(test, false, search, false);
    const size_t work = walsh_cap_max(walsh_cap_max(direct_min_work, routed_min_work), walsh_cap_max(sparse.work, explicit.work));
    const WalshWorkLimit work_only = {work, search.bytes};
    const size_t direct_min_bytes = walsh_mesh_minimum(test, true, work_only, true);
    const size_t routed_min_bytes = walsh_mesh_minimum(test, false, work_only, true);
    const WalshWorkLimit common = {work, walsh_cap_max(walsh_cap_max(direct_min_bytes, routed_min_bytes),
                                                     walsh_cap_max(sparse.bytes, explicit.bytes))};
    BenchSeries sparse_times = {0}, explicit_times = {0}, direct_times = {0}, routed_times = {0};
    WalshWorkTrial direct = {0}, routed = {0};
    MeshApiStatus status;
    MEASURE_SET(true,
        MEASURE_CHECKED(sparse_times, status, walsh_reference_at_cap(test, false, sparse, common), status),
        MEASURE_CHECKED(explicit_times, status, walsh_reference_at_cap(test, true, explicit, common), status),
        MEASURE_CHECKED(direct_times, direct, walsh_mesh_at_cap(test, true, common, sizeof(int64_t)), direct.status),
        MEASURE_CHECKED(routed_times, routed, walsh_mesh_at_cap(test, false, common, sizeof(int64_t)), routed.status));
    printf("work_caps_walsh_inner %s model=mesh.work.v1 implementation=S24.walsh.inner_mean.v1"
           " work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64 " sparse=ok explicit=ok direct=ok routed=ok"
           " fixture_bytes=%zu construction_us=%.3f sparse_upper_work=%zu explicit_upper_work=%zu"
           " sparse_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
           " direct_import_work=%zu direct_inner_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_inner_work=%zu routed_decode_work=%zu",
           label, common.work, common.bytes, test->expected, test->resident, construction * 1e6,
           sparse.work, explicit.work, sparse.bytes, explicit.bytes, direct_min_work, routed_min_work, WALSH_CAP_SEARCH_BYTES,
           direct_min_bytes, routed_min_bytes, direct.work, routed.work, direct.peak, routed.peak,
           direct.importing, direct.inner_mean, direct.decoding, routed.importing, routed.inner_mean, routed.decoding);
    report_series("sparse", &sparse_times);
    report_series("explicit", &explicit_times);
    report_series("direct_job", &direct_times);
    report_series("routed_job", &routed_times);
    putchar('\n');
    bench_timing_next_row();
    for (size_t edge = 0; edge < 2; ++edge) {
        WalshWorkLimit cap = {common.work - (edge == 0), common.bytes - (edge == 1)};
        const bool fixed = edge == 0 && bench_fixed_limits(&cap.work, &cap.bytes);
        direct = walsh_mesh_at_cap(test, true, cap, sizeof(int64_t));
        routed = walsh_mesh_at_cap(test, false, cap, sizeof(int64_t));
        const MeshApiStatus a = walsh_reference_at_cap(test, false, sparse, cap);
        const MeshApiStatus b = walsh_reference_at_cap(test, true, explicit, cap);
        if (fixed) bench_finish_probe();
        if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
        printf("work_caps_walsh_inner_adjacent %s limit=%s work_cap=%zu byte_cap=%zu sparse=%s explicit=%s"
               " direct=%s routed=%s direct_stage=%s routed_stage=%s\n", label, edge ? "bytes" : "work",
               cap.work, cap.bytes, walsh_cap_status(a), walsh_cap_status(b), walsh_cap_status(direct.status),
               walsh_cap_status(routed.status), direct.stage, routed.stage);
    }
    direct = walsh_mesh_at_cap(test, true, common, sizeof(int64_t) - 1);
    routed = walsh_mesh_at_cap(test, false, common, sizeof(int64_t) - 1);
    if (direct.status != MESH_BUDGET || routed.status != MESH_BUDGET ||
        strcmp(direct.stage, "decode") || strcmp(routed.stage, "decode")) exit(2);
    printf("work_caps_walsh_inner_output %s output_pass_bytes=%zu output_refusal_bytes=%zu direct=budget routed=budget\n",
           label, sizeof(int64_t), sizeof(int64_t) - 1);
}

static void walsh_work_cap_case(size_t axes, size_t left, size_t right, size_t overlap, unsigned width, uint32_t seed)
{
    /* Every assignment contributes at most left*right*(2^width-1)^2.
     * The largest fixture (16, 23, 20 bits, 8192 assignments) bounds the
     * sum of absolute products below 2^62 on both native word sizes. */
    if (!overlap || overlap > left || overlap > right || left > 16 || right > 23 || axes > 13 || !width || width > 20 ||
        left + right - overlap > ((size_t)1 << axes)) exit(2);
    const double start = now();
    const size_t terms = left + right;
    uint64_t *axis_ids = malloc(axes * sizeof *axis_ids), *supports = malloc(terms * sizeof *supports);
    uint32_t *magnitudes = malloc(terms * sizeof *magnitudes);
    MeshNumberInput *coefficients = calloc(terms, sizeof *coefficients);
    if (!axis_ids || !supports || !magnitudes || !coefficients) exit(1);
    for (size_t axis = 0; axis < axes; ++axis) axis_ids[axis] = 11 + 3 * axis;
    WalshWorkCase test = {.operands = {{axes, left, axis_ids, supports, coefficients, MESH_DOMAIN_Z},
                                       {axes, right, axis_ids, supports + left, coefficients + left, MESH_DOMAIN_Z}},
                          .request = {.operation_id = "function.inner_mean"},
                          .resident = sizeof test + axes * sizeof *axis_ids +
                                      terms * (sizeof *supports + sizeof *magnitudes + sizeof *coefficients)};
    uint32_t random = seed;
    const uint64_t axis_mask = (UINT64_C(1) << axes) - 1;
    const uint64_t stride = (matrix_word(&random) & axis_mask) | 1;
    const uint32_t top = UINT32_C(1) << (width - 1), max = 2 * top - 1;
    int64_t matching_left[WALSH_CAP_TERMS];
    for (size_t side = 0; side < 2; ++side) {
        const size_t count = test.operands[side].term_count;
        const size_t offset = side ? left : 0;
        WalshWorkTerm terms_by_support[WALSH_CAP_TERMS];
        for (size_t i = 0; i < count; ++i) {
            /* Multiplication by an odd stride permutes the masks. Ordinals
             * less than overlap are shared. All other ordinals are unique. */
            const size_t ordinal = side && i >= overlap ? left + i - overlap : i;
            const uint32_t draw = matrix_word(&random);
            const uint32_t magnitude = i ? 1 + draw % max : top + draw % top;
            int sign = i == 1 || (i > 2 && (draw >> 31)) ? -1 : 1;
            if (side && i < overlap && seed == 2) sign = -sign;
            const int64_t coefficient = (int64_t)sign * magnitude;
            terms_by_support[i] = (WalshWorkTerm){(ordinal * stride) & axis_mask, magnitude, sign};
            if (i < overlap) {
                /* An independent expected sum uses the planted pairs before
                 * sorting. The conventional merge and explicit mean both
                 * consume the resulting public descriptors. */
                if (side) test.expected += matching_left[i] * coefficient;
                else matching_left[i] = coefficient;
            }
        }
        qsort(terms_by_support, count, sizeof *terms_by_support, walsh_cap_compare_term);
        for (size_t i = 0; i < count; ++i) {
            const size_t slot = offset + i;
            supports[slot] = terms_by_support[i].support;
            magnitudes[slot] = terms_by_support[i].magnitude;
            coefficients[slot].numerator = (MeshIntegerInput){terms_by_support[i].sign, 1, &magnitudes[slot]};
        }
    }
    const double construction = now() - start;
    char label[160];
    snprintf(label, sizeof label, "axes=%zu assignments=%zu left=%zu right=%zu overlap=%zu width=%u seed=%" PRIu32,
             axes, (size_t)1 << axes, left, right, overlap, width, seed);
    walsh_cap_comparisons(label, &test, construction);
    free(coefficients);
    free(magnitudes);
    free(supports);
    free(axis_ids);
}

static void run_walsh_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        walsh_work_cap_case(5, 3, 5, 2, 5, seed);
        walsh_work_cap_case(9, 9, 12, 4, 12, seed);
        walsh_work_cap_case(13, 16, 23, 7, 20, seed);
    }
}
