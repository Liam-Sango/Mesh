static void check_pgf_number(MeshContext *ctx, MeshValue *value, bool enclosed, unsigned lower,
                             unsigned upper, unsigned denominator)
{
    if (!enclosed) {
        process_fraction(ctx, value, false, lower, denominator);
        return;
    }
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
    assert(isfinite(bounds.lower) && isfinite(bounds.upper));
    assert(bounds.lower <= (double)lower / denominator && bounds.upper >= (double)upper / denominator);
    assert(bounds.upper - bounds.lower < 2);
    mesh_value_release(value);
}

static void check_pgf_corner_oracle(bool enclosed)
{
    const MeshBernoulliGroup trials[] = {{2, 1, 4}, {1, 3, 4}, {1, 4, 4}};
    const MeshBernoulliPgfInput exact = {3, trials};
    const MeshBernoulliIntervalGroup intervals[] = {{2, {0.25, 0.5}}, {1, {0.5, 0.75}}, {1, {1, 1}}};
    const MeshBernoulliIntervalPgfInput spread = {3, intervals};
    unsigned minimum[5], maximum[5], cdf_low[5], cdf_high[5], mean_lo = 0, mean_hi = 0, var_lo = 0, var_hi = 0;
    /* A PMF is multi-affine in individual probabilities. Enumerate every
     * corner of that box, allowing the two repeated trials independently. */
    for (unsigned corner = 0; corner < (enclosed ? 8u : 1u); ++corner) {
        const unsigned prob[] = {enclosed ? 1 + (corner & 1u) : 1,
                                  enclosed ? 1 + (corner >> 1 & 1u) : 1,
                                  enclosed ? 2 + (corner >> 2 & 1u) : 3};
        unsigned density[5], cumulative = 0, mean = 0, second = 0;
        pgf_enumerate(prob, density);
        for (unsigned i = 0; i < 5; ++i) {
            cumulative += density[i];
            if (!corner || density[i] < minimum[i]) minimum[i] = density[i];
            if (!corner || density[i] > maximum[i]) maximum[i] = density[i];
            if (!corner || cumulative < cdf_low[i]) cdf_low[i] = cumulative;
            if (!corner || cumulative > cdf_high[i]) cdf_high[i] = cumulative;
            mean += i * density[i];
            second += i * i * density[i];
        }
        assert(cumulative == 64);
        const unsigned variance = second * 64 - mean * mean;
        if (!corner || mean < mean_lo) mean_lo = mean;
        if (!corner || mean > mean_hi) mean_hi = mean;
        if (!corner || variance < var_lo) var_lo = variance;
        if (!corner || variance > var_hi) var_hi = variance;
    }
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const char *format = enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1";
    assert(mesh_value_import(ctx, format, enclosed ? (const void *)&spread : &exact,
                             enclosed ? sizeof spread : sizeof exact, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest pmf = {"distribution.prefix_pmf", &k, 1}, cdf = {"distribution.cdf_prefix", &k, 1};
    for (size_t cutoff = 0; cutoff < 5; ++cutoff) {
        k.as.u64 = cutoff;
        MeshValue *prefix = NULL;
        assert(mesh_call_specialist(ctx, "S38.pgf.prefix_pmf.v1", &pmf, args, 1, &policy, &prefix) == MESH_OK);
        for (size_t i = 0; i <= cutoff; ++i)
            check_pgf_number(ctx, process_entry(ctx, prefix, i, &policy), enclosed, minimum[i], maximum[i], 64);
        mesh_value_release(prefix);
        for (size_t pinned = 0; pinned < 2; ++pinned) {
            MeshValue *cumulative = NULL;
            const MeshApiStatus status = pinned ?
                mesh_call_specialist(ctx, "S38.pgf.cdf_prefix.v1", &cdf, args, 1, &policy, &cumulative) :
                mesh_call(ctx, &cdf, args, 1, &policy, &cumulative);
            assert(status == MESH_OK);
            check_pgf_number(ctx, cumulative, enclosed, cdf_low[cutoff], cdf_high[cutoff], 64);
        }
    }
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    MeshValue *result = NULL, *child = NULL;
    assert(mesh_call_specialist(ctx, "S38.pgf.moments12.v1", &moments, args, 1, &policy, &result) == MESH_OK);
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    check_pgf_number(ctx, child, enclosed, mean_lo, mean_hi, 64);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    check_pgf_number(ctx, child, enclosed, var_lo, var_hi, 4096);
    mesh_value_release(result);
    const MeshRequest malformed = {"distribution.moments12", &k, 1};
    MeshValue *unchanged = source;
    assert(mesh_call_specialist(ctx, "S38.pgf.moments12.v1", &malformed, args, 1, &policy, &unchanged) == MESH_INVALID);
    k.as.u64 = SIZE_MAX;
    assert(mesh_call_specialist(ctx, "S38.pgf.cdf_prefix.v1", &cdf, args, 1, &policy, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    printf("registration_oracle S38.pgf.prefix_pmf.v1 inputs=%d domain=%d case=grouped-pmf-corner-enumeration checks=15\n", domain, domain);
    printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=%d domain=%d case=grouped-cdf-corner-enumeration checks=5\n", domain, domain);
    printf("registration_oracle S38.pgf.moments12.v1 inputs=%d domain=%d case=grouped-moments-corner-enumeration checks=2\n",
           domain, MESH_DOMAIN_Z);
}

static MeshValue *pgf_shifted(MeshContext *ctx, bool enclosed, uint64_t forced, uint64_t uncertain)
{
    const MeshBernoulliGroup exact[] = {{forced, 1, 1}, {uncertain, 1, 2}, {UINT64_MAX, 0, 1}};
    const MeshBernoulliIntervalGroup interval[] = {{forced, {1, 1}}, {uncertain, {0.25, 0.75}}, {UINT64_MAX, {0, 0}}};
    const MeshBernoulliPgfInput q = {3, exact};
    const MeshBernoulliIntervalPgfInput i = {3, interval};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1",
                             enclosed ? (const void *)&i : &q, enclosed ? sizeof i : sizeof q, &value) == MESH_OK);
    return value;
}

static MeshApiStatus pgf_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                             const MeshPolicy *policy, MeshValue *input, MeshValue **output)
{
    const MeshValue *args[] = {input};
    return pin ? mesh_call_specialist(ctx, pin, request, args, 1, policy, output) :
                 mesh_call(ctx, request, args, 1, policy, output);
}

static void check_pgf_checkpoint(MeshContext *ctx, MeshValue *value, bool enclosed, int64_t expected)
{
    if (enclosed) {
        MeshInterval result;
        assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK &&
               result.lower == (double)expected && result.upper == (double)expected);
    } else {
        int64_t result = -1;
        assert(mesh_value_get_i64(ctx, value, &result) == MESH_OK && result == expected);
    }
    mesh_value_release(value);
}

