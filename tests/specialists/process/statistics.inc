static void *process_fault_alloc(void *opaque, size_t bytes)
{
    ProcessFaultAllocator *allocator = opaque;
    if (++allocator->attempted == allocator->fail_at)
        return NULL;
    void *memory = malloc(bytes ? bytes : 1);
    if (memory)
        ++allocator->live;
    return memory;
}

static void process_fault_free(void *opaque, void *memory)
{
    ProcessFaultAllocator *allocator = opaque;
    if (memory) {
        assert(allocator->live > 0);
        --allocator->live;
    }
    free(memory);
}

static void *process_fault_realloc(void *opaque, void *memory, size_t bytes)
{
    ProcessFaultAllocator *allocator = opaque;
    if (!memory)
        return process_fault_alloc(opaque, bytes);
    if (!bytes) {
        process_fault_free(opaque, memory);
        return NULL;
    }
    return ++allocator->attempted == allocator->fail_at ? NULL : realloc(memory, bytes);
}

static void check_pgf_checkpoint_faults(void)
{
    const MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 1000000}};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1};
    size_t failures = 0;
    for (size_t d = 0; d < 2; ++d) {
        const bool enclosed = d != 0;
        MeshPolicy policy = mesh_policy_default();
        if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
        for (size_t mode = 0; mode < 2; ++mode) {
            const char *pin = mode ? NULL : "S38.pgf.cdf_prefix.v1";
            MeshConfig config = mesh_config_default();
            ProcessFaultAllocator allocator = {0};
            config.allocator = (MeshAllocator){&allocator, process_fault_alloc, process_fault_realloc, process_fault_free};
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *input = pgf_shifted(ctx, enclosed, 3, 2), *result = NULL;
            const size_t attempted = allocator.attempted, live = allocator.live;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &result) == MESH_OK);
            const size_t allocations = allocator.attempted - attempted;
            check_pgf_checkpoint(ctx, result, enclosed, 1);
            assert(allocator.live == live && allocations > 0);
            size_t prior_work = 0;
            for (size_t fail = 1; fail <= allocations; ++fail) {
                const size_t before_work = mesh_context_usage(ctx).charged_work;
                allocator.fail_at = allocator.attempted + fail;
                pgf_reject(ctx, pin, &cdf, &policy, input, input, MESH_NOMEM);
                const size_t charged = mesh_context_usage(ctx).charged_work - before_work;
                assert(allocator.attempted >= allocator.fail_at && allocator.live == live && charged >= prior_work);
                prior_work = charged;
                allocator.fail_at = 0;
            }
            assert(prior_work > 0);
            failures += allocations;
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        }
    }
    printf("S38 full-support CDF passed %zu allocation failures across exact/enclosed pinned and routed calls.\n", failures);
}

static MeshNumberInput statistics_atom(bool enclosed, int units, int upper, uint32_t *magnitude)
{
    static const uint32_t four = 4;
    MeshNumberInput value = {0};
    if (enclosed) {
        value.interval = (MeshInterval){units / 4.0, upper / 4.0};
    } else if (units) {
        *magnitude = (uint32_t)(units < 0 ? -units : units);
        value.numerator = (MeshIntegerInput){units < 0 ? -1 : 1, 1, magnitude};
        value.denominator = (MeshIntegerInput){1, 1, &four};
    }
    return value;
}

