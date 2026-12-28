static void check_grouped_deterministic_trials(void)
{
    const MeshBernoulliGroup groups[] = {{UINT64_MAX, 0, 17}, {5, 7, 7}, {3, 1, 2}};
    const MeshBernoulliPgfInput model = {3, groups};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &model, sizeof model, &value) == MESH_OK);
    const MeshValue *args[] = {value};
    MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64};
    const MeshRequest cdf = {"distribution.cdf_prefix", &k, 1};
    const MeshRequest pmf = {"distribution.prefix_pmf", &k, 1};
    const char *totals[] = {"0", "0", "0", "0", "0", "1/8", "1/2", "7/8", "1"};
    const char *density[] = {"0", "0", "0", "0", "0", "1/8", "3/8", "3/8", "1/8"};
    for (size_t cutoff = 0; cutoff < 9; ++cutoff) {
        MeshValue *out = NULL;
        k.as.u64 = cutoff;
        assert(mesh_call_specialist(ctx, "S38", &cdf, args, 1, NULL, &out) == MESH_OK);
        canonical(ctx, out, totals[cutoff]);
        mesh_value_release(out);
        assert(mesh_call(ctx, &pmf, args, 1, NULL, &out) == MESH_OK);
        const MeshValue *vec[] = {out};
        MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
        const MeshRequest entry = {"vector.entry", &index, 1};
        for (size_t i = 0; i <= cutoff; ++i) {
            MeshValue *item = NULL;
            index.as.u64 = i;
            assert(mesh_call(ctx, &entry, vec, 1, NULL, &item) == MESH_OK);
            canonical(ctx, item, density[i]);
            mesh_value_release(item);
        }
        mesh_value_release(out);
    }
    mesh_value_release(value);
    const MeshBernoulliGroup enormous[] = {{UINT64_MAX, 1, 1}, {UINT64_MAX, 1, 2}, {3, 1, 1}};
    const MeshBernoulliPgfInput past_prefix = {3, enormous};
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &past_prefix, sizeof past_prefix, &value) == MESH_OK);
    args[0] = value;
    k.as.u64 = 2;
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &cdf, args, 1, NULL, &out) == MESH_OK);
    canonical(ctx, out, "0");
    mesh_value_release(out);
    mesh_value_release(value);

    MeshBernoulliIntervalGroup intervals[] = {{UINT64_MAX, {0, 0}}, {2, {1, 1}}, {1, {0.25, 0.75}}};
    const MeshBernoulliIntervalPgfInput interval_model = {3, intervals};
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &interval_model, sizeof interval_model,
                             &value) == MESH_OK);
    args[0] = value;
    out = value;
    assert(mesh_call(ctx, &cdf, args, 1, NULL, &out) != MESH_OK && out == value);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "S38", &cdf, args, 1, &enclosed, &out) == MESH_OK);
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, out, &result) == MESH_OK && result.lower <= 0.25 && result.upper >= 0.75);
    mesh_value_release(out);
    k.as.u64 = 1;
    assert(mesh_call(ctx, &pmf, args, 1, &enclosed, &out) == MESH_OK);
    const MeshValue *vec[] = {out};
    const MeshAttr idx = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest entry = {"vector.entry", &idx, 1};
    MeshValue *item = NULL;
    assert(mesh_call(ctx, &entry, vec, 1, &enclosed, &item) == MESH_OK);
    assert(mesh_value_get_interval(ctx, item, &result) == MESH_OK && result.lower == 0 && result.upper == 0);
    mesh_value_release(item);
    mesh_value_release(out);
    intervals[2].probability.upper = 1.5;
    out = value;
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &interval_model, sizeof interval_model,
                             &out) == MESH_INVALID && out == value);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.max_terms = 2;
    const MeshBernoulliPgfInput deterministic = {1, enormous};
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &deterministic, sizeof deterministic, &value) == MESH_OK);
    args[0] = value;
    out = value;
    k.as.u64 = 2;
    assert(mesh_call_specialist(ctx, "S38", &pmf, args, 1, NULL, &out) == MESH_BUDGET && out == value);
    k.as.u64 = 1;
    assert(mesh_call_specialist(ctx, "S38", &pmf, args, 1, NULL, &out) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(out, &info) == MESH_OK && info.logical_axis_count == 2);
    mesh_value_release(out);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus stats_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                const MeshValue *const *inputs, size_t count, const MeshPolicy *policy, MeshValue **out)
{
    return pin ? mesh_call_specialist(ctx, pin, request, inputs, count, policy, out)
               : mesh_call(ctx, request, inputs, count, policy, out);
}