static void check_invalid_pgf_imports(void)
{
    const MeshBernoulliGroup exact[] = {{1, 1, 0}, {0, 0, 0}};
    const MeshBernoulliIntervalGroup intervals[] = {{1, {NAN, 0.5}}, {1, {0.5, NAN}}, {1, {0.75, 0.25}}};
    const MeshAttr cutoff = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest cdf = {"distribution.cdf_prefix", &cutoff, 1};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    size_t checked = 0;
    for (size_t d = 0; d < 2; ++d) {
        const bool enclosed = d != 0;
        const char *selector = enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1";
        MeshValue *retained = pgf_shifted(ctx, enclosed, 1, 1);
        const size_t count = enclosed ? sizeof intervals / sizeof *intervals : sizeof exact / sizeof *exact;
        for (size_t i = 0; i < count; ++i) {
            const MeshBernoulliGroup groups[] = {{1, 1, 2}, exact[enclosed ? 0 : i]};
            const MeshBernoulliIntervalGroup boxes[] = {{1, {0.5, 0.5}}, intervals[enclosed ? i : 0]};
            const MeshBernoulliPgfInput q = {2, groups};
            const MeshBernoulliIntervalPgfInput box = {2, boxes};
            MeshValue *unchanged = retained;
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_value_import(ctx, selector, enclosed ? (const void *)&box : &q,
                                     enclosed ? sizeof box : sizeof q, &unchanged) == MESH_INVALID);
            assert(mesh_context_diagnostic(ctx).code == MESH_INVALID && unchanged == retained);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                   after.charged_work > before.charged_work);
            ++checked;
        }
        MeshPolicy policy = mesh_policy_default();
        if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *result = NULL;
        assert(pgf_call(ctx, "S38.pgf.cdf_prefix.v1", &cdf, &policy, retained, &result) == MESH_OK);
        check_pgf_number(ctx, result, enclosed, enclosed ? 1 : 2, enclosed ? 3 : 2, 4);
        mesh_value_release(retained);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("Bernoulli PGF constructors preserved prior handles for %zu MESH_INVALID descriptors.\n", checked);
}