static void check_weighted_population_oracle(bool enclosed)
{
    const int point_rows[] = {-4, 6, 8, -2, 2, -8}, point_weights[] = {2, 6, 4};
    const uint64_t repeats[] = {2, 1, 1};
    uint32_t magnitudes[9];
    MeshNumberInput rows[6], weights[3];
    for (size_t i = 0; i < 6; ++i)
        rows[i] = statistics_atom(enclosed, point_rows[i], point_rows[i] + (i == 0 || i == 5), &magnitudes[i]);
    for (size_t i = 0; i < 3; ++i)
        weights[i] = statistics_atom(enclosed, point_weights[i], point_weights[i] + (i == 1), &magnitudes[6 + i]);
    const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    const MeshNumericStatsInput a = {domain, 2, 1, rows, weights, repeats};
    const MeshNumericStatsInput b = {domain, 2, 2, rows + 2, weights + 1, repeats + 1};
    const char *format = "stats.weighted_summary@1/numeric-input";
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *left = NULL, *right = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &a, sizeof a, &left) == MESH_OK);
    assert(mesh_value_import(ctx, format, &b, sizeof b, &right) == MESH_OK);
    const MeshRequest summarize = {.operation_id = "stats.summarize"}, merge = {.operation_id = "stats.merge"},
                      moments = {.operation_id = "distribution.moments12"};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *left_args[] = {left};
    MeshValue *alias = NULL, *combined = NULL, *result = NULL;
    assert(mesh_call_specialist(ctx, "S39.stats.summarize.v1", &summarize, left_args, 1, &policy, &alias) == MESH_OK);
    assert(alias == left);
    mesh_value_release(left);
    const MeshValue *parts[] = {alias, right};
    assert(mesh_call_specialist(ctx, "S39.stats.merge.v1", &merge, parts, 2, &policy, &combined) == MESH_OK);
    const MeshValue *full[] = {combined};
    assert(mesh_call(ctx, &moments, full, 1, &policy, &result) == MESH_OK);
    MeshValue *mean = NULL, *covariance = NULL;
    assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
    MeshInterval bounds[6];
    if (enclosed)
        for (size_t i = 0; i < 6; ++i) {
            MeshValue *entry = process_entry(ctx, i < 2 ? mean : covariance, i < 2 ? i : i - 2, &policy);
            assert(mesh_value_get_interval(ctx, entry, &bounds[i]) == MESH_OK);
            assert(isfinite(bounds[i].lower) && isfinite(bounds[i].upper));
            assert(bounds[i].upper - bounds[i].lower < 5);
            mesh_value_release(entry);
        }

    /* Expand the four actual rows in an independent integer oracle. Each
     * value and weight is an integer number of quarters. */
    for (unsigned corner = 0; corner < (enclosed ? 8u : 1u); ++corner) {
        int64_t first[] = {0, 0}, second[] = {0, 0, 0, 0}, total = 0;
        for (size_t group = 0; group < 3; ++group) {
            const int64_t x = (int64_t)point_rows[2 * group] + (group == 0 ? (corner & 1u) : 0);
            const int64_t y = (int64_t)point_rows[2 * group + 1] + (group == 2 ? ((corner >> 1) & 1u) : 0);
            const int64_t w = point_weights[group] + (group == 1 ? ((corner >> 2) & 1u) : 0);
            for (uint64_t i = 0; i < repeats[group]; ++i) {
                total += w;
                first[0] += w * x;
                first[1] += w * y;
                second[0] += w * x * x;
                second[1] += w * x * y;
                second[2] += w * y * x;
                second[3] += w * y * y;
            }
        }
        for (size_t i = 0; i < 6; ++i) {
            const size_t position = i < 2 ? i : i - 2;
            const int64_t numerator = i < 2 ? first[position] :
                second[position] * total - first[position / 2] * first[position % 2];
            const uint64_t denominator = (uint64_t)(i < 2 ? 4 * total : 16 * total * total);
            if (enclosed) {
                const double expected = (double)numerator / (double)denominator;
                assert(bounds[i].lower <= expected && expected <= bounds[i].upper);
            } else {
                process_fraction(ctx, process_entry(ctx, i < 2 ? mean : covariance, position, &policy),
                                 false, numerator, denominator);
            }
        }
    }
    mesh_value_release(covariance);
    mesh_value_release(mean);
    mesh_value_release(result);
    mesh_value_release(combined);
    const MeshAccounting before = mesh_context_usage(ctx);
    weights[0] = statistics_atom(enclosed, -1, 1, &magnitudes[6]);
    MeshValue *unchanged = alias;
    assert(mesh_value_import(ctx, format, &a, sizeof a, &unchanged) == MESH_INVALID);
    const MeshNumericStatsInput too_large = {domain, 2, SIZE_MAX, rows, weights, repeats};
    assert(mesh_value_import(ctx, format, &too_large, sizeof too_large, &unchanged) == MESH_RANGE);
    weights[0] = statistics_atom(enclosed, 2, 2, &magnitudes[6]);
    const MeshNumericStatsInput wrong_dimension = {domain, 1, 1, rows, weights, repeats};
    MeshValue *different = NULL;
    assert(mesh_value_import(ctx, format, &wrong_dimension, sizeof wrong_dimension, &different) == MESH_OK);
    const MeshValue *bad[] = {alias, different};
    assert(mesh_call_specialist(ctx, "S39.stats.merge.v1", &merge, bad, 2, &policy, &unchanged) == MESH_INVALID);
    mesh_value_release(different);
    assert(unchanged == alias && mesh_context_usage(ctx).live_bytes == before.live_bytes);
    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(right);
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *numeric_summary(MeshContext *ctx, MeshDomain domain, size_t dimensions, size_t groups,
                                  const MeshNumberInput *rows, const MeshNumberInput *weights, const uint64_t *repeats)
{
    const MeshNumericStatsInput input = {domain, dimensions, groups, rows, weights, repeats};
    MeshValue *summary = NULL;
    assert(mesh_value_import(ctx, "stats.weighted_summary@1/numeric-input", &input, sizeof input, &summary) == MESH_OK);
    return summary;
}

