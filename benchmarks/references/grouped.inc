enum { GROUPS_MAX = 4, GROUPED_BYTES = 8 * 1024 * 1024 };

static void grouped_case(size_t n, size_t groups, unsigned width, uint32_t seed)
{
    MeshAxisGroup axes[GROUPS_MAX];
    int64_t factors[2 * GROUPS_MAX], reference[3 * GROUPS_MAX];
    const size_t expanded = n - groups + 1;
    const int64_t scale = INT64_C(1) << (width - 1);
    uint32_t state = seed;
    const double start = now();
    size_t first = 0;
    for (size_t g = 0; g < groups; ++g) {
        /* One width-bearing axis and ordinary small groups keep the total
           in i64. The final repeated group has one feasible coordinate. */
        const size_t repeats = g + 1 == groups ? expanded : 1;
        axes[g] = (MeshAxisGroup){first, repeats, 2};
        first += repeats;
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        int64_t left = g ? 1 : scale, right = g + 1 == groups ? 0 : (state >> 31);
        if (state & UINT32_C(0x10000)) {
            const int64_t saved = left;
            left = right;
            right = saved;
        }
        factors[2 * g] = left;
        factors[2 * g + 1] = right;
        reference[3 * g] = (int64_t)repeats;
        reference[3 * g + 1] = left;
        reference[3 * g + 2] = right;
    }
    const double construction = now() - start;
    const size_t input_bytes = groups * (sizeof(MeshAxisGroup) + 2 * sizeof(int64_t));
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    config.budget.live_bytes = GROUPED_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const MeshGroupedProductI64Input input = {axes, groups, factors, 2 * groups};
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &value));
    const double import = now() - import_start;
    char label[128];
    snprintf(label, sizeof label, "grouped_product n=%zu groups=%zu width=%u seed=%u logical=2^%zu",
             n, groups, width, (unsigned)seed, n);
    const ScalarCase sample = {label, "S16", {"function.sum", NULL, 0}, reference, n, groups,
                            input_bytes, GROUPED_BYTES, (3 * groups + 1) * sizeof(int64_t), construction, import,
                            grouped_total, n <= 16 ? grouped_enumeration : NULL, NULL, 0};
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

typedef struct {
    const int64_t *factors;
    const uint64_t *counts;
} GroupedPoint;

static int64_t grouped_point_power(const void *fixture, size_t n, size_t groups)
{
    (void)n;
    const GroupedPoint *point = fixture;
    int64_t result = 1;
    for (size_t i = 0; i < 2 * groups; ++i) {
        int64_t base = point->factors[i];
        for (uint64_t count = point->counts[i]; count;) {
            if (count & 1u)
                result *= base;
            count >>= 1;
            if (count)
                base *= base;
        }
    }
    return result;
}

static int64_t grouped_point_explicit(const void *fixture, size_t n, size_t groups)
{
    const GroupedPoint *point = fixture;
    int64_t *selected = malloc(n * sizeof *selected);
    if (!selected)
        exit(1);
    size_t at = 0;
    for (size_t i = 0; i < 2 * groups; ++i)
        for (uint64_t j = 0; j < point->counts[i]; ++j)
            selected[at++] = point->factors[i];
    if (at != n)
        exit(2);
    int64_t result = 1;
    for (size_t i = 0; i < n; ++i)
        result *= selected[i];
    free(selected);
    return result;
}

static void grouped_point_case(size_t n, size_t groups, unsigned width, uint32_t seed)
{
    MeshAxisGroup axes[GROUPS_MAX];
    int64_t factors[2 * GROUPS_MAX];
    uint64_t counts[2 * GROUPS_MAX];
    uint32_t state = seed;
    const double start = now();
    size_t first = 0;
    for (size_t g = 0; g < groups; ++g) {
        const size_t repeated = n / groups + (g < n % groups);
        axes[g] = (MeshAxisGroup){first, repeated, 2};
        first += repeated;
        state = state * UINT32_C(1664525) + UINT32_C(1013904223);
        factors[2 * g] = state & UINT32_C(0x10000) ? -1 : 1;
        factors[2 * g + 1] = INT64_C(1) << (width - 1);
        if (state & UINT32_C(0x08000))
            factors[2 * g + 1] = -factors[2 * g + 1];
        /* Select the width-bearing coefficient once so every i64 result fits. */
        counts[2 * g] = repeated - (g == 0);
        counts[2 * g + 1] = g == 0;
    }
    const double construction = now() - start;
    const size_t input_bytes = groups * (sizeof *axes + 2 * sizeof *factors + 2 * sizeof *counts);
    const bool bounded = n <= (GROUPED_BYTES - input_bytes) / sizeof(int64_t);
    const GroupedPoint point = {factors, counts};
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = GROUPED_BYTES - input_bytes;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    CHECK(mesh_context_create(&config, &ctx));
    const MeshGroupedProductI64Input input = {axes, groups, factors, 2 * groups};
    const double import_start = now();
    CHECK(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &value));
    const double import = now() - import_start;
    const MeshAttr coordinates = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {counts, 2 * groups}}};
    char label[192];
    snprintf(label, sizeof label, "grouped_point n=%zu groups=%zu width=%u seed=%u logical=2^%zu "
             "explicit_required_bytes=%" PRIu64, n, groups, width, (unsigned)seed, n,
             (uint64_t)n * sizeof(int64_t) + input_bytes);
    const ScalarCase sample = {label, "S16.grouped.evaluate_counts.v1", {"function.evaluate_counts", &coordinates, 1},
                               &point, n, groups, input_bytes, GROUPED_BYTES, bounded ? n * sizeof(int64_t) : 0,
                               construction, import, grouped_point_power, bounded ? grouped_point_explicit : NULL,
                               "materialized_point_exceeds_byte_cap", 0};
    compare_scalar(ctx, value, &sample);
    mesh_value_release(value);
    CHECK(mesh_context_destroy(ctx));
}

static void run_grouped_point_comparisons(void)
{
    const uint64_t dimensions[] = {4, 16, 64, 256, 4096, UINT64_C(1000000), UINT64_C(1000000000000)};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
            if (dimensions[i] <= SIZE_MAX)
                grouped_point_case((size_t)dimensions[i], 2, 1, seed);
        for (size_t groups = 1; groups <= GROUPS_MAX; groups *= 2)
            for (unsigned width = 1; width <= 9; width += 4)
                if (groups != 2 || width != 1)
                    grouped_point_case(16, groups, width, seed);
    }
}