static void pgf_reject(MeshContext *ctx, const char *pin, const MeshRequest *request, const MeshPolicy *policy,
                       MeshValue *input, MeshValue *marker, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = marker;
    const MeshApiStatus status = pgf_call(ctx, pin, request, policy, input, &out);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s (%s)\n", pin ? pin : request->operation_id, mesh_status_string(expected),
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == expected && out == marker && mesh_context_diagnostic(ctx).code == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void check_pgf_support_checkpoints(void)
{
    MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1};
    const MeshRequest pmf = {"distribution.prefix_pmf", &k, 1};
    const uint64_t shifts[] = {3, (uint64_t)SIZE_MAX - 3};
    size_t passed = 0, max_work = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        const char *pin = mode ? NULL : "S38.pgf.cdf_prefix.v1";
        for (size_t d = 0; d < 2; ++d) {
            const bool enclosed = d != 0;
            MeshPolicy policy = mesh_policy_default();
            if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
            MeshContext *ctx = NULL, *other = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
            for (size_t i = 0; i < sizeof shifts / sizeof *shifts; ++i) {
                MeshValue *input = pgf_shifted(ctx, enclosed, shifts[i], 2);
                const uint64_t cutoffs[] = {shifts[i] - 1, shifts[i] + 1, shifts[i] + 2, (uint64_t)SIZE_MAX - 1};
                const size_t queries = sizeof cutoffs / sizeof *cutoffs - (i != 0);
                for (size_t query = 0; query < queries; ++query) {
                    k.as.u64 = cutoffs[query];
                    MeshValue *out = NULL;
                    const MeshAccounting before = mesh_context_usage(ctx);
                    const MeshApiStatus status = pgf_call(ctx, pin, &cdf, &policy, input, &out);
                    if (status != MESH_OK)
                        fprintf(stderr, "S38 checkpoint k=%" PRIu64 ": %s\n", k.as.u64, mesh_status_string(status));
                    assert(status == MESH_OK);
                    if (query == 1) {
                        /* One below the end, omit only two simultaneous successes. */
                        check_pgf_number(ctx, out, enclosed, enclosed ? 7 : 12, enclosed ? 15 : 12, 16);
                    } else {
                        const MeshAccounting after = mesh_context_usage(ctx);
                        if (query >= 2 && after.charged_work - before.charged_work > max_work)
                            max_work = after.charged_work - before.charged_work;
                        assert(after.emitted_bytes == before.emitted_bytes);
                        check_pgf_checkpoint(ctx, out, enclosed, query != 0);
                    }
                    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
                    ++passed;
                }
                k.as.u64 = SIZE_MAX;
                pgf_reject(ctx, pin, &cdf, &policy, input, input, MESH_INVALID);
                mesh_value_release(input);
            }
            /* The maximum possible success count exceeds SIZE_MAX here. The
             * cutoff includes only all three failures after the shift. */
            MeshValue *input = pgf_shifted(ctx, enclosed, (uint64_t)SIZE_MAX - 1, 3), *out = NULL;
            k.as.u64 = SIZE_MAX - 1;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &out) == MESH_OK);
            check_pgf_number(ctx, out, enclosed, enclosed ? 1 : 8, enclosed ? 27 : 8, 64);
            ++passed;
            MeshValue *foreign = pgf_shifted(other, enclosed, 3, 2);
            pgf_reject(ctx, pin, &cdf, &policy, foreign, input, MESH_INVALID);
            mesh_value_release(foreign);
            mesh_value_release(input);
            const MeshBernoulliPgfInput empty_q = {0};
            const MeshBernoulliIntervalPgfInput empty_i = {0};
            assert(mesh_value_import(ctx, enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1",
                                     enclosed ? (const void *)&empty_i : &empty_q,
                                     enclosed ? sizeof empty_i : sizeof empty_q, &input) == MESH_OK);
            k.as.u64 = 1000000;
            out = NULL;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &out) == MESH_OK);
            check_pgf_checkpoint(ctx, out, enclosed, 1);
            ++passed;
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK && mesh_context_destroy(other) == MESH_OK);

            MeshConfig config = mesh_config_default();
            config.budget.max_terms = 3;
            config.budget.output_bytes = 0;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            input = pgf_shifted(ctx, enclosed, 3, 2);
            k.as.u64 = 1000000;
            out = NULL;
            assert(pgf_call(ctx, pin, &cdf, &policy, input, &out) == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(out, &info) == MESH_OK &&
                   info.domain == (enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q));
            if (enclosed) {
                MeshInterval sentinel = {-4, -3};
                assert(mesh_value_get_interval(ctx, out, &sentinel) == MESH_BUDGET && sentinel.lower == -4 && sentinel.upper == -3);
            } else {
                int64_t sentinel = -4;
                assert(mesh_value_get_i64(ctx, out, &sentinel) == MESH_BUDGET && sentinel == -4);
            }
            mesh_value_release(out);
            assert(mesh_context_usage(ctx).emitted_bytes == 0);
            k.as.u64 = 6;
            pgf_reject(ctx, mode ? NULL : "S38.pgf.prefix_pmf.v1", &pmf, &policy, input, input, MESH_BUDGET);
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK);
            if (!mode) {
                const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
                printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=%d domain=%d case=finite-support-checkpoints checks=9\n", domain, domain);
            }
        }
    }
    printf("S38 matched %zu support checkpoint oracles, with at most %zu work units per full-support call.\n",
           passed, max_work);
}