static void stats_reject(MeshContext *ctx, const char *pin, const MeshRequest *request, const MeshPolicy *policy,
                         const MeshValue *const *operands, size_t count, MeshValue *marker, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = marker;
    const MeshApiStatus status = stats_call(ctx, pin, request, operands, count, policy, &out);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s (%s)\n", pin ? pin : request->operation_id,
                mesh_status_string(expected), mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == expected && out == marker && mesh_context_diagnostic(ctx).code == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void check_q_summary_repeated_merge(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput rows[] = {{.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
                                    {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}}};
    const MeshNumberInput weights[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const uint64_t repeats[] = {1, 1};
    const MeshRequest merge = {.operation_id = "stats.merge"}, moments = {.operation_id = "distribution.moments12"};
    const size_t expected_width[] = {3, 4, 5, 6};
    size_t max_work = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        MeshValue *summary = numeric_summary(ctx, MESH_DOMAIN_Q, 1, 2, rows, weights, repeats);
        MeshValueInfo initial;
        assert(mesh_value_describe(summary, &initial) == MESH_OK && initial.coefficient_bits_upper == 3);
        /* The ith doubling scales (W,S,T)=(2,1,5/2) by 2^i. All its limbs
         * fit inline, and the mean 1/2 and variance 1 remain invariant. */
        for (size_t i = 0; i < sizeof expected_width / sizeof *expected_width; ++i) {
            const MeshValue *args[] = {summary, summary};
            MeshValue *merged = NULL;
            const size_t before = mesh_context_usage(ctx).charged_work;
            assert(stats_call(ctx, mode ? NULL : "S39.stats.merge.v1", &merge, args, 2, NULL, &merged) == MESH_OK);
            const size_t work = mesh_context_usage(ctx).charged_work - before;
            if (work > max_work)
                max_work = work;
            MeshValueInfo info;
            assert(mesh_value_describe(merged, &info) == MESH_OK && info.coefficient_bits_upper == expected_width[i] &&
                   info.stored_bytes == initial.stored_bytes);
            mesh_value_release(summary);
            summary = merged;
        }
        const MeshValue *args[] = {summary};
        MeshValue *result = NULL, *mean = NULL, *covariance = NULL;
        assert(stats_call(ctx, mode ? NULL : "S39.stats.moments12.v1", &moments, args, 1, NULL, &result) == MESH_OK);
        assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
        process_fraction(ctx, process_entry(ctx, mean, 0, NULL), false, 1, 2);
        process_fraction(ctx, process_entry(ctx, covariance, 0, NULL), false, 1, 1);
        mesh_value_release(covariance);
        mesh_value_release(mean);
        mesh_value_release(result);
        mesh_value_release(summary);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("S39 repeated exact merges used at most %zu work units per pinned/routed call at the default cap.\n", max_work);
    printf("registration_oracle S39.stats.merge.v1 inputs=4,4 domain=4 case=repeated-merge-exact-width checks=4\n");
    printf("registration_oracle S39.stats.moments12.v1 inputs=4 domain=3 case=repeated-merge-invariant-covariance checks=2\n");
}

static void check_three_feature_summary(bool enclosed)
{
    enum { DIMENSIONS = 3, GROUPS = 3 };
    const int quarters[GROUPS][DIMENSIONS] = {{-4, 6, 3}, {8, -2, -5}, {2, -8, 7}};
    const int weight_quarters[] = {2, 6, 10};
    const uint64_t repeats[] = {2, 3, 1};
    const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    uint32_t magnitudes[GROUPS][DIMENSIONS + 1];
    MeshNumberInput rows[GROUPS][DIMENSIONS], weights[GROUPS];
    int64_t mass[GROUPS], total = 0;
    for (size_t g = 0; g < GROUPS; ++g) {
        for (size_t j = 0; j < DIMENSIONS; ++j)
            rows[g][j] = statistics_atom(enclosed, quarters[g][j], quarters[g][j], &magnitudes[g][j]);
        weights[g] = statistics_atom(enclosed, weight_quarters[g], weight_quarters[g], &magnitudes[g][DIMENSIONS]);
        mass[g] = weight_quarters[g] * (int64_t)repeats[g];
        total += mass[g];
    }
    const MeshRequest summarize = {.operation_id = "stats.summarize"}, merge = {.operation_id = "stats.merge"},
                      moments = {.operation_id = "distribution.moments12"};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL, *other = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(&config, &other) == MESH_OK);
        MeshValue *leaf[GROUPS], *alias = NULL;
        for (size_t g = 0; g < GROUPS; ++g)
            leaf[g] = numeric_summary(ctx, domain, DIMENSIONS, 1, rows[g], weights + g, repeats + g);
        const MeshValue *args[] = {leaf[0], leaf[1]};
        const size_t live = mesh_context_usage(ctx).live_bytes;
        const char *merge_pin = mode ? NULL : "S39.stats.merge.v1";
        assert(stats_call(ctx, mode ? NULL : "S39.stats.summarize.v1", &summarize, args, 1, &policy, &alias) == MESH_OK);
        assert(alias == leaf[0]);
        mesh_value_release(leaf[0]);
        leaf[0] = alias;
        assert(mesh_context_usage(ctx).live_bytes == live);
        for (size_t association = 0; association < 2; ++association) {
            const size_t last = association ? 0 : 2;
            args[0] = leaf[association];
            args[1] = leaf[association + 1];
            MeshValue *partial = NULL, *full = NULL, *result = NULL, *mean = NULL, *covariance = NULL;
            assert(stats_call(ctx, merge_pin, &merge, args, 2, &policy, &partial) == MESH_OK);
            args[0] = association ? leaf[last] : partial;
            args[1] = association ? partial : leaf[last];
            assert(stats_call(ctx, merge_pin, &merge, args, 2, &policy, &full) == MESH_OK);
            args[0] = full;
            assert(stats_call(ctx, mode ? NULL : "S39.stats.moments12.v1", &moments, args, 1, &policy, &result) == MESH_OK);
            assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
            for (size_t i = 0; i < DIMENSIONS; ++i) {
                int64_t numerator = 0;
                for (size_t g = 0; g < GROUPS; ++g)
                    numerator += mass[g] * quarters[g][i];
                process_fraction(ctx, process_entry(ctx, mean, i, &policy), enclosed, numerator, (uint64_t)(4 * total));
                for (size_t j = 0; j < DIMENSIONS; ++j) {
                    /* The covariance oracle sums weighted pairwise differences
                     * directly. The scale is exact because total is a power of two. */
                    int64_t pair_sum = 0;
                    for (size_t a = 0; a < GROUPS; ++a)
                        for (size_t b = a + 1; b < GROUPS; ++b)
                            pair_sum += mass[a] * mass[b] * (quarters[a][i] - quarters[b][i]) * (quarters[a][j] - quarters[b][j]);
                    process_fraction(ctx, process_entry(ctx, covariance, i * DIMENSIONS + j, &policy), enclosed,
                                     pair_sum, (uint64_t)(16 * total * total));
                }
            }
            mesh_value_release(covariance);
            mesh_value_release(mean);
            mesh_value_release(result);
            mesh_value_release(full);
            mesh_value_release(partial);
        }
        MeshValue *foreign = numeric_summary(other, domain, DIMENSIONS, 1, rows[1], weights + 1, repeats + 1);
        args[0] = leaf[0];
        args[1] = foreign;
        stats_reject(ctx, merge_pin, &merge, &policy, args, 2, leaf[0], MESH_INVALID);
        mesh_value_release(foreign);
        for (size_t g = 0; g < GROUPS; ++g)
            mesh_value_release(leaf[g]);
        assert(mesh_context_destroy(ctx) == MESH_OK && mesh_context_destroy(other) == MESH_OK);
    }
    const int d = domain;
    printf("registration_oracle S39.stats.summarize.v1 inputs=%d domain=%d case=three-feature-alias-identity checks=1\n", d, d);
    printf("registration_oracle S39.stats.merge.v1 inputs=%d,%d domain=%d case=three-feature-merge-associativity checks=24\n", d, d, d);
    printf("registration_oracle S39.stats.moments12.v1 inputs=%d domain=3 case=three-feature-pairwise-covariance checks=24\n", d);
}