static void check_zero_weight_stats(void)
{
    int64_t rows[] = {1, 2, INT64_MAX, INT64_MIN, 3, -2, INT64_MIN, INT64_MAX};
    const uint64_t weights[] = {2, 0, 2, UINT64_MAX}, repeats[] = {3, UINT64_MAX, 3, 0};
    const MeshStatsInput left = {2, 2, rows, weights, repeats};
    const MeshStatsInput right = {2, 2, rows + 4, weights + 2, repeats + 2};
    const MeshStatsInput zero = {2, 1, rows + 2, weights + 1, repeats + 1};
    const MeshRequest summarize = {.operation_id = "stats.summarize"};
    const MeshRequest merge = {.operation_id = "stats.merge"};
    const MeshRequest moments = {.operation_id = "distribution.moments12"};
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL, *empty = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1", &right, sizeof right, &b) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1", &zero, sizeof zero, &empty) == MESH_OK);
    rows[0] = rows[4] = 0;
    const int64_t expected_mean[] = {2, 0}, expected_cov[] = {1, -2, -2, 4};
    const int64_t *expected[] = {expected_mean, expected_cov};
    const size_t bytes[] = {sizeof expected_mean, sizeof expected_cov};
    for (unsigned pinned = 0; pinned <= 1; ++pinned) {
        const MeshValue *inputs[] = {a, b};
        MeshValue *partial = NULL, *combined = NULL, *out = NULL;
        assert(stats_call(ctx, pinned ? "S39.stats.summarize.v1" : NULL, &summarize, inputs, 1, NULL, &partial) == MESH_OK);
        assert(partial == a);
        inputs[0] = partial;
        assert(stats_call(ctx, pinned ? "S39.stats.merge.v1" : NULL, &merge, inputs, 2, NULL, &combined) == MESH_OK);
        inputs[0] = combined;
        assert(stats_call(ctx, pinned ? "S39.stats.moments12.v1" : NULL, &moments, inputs, 1, NULL, &out) == MESH_OK);
        for (size_t i = 0; i < 2; ++i) {
            MeshValue *v = NULL;
            MeshBlob blob = {0};
            assert(mesh_tuple_get(ctx, out, i, &v) == MESH_OK);
            assert(mesh_value_export(ctx, v, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
            assert(blob.size == bytes[i] && !memcmp(blob.data, expected[i], bytes[i]));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(v);
        }
        mesh_value_release(out);
        mesh_value_release(combined);
        mesh_value_release(partial);
    }
    const MeshValue *inputs[] = {empty};
    MeshValue *unchanged = a;
    assert(mesh_call_specialist(ctx, "S39", &moments, inputs, 1, NULL, &unchanged) == MESH_INVALID && unchanged == a);
    mesh_value_release(empty);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S39.stats.summarize.v1 inputs=3 domain=3 case=integer-alias-identity checks=1\n");
    printf("registration_oracle S39.stats.merge.v1 inputs=3,3 domain=3 case=integer-weighted-merge checks=6\n");
    printf("registration_oracle S39.stats.moments12.v1 inputs=3 domain=3 case=integer-weighted-moments checks=6\n");
}

static void check_numeric_summary_alias_cap(void)
{
    const uint32_t one = 1, wide[] = {1, 0, 1};
    const MeshNumberInput row = {.numerator = {1, 3, wide}};
    const MeshNumberInput weight = {.numerator = {1, 1, &one}};
    const uint64_t repeats = UINT64_MAX;
    const MeshNumericStatsInput data = {MESH_DOMAIN_Q, 1, 1, &row, &weight, &repeats};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.max_coefficient_bits = 1036;
    MeshContext *ctx = NULL;
    MeshValue *summary = NULL, *alias = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "stats.weighted_summary@1/numeric-input", &data, sizeof data, &summary) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(summary, &info) == MESH_OK && info.coefficient_bits_upper == 193);
    const MeshValue *args[] = {summary};
    const MeshRequest request = {.operation_id = "stats.summarize"};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S39.stats.summarize.v1", &request, args, 1, NULL, &alias);
    if (status != MESH_OK)
        fprintf(stderr, "S39 summarize at import width cap returned %s (%s)\n", mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK && alias == summary);
    mesh_value_release(summary);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_value_describe(alias, &info) == MESH_OK && info.coefficient_bits_upper == 193);
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_markov_row_oracle(bool enclosed)
{
    const uint64_t initial[] = {2, 1, 1}, iden[] = {4, 4, 4};
    const uint64_t transition[] = {1, 1, 2, 2, 2, 0, 0, 3, 1}, tden[] = {4, 4, 4, 4, 4, 4, 4, 4, 4};
    const MeshMarkovRationalInput data = {3, initial, iden, transition, tden};
    const char *format = enclosed ? "distribution.markov@1/enclosed-input" : "distribution.markov@1";
    const uint64_t selected[] = {2, 0};
    const uint64_t rewards[] = {3, 1, 2};
    uint64_t denominators[] = {2, 4, 1}, sign[] = {1, 0, 1};
    const int64_t reward_in_quarters[] = {-6, 1, -8};
    MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 0}};
    MeshAttr reward[] = {steps, {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {rewards, 3}}},
                         {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, 3}}},
                         {"negative", MESH_ATTR_U64_LIST, {.u64_list = {sign, 3}}}};
    MeshAttr subset[] = {steps, {"indices", MESH_ATTR_U64_LIST, {.u64_list = {selected, 2}}}};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1}, expectation = {"distribution.expectation", reward, 4},
                      condition = {"distribution.condition", subset, 2};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &data, sizeof data, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;

    int64_t distribution[] = {2, 1, 1};
    uint64_t denominator = 4;
    size_t evolved_checks = 0, reward_checks = 0, conditioned_checks = 0;
    for (uint64_t n = 0; n <= 13; ++n) {
        if (n <= 3 || n == 13) {
            steps.as.u64 = reward[0].as.u64 = subset[0].as.u64 = n;
            MeshValue *state = NULL;
            const bool pinned = n % 2 == 0;
            const MeshApiStatus evolved = pinned ? mesh_call_specialist(ctx, "S37.markov.evolve.v1", &evolve, args, 1, &policy, &state) :
                                                   mesh_call(ctx, &evolve, args, 1, &policy, &state);
            assert(evolved == MESH_OK);
            for (size_t i = 0; i < 3; ++i)
                process_fraction(ctx, process_entry(ctx, state, i, &policy), enclosed, distribution[i], denominator);
            if (pinned) evolved_checks += 3;
            mesh_value_release(state);
        }

        if (n == 0 || n == 3 || n == 13) {
            MeshValue *value = NULL;
            const bool pinned = n != 13;
            const MeshApiStatus status = pinned ? mesh_call_specialist(ctx, "S37.markov.expectation.v1", &expectation, args, 1, &policy, &value) :
                                                  mesh_call(ctx, &expectation, args, 1, &policy, &value);
            if (status != MESH_OK)
                fprintf(stderr, "Markov reward after %" PRIu64 " steps: %s\n", n, mesh_status_string(status));
            assert(status == MESH_OK);
            int64_t sum = 0;
            for (size_t i = 0; i < 3; ++i) sum += distribution[i] * reward_in_quarters[i];
            process_fraction(ctx, value, enclosed, sum, denominator * 4);
            if (pinned) ++reward_checks;
        }
        if (n == 3 || n == 13) {
            MeshValue *conditional = NULL;
            assert(mesh_call_specialist(ctx, "S37.markov.condition.v1", &condition, args, 1, &policy, &conditional) == MESH_OK);
            const uint64_t mass = (uint64_t)(distribution[0] + distribution[2]);
            for (size_t i = 0; i < 3; ++i)
                process_fraction(ctx, process_entry(ctx, conditional, i, &policy), enclosed, i == 1 ? 0 : distribution[i], mass);
            conditioned_checks += 3;
            mesh_value_release(conditional);
        }

        int64_t next[3] = {0};
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = 0; j < 3; ++j)
                next[j] += distribution[i] * (int64_t)transition[3 * i + j];
        memcpy(distribution, next, sizeof next);
        denominator *= 4;
    }
    const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    printf("registration_oracle S37.markov.evolve.v1 inputs=%d domain=%d case=three-state-row-recurrence checks=%zu\n",
           domain, domain, evolved_checks);
    printf("registration_oracle S37.markov.expectation.v1 inputs=%d domain=%d case=three-state-signed-reward checks=%zu\n",
           domain, domain, reward_checks);
    printf("registration_oracle S37.markov.condition.v1 inputs=%d domain=%d case=three-state-conditional-recurrence checks=%zu\n",
           domain, domain, conditioned_checks);
    /* Refusals charge admitted work. Give the malformed cases a fresh budget. */
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &data, sizeof data, &source) == MESH_OK);
    args[0] = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *unchanged = source;
    denominators[2] = 0;
    assert(mesh_call_specialist(ctx, "S37.markov.expectation.v1", &expectation, args, 1, &policy, &unchanged) == MESH_INVALID);
    denominators[2] = 1;
    sign[2] = 2;
    assert(mesh_call_specialist(ctx, "S37.markov.expectation.v1", &expectation, args, 1, &policy, &unchanged) == MESH_INVALID);
    const uint64_t wrong_initial[] = {2, 1, 0};
    const MeshMarkovRationalInput wrong = {3, wrong_initial, iden, transition, tden};
    const MeshMarkovRationalInput too_large = {SIZE_MAX, initial, iden, transition, tden};
    assert(mesh_value_import(ctx, format, &wrong, sizeof wrong, &unchanged) == MESH_INVALID);
    assert(mesh_value_import(ctx, format, &too_large, sizeof too_large, &unchanged) == MESH_RANGE);
    assert(unchanged == source && mesh_context_usage(ctx).live_bytes == before.live_bytes &&
           mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_markov_rounding_guard(void)
{
    const int rounding = fegetround();
    if (rounding == -1)
        return;
    const uint64_t initial[] = {1, 0}, initial_den[] = {1, 1};
    const uint64_t matrix[] = {1, 1, 0, 1}, matrix_den[] = {2, 2, 1, 1};
    const MeshMarkovRationalInput input = {2, initial, initial_den, matrix, matrix_den};
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1};
    const char *pin = "S37.markov.evolve.v1";
    MeshContext *ctx = NULL;
    MeshValue *chain = NULL, *exact = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.markov@1/enclosed-input", &input, sizeof input, &chain) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.markov@1", &input, sizeof input, &exact) == MESH_OK);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *interval_args[] = {chain}, *exact_args[] = {exact};
    size_t refused = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        if (fesetround(FE_UPWARD) != 0)
            break;
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *unchanged = chain;
        const MeshApiStatus status = mode ? mesh_call(ctx, &evolve, interval_args, 1, &enclosed, &unchanged) :
                                           mesh_call_specialist(ctx, pin, &evolve, interval_args, 1, &enclosed, &unchanged);
        const MeshApiStatus diagnostic = mesh_context_diagnostic(ctx).code;
        const MeshAccounting after = mesh_context_usage(ctx);
        const int interval_rounding = fegetround();
        MeshValue *state = NULL;
        const MeshApiStatus exact_status = mode ? mesh_call(ctx, &evolve, exact_args, 1, NULL, &state) :
                                                 mesh_call_specialist(ctx, pin, &evolve, exact_args, 1, NULL, &state);
        const int exact_rounding = fegetround();
        assert(fesetround(rounding) == 0);
        assert(interval_rounding == FE_UPWARD && exact_rounding == FE_UPWARD);
        assert(status == MESH_GUARANTEE && diagnostic == status && unchanged == chain);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
               after.charged_work >= before.charged_work);
        assert(exact_status == MESH_OK);
        for (size_t i = 0; i < 2; ++i)
            process_fraction(ctx, process_entry(ctx, state, i, NULL), false, 1, 2);
        mesh_value_release(state);
        state = NULL;
        const MeshApiStatus retry = mode ? mesh_call(ctx, &evolve, interval_args, 1, &enclosed, &state) :
                                          mesh_call_specialist(ctx, pin, &evolve, interval_args, 1, &enclosed, &state);
        assert(retry == MESH_OK);
        for (size_t i = 0; i < 2; ++i)
            process_fraction(ctx, process_entry(ctx, state, i, &enclosed), true, 1, 2);
        mesh_value_release(state);
        ++refused;
    }
    mesh_value_release(exact);
    mesh_value_release(chain);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("Markov evolution passed %zu MESH_GUARANTEE rounding refusals, exact controls, and enclosed retries.\n", refused);
}

static void pgf_enumerate(const unsigned probabilities[3], unsigned density[5])
{
    memset(density, 0, 5 * sizeof *density);
    for (unsigned points = 0; points < 8; ++points) {
        unsigned mass = 1, successes = 1; /* One trial always succeeds. */
        for (unsigned trial = 0; trial < 3; ++trial) {
            const unsigned success = (points >> trial) & 1;
            successes += success;
            mass *= success ? probabilities[trial] : 4 - probabilities[trial];
        }
        density[successes] += mass;
    }
}