static void check_pgf_wide_exact_prefix(void)
{
    const MeshBernoulliGroup group[] = {{2, 1, 1}, {66, 1, 2}};
    const MeshBernoulliPgfInput input = {2, group};
    const MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 3}};
    const MeshRequest queries[] = {{"distribution.cdf_prefix", &k, 1}, {"distribution.prefix_pmf", &k, 1}};
    const char *pins[] = {"S38.pgf.cdf_prefix.v1", "S38.pgf.prefix_pmf.v1"};
    const char *cdf_expected = "67/73786976294838206464";
    const char *density[] = {"0", "0", "1/73786976294838206464", "33/36893488147419103232"};
    for (size_t mode = 0; mode < 2; ++mode) {
        for (size_t operation = 0; operation < sizeof queries / sizeof *queries; ++operation) {
            const char *pin = mode ? NULL : pins[operation];
            for (size_t limit = 66; limit <= 67; ++limit) {
                MeshConfig config = mesh_config_default();
                config.budget.work_units = SIZE_MAX;
                config.budget.max_coefficient_bits = limit;
                MeshContext *ctx = NULL;
                MeshValue *source = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &input, sizeof input, &source) == MESH_OK);
                if (limit == 66) {
                    pgf_reject(ctx, pin, &queries[operation], NULL, source, source, MESH_BUDGET);
                } else {
                    MeshValue *result = NULL;
                    assert(pgf_call(ctx, pin, &queries[operation], NULL, source, &result) == MESH_OK);
                    if (!operation) {
                        canonical(ctx, result, cdf_expected);
                    } else {
                        for (size_t i = 0; i < sizeof density / sizeof *density; ++i) {
                            MeshValue *entry = process_entry(ctx, result, i, NULL);
                            canonical(ctx, entry, density[i]);
                            mesh_value_release(entry);
                        }
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(source);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
    printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=4 domain=4 case=wide-exact-cdf checks=1\n");
    printf("registration_oracle S38.pgf.prefix_pmf.v1 inputs=4 domain=4 case=wide-exact-prefix checks=4\n");
}

static void check_pgf_subnormal_interval(void)
{
    const double unit = 0x1p-1074;
    const MeshBernoulliIntervalGroup group = {2, {unit, unit}};
    const MeshBernoulliIntervalPgfInput input = {1, &group};
    MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 2}};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1}, pmf = {"distribution.prefix_pmf", &k, 1};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    /* With p=2^-1074, the exact PMF is ((1-p)^2, 2p(1-p), p^2).
     * Each value lies strictly between the indicated adjacent doubles. */
    const double lower[] = {nextafter(1, 0), unit, 0}, upper[] = {1, 2 * unit, unit};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshContext *ctx = NULL;
        MeshValue *source = NULL, *result = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &input, sizeof input, &source) == MESH_OK);
        k.as.u64 = 2;
        assert(pgf_call(ctx, mode ? NULL : "S38.pgf.prefix_pmf.v1", &pmf, &policy, source, &result) == MESH_OK);
        for (size_t i = 0; i < sizeof lower / sizeof *lower; ++i) {
            MeshValue *entry = process_entry(ctx, result, i, &policy);
            MeshInterval interval;
            assert(mesh_value_get_interval(ctx, entry, &interval) == MESH_OK);
            assert(interval.lower <= lower[i] && interval.upper >= upper[i]);
            assert(interval.upper - interval.lower <= (i ? 16 * unit : 0x1p-48));
            mesh_value_release(entry);
        }
        mesh_value_release(result);
        result = NULL;
        k.as.u64 = 0;
        assert(pgf_call(ctx, mode ? NULL : "S38.pgf.cdf_prefix.v1", &cdf, &policy, source, &result) == MESH_OK);
        MeshInterval interval;
        assert(mesh_value_get_interval(ctx, result, &interval) == MESH_OK &&
               interval.lower <= lower[0] && interval.upper >= upper[0]);
        mesh_value_release(result);
        result = NULL;
        assert(pgf_call(ctx, mode ? NULL : "S38.pgf.moments12.v1", &moments, &policy, source, &result) == MESH_OK);
        const double minimum[] = {2 * unit, unit};
        for (size_t i = 0; i < sizeof minimum / sizeof *minimum; ++i) {
            MeshValue *part = NULL;
            assert(mesh_tuple_get(ctx, result, i, &part) == MESH_OK);
            assert(mesh_value_get_interval(ctx, part, &interval) == MESH_OK &&
                   interval.lower <= minimum[i] && interval.upper >= 2 * unit && interval.upper - interval.lower <= 16 * unit);
            mesh_value_release(part);
        }
        mesh_value_release(result);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("registration_oracle S38.pgf.prefix_pmf.v1 inputs=7 domain=7 case=subnormal-prefix checks=3\n");
    printf("registration_oracle S38.pgf.cdf_prefix.v1 inputs=7 domain=7 case=subnormal-cdf checks=1\n");
    printf("registration_oracle S38.pgf.moments12.v1 inputs=7 domain=3 case=subnormal-moments checks=2\n");
}