static void wide_stats_leaves(MeshContext *ctx, MeshValue **first, MeshValue **second)
{
    const uint32_t one = 1, three = 3;
    const MeshNumberInput x = {.numerator = {1, 1, &one}}, y = {.numerator = {1, 1, &three}};
    const uint64_t repeats = UINT64_MAX;
    *first = numeric_summary(ctx, MESH_DOMAIN_Q, 1, 1, &x, &x, &repeats);
    *second = numeric_summary(ctx, MESH_DOMAIN_Q, 1, 1, &y, &x, &repeats);
}

static bool wide_stats_merge_fits(const char *pin, size_t cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *first = NULL, *second = NULL;
    wide_stats_leaves(ctx, &first, &second);
    MeshValue *out = first;
    const MeshValue *operands[] = {first, second};
    const MeshRequest merge = {.operation_id = "stats.merge"};
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = stats_call(ctx, pin, &merge, operands, 2, NULL, &out);
    if (status == MESH_OK) {
        assert(out != first);
        mesh_value_release(out);
    } else {
        assert(status == MESH_BUDGET && out == first && mesh_context_diagnostic(ctx).code == MESH_BUDGET);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes && after.charged_work <= cap);
    mesh_value_release(second);
    mesh_value_release(first);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status == MESH_OK;
}