static void check_pgf_symbolic_moments(void)
{
    const MeshBernoulliGroup exact[] = {{UINT64_MAX, 1, 1}, {2, 1, 1}, {2, 1, 2}};
    const MeshBernoulliIntervalGroup interval[] = {{UINT64_MAX, {1, 1}}, {2, {1, 1}}, {2, {0.25, 0.75}}};
    const MeshBernoulliPgfInput q = {3, exact};
    const MeshBernoulliIntervalPgfInput i = {3, interval};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    for (size_t d = 0; d < 2; ++d) {
        const bool enclosed = d != 0;
        const char *selector = enclosed ? "distribution.bernoulli_pgf@1/interval-input" : "distribution.bernoulli_pgf@1";
        MeshPolicy policy = mesh_policy_default();
        if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
        for (size_t mode = 0; mode < 2; ++mode) {
            MeshContext *ctx = NULL;
            MeshValue *source = NULL, *result = NULL, *mean = NULL, *variance = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, selector, enclosed ? (const void *)&i : &q,
                                     enclosed ? sizeof i : sizeof q, &source) == MESH_OK);
            assert(pgf_call(ctx, mode ? NULL : "S38.pgf.moments12.v1", &moments, &policy, source, &result) == MESH_OK);
            assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, result, 1, &variance) == MESH_OK);
            if (enclosed) {
                MeshInterval bounds;
                /* The mean lies strictly between 2^64 and its next binary64
                 * value, and p(1-p) for the uncertain trials peaks at p=1/2. */
                assert(mesh_value_get_interval(ctx, mean, &bounds) == MESH_OK && bounds.lower <= 0x1p64 &&
                       bounds.upper >= nextafter(0x1p64, INFINITY) && bounds.upper - bounds.lower < 0x1p17);
                assert(mesh_value_get_interval(ctx, variance, &bounds) == MESH_OK && bounds.lower <= 0.375 &&
                       bounds.upper >= 0.5 && bounds.upper - bounds.lower < 2);
            } else {
                canonical(ctx, mean, "18446744073709551618");
                canonical(ctx, variance, "1/2");
            }
            mesh_value_release(variance);
            mesh_value_release(mean);
            mesh_value_release(result);
            mesh_value_release(source);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
        const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        printf("registration_oracle S38.pgf.moments12.v1 inputs=%d domain=%d case=symbolic-shift-moments checks=2\n",
               domain, MESH_DOMAIN_Z);
    }
}

typedef struct { size_t attempted, live, fail_at; } ProcessFaultAllocator;