static size_t stats_route_faults(MeshContext *ctx, ProcessFaultAllocator *allocator, const char *pin,
                                 const MeshRequest *request, const MeshValue *const *operands, size_t count,
                                 MeshValue *marker, size_t allocations)
{
    const size_t live = allocator->live;
    size_t prior_work = 0;
    for (size_t i = 1; i <= allocations; ++i) {
        allocator->fail_at = allocator->attempted + i;
        const size_t before = mesh_context_usage(ctx).charged_work;
        stats_reject(ctx, pin, request, NULL, operands, count, marker, MESH_NOMEM);
        const size_t charged = mesh_context_usage(ctx).charged_work - before;
        assert(allocator->attempted >= allocator->fail_at && allocator->live == live && charged >= prior_work);
        prior_work = charged;
        allocator->fail_at = 0;
    }
    assert(prior_work > 0);
    return allocations;
}

static void check_wide_stats_allocations(void)
{
    const MeshRequest merge = {.operation_id = "stats.merge"}, moments = {.operation_id = "distribution.moments12"};
    size_t failures = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        const char *merge_pin = mode ? NULL : "S39.stats.merge.v1";
        const char *moments_pin = mode ? NULL : "S39.stats.moments12.v1";
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        ProcessFaultAllocator allocator = {0};
        config.allocator = (MeshAllocator){&allocator, process_fault_alloc, process_fault_realloc, process_fault_free};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *first = NULL, *second = NULL, *merged = NULL;
        const MeshAccounting initial = mesh_context_usage(ctx);
        wide_stats_leaves(ctx, &first, &second);
        MeshValueInfo lhs, rhs = {0};
        assert(mesh_value_describe(first, &lhs) == MESH_OK && mesh_value_describe(second, &rhs) == MESH_OK);
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t headers = before.live_bytes - initial.live_bytes - lhs.stored_bytes - rhs.stored_bytes;
        const MeshValue *args[] = {first, second};
        size_t attempted = allocator.attempted;
        assert(stats_call(ctx, merge_pin, &merge, args, 2, NULL, &merged) == MESH_OK);
        const size_t merge_allocations = allocator.attempted - attempted;
        const size_t work = mesh_context_usage(ctx).charged_work;
        MeshValueInfo info;
        /* With M=UINT64_MAX the summary is (2M,4M,10M). Its widest
         * coefficient has 68 bits, and actual heap bytes remain in use. */
        assert(mesh_value_describe(merged, &info) == MESH_OK && info.coefficient_bits_upper == 68);
        assert(mesh_context_usage(ctx).live_bytes - before.live_bytes == info.stored_bytes + headers / 2);
        assert(info.stored_bytes > lhs.stored_bytes);
        const MeshValue *full[] = {merged};
        MeshValue *result = NULL, *mean = NULL, *covariance = NULL;
        attempted = allocator.attempted;
        assert(stats_call(ctx, moments_pin, &moments, full, 1, NULL, &result) == MESH_OK);
        const size_t moment_allocations = allocator.attempted - attempted;
        assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &covariance) == MESH_OK);
        process_fraction(ctx, process_entry(ctx, mean, 0, NULL), false, 2, 1);
        process_fraction(ctx, process_entry(ctx, covariance, 0, NULL), false, 1, 1);
        mesh_value_release(covariance);
        mesh_value_release(mean);
        mesh_value_release(result);
        failures += stats_route_faults(ctx, &allocator, merge_pin, &merge, args, 2, merged, merge_allocations);
        failures += stats_route_faults(ctx, &allocator, moments_pin, &moments, full, 1, merged, moment_allocations);
        mesh_value_release(merged);
        mesh_value_release(second);
        mesh_value_release(first);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        size_t low = before.charged_work, high = work;
        assert(!wide_stats_merge_fits(merge_pin, low) && wide_stats_merge_fits(merge_pin, high));
        while (high - low > 1) {
            const size_t middle = low + (high - low) / 2;
            if (wide_stats_merge_fits(merge_pin, middle)) high = middle;
            else low = middle;
        }
        printf("S39 wide exact merge %s refused and admitted at adjacent work caps %zu/%zu.\n",
               mode ? "routed" : "pinned", low, high);
    }
    printf("S39 wide exact merge and covariance passed %zu pinned/routed allocation failures.\n", failures);
    printf("registration_oracle S39.stats.merge.v1 inputs=4,4 domain=4 case=multilimb-summary-width checks=1\n");
    printf("registration_oracle S39.stats.moments12.v1 inputs=4 domain=3 case=multilimb-weighted-covariance checks=2\n");
}

static void check_markov_condition(void)
{
    const uint64_t initial[] = {1, 0, 0}, initial_den[] = {1, 1, 1};
    uint64_t transitions[] = {1, 1, 2, 0, 1, 0, 0, 0, 1};
    const uint64_t transition_den[] = {4, 4, 4, 1, 1, 1, 1, 1, 1};
    const MeshMarkovRationalInput model = {3, initial, initial_den, transitions, transition_den};
    const char *formats[] = {"distribution.markov@1", "distribution.markov@1/enclosed-input"};
    for (unsigned mode = 0; mode < 2; ++mode) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *process = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, formats[mode], &model, sizeof model, &process) == MESH_OK);
        const MeshValue *inputs[] = {process};
        MeshPolicy policy = mesh_policy_default();
        if (mode)
            policy.precision = MESH_PRECISION_ENCLOSED;
        uint64_t indices[] = {2, 0};
        MeshAttr attrs[] = {
            {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, 2}},
            {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 1},
        };
        const MeshRequest condition = {"distribution.condition", attrs, 2};
        const char *pin = "S37.markov.condition.v1";
        for (unsigned pinned = 0; pinned < 2; ++pinned) {
            MeshValue *state = NULL;
            const MeshApiStatus s = pinned ? mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &state)
                                           : mesh_call(ctx, &condition, inputs, 1, &policy, &state);
            assert(s == MESH_OK);
            const MeshValue *vector[] = {state};
            MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
            const MeshRequest entry = {"vector.entry", &index, 1};
            const char *fractions[] = {"1/3", "0", "2/3"};
            const double floor[] = {0x1.5555555555555p-2, 0.0, 0x1.5555555555555p-1};
            for (size_t i = 0; i < 3; ++i) {
                MeshValue *scalar = NULL;
                index.as.u64 = i;
                assert(mesh_call(ctx, &entry, vector, 1, &policy, &scalar) == MESH_OK);
                if (mode) {
                    MeshInterval bounds;
                    assert(mesh_value_get_interval(ctx, scalar, &bounds) == MESH_OK);
                    const double ceil = i == 1 ? 0.0 : nextafter(floor[i], INFINITY);
                    assert(bounds.lower <= floor[i] && bounds.upper >= ceil);
                } else {
                    canonical(ctx, scalar, fractions[i]);
                }
                mesh_value_release(scalar);
            }
            mesh_value_release(state);
        }
        MeshValue *unchanged = process;
        indices[1] = indices[0];
        assert(mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        indices[1] = 3;
        assert(mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        attrs[0].as.u64_list.length = 1;
        attrs[1].as.u64 = 0;
        assert(mesh_call_specialist(ctx, pin, &condition, inputs, 1, &policy, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        transitions[0] = 2;
        assert(mesh_value_import(ctx, formats[mode], &model, sizeof model, &unchanged) == MESH_INVALID);
        assert(unchanged == process);
        transitions[0] = 1;
        mesh_value_release(process);
        assert(mesh_context_destroy(ctx) == MESH_OK);
        const int domain = mode ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        printf("registration_oracle S37.markov.condition.v1 inputs=%d domain=%d case=non-dyadic-selected-mass checks=3\n",
               domain, domain);
    }
}
