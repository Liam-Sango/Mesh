static void check_markov_u64_steps(void)
{
    const uint64_t initial[] = {2, 3, 0}, initial_den[] = {4, 6, 1};
    const uint64_t transitions[] = {0, UINT64_MAX, 0, 0, 0, 19, 7, 0, 0};
    const uint64_t transition_den[] = {1, UINT64_MAX, 1, 1, 1, 19, 7, 1, 1};
    const MeshMarkovRationalInput model = {3, initial, initial_den, transitions, transition_den};
    MeshContext *ctx = NULL;
    MeshValue *process = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "distribution.markov@1", &model, sizeof model, &process) == MESH_OK);
    const MeshValue *inputs[] = {process};
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX - 1};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1};
    /* The transition is a three-cycle and UINT64_MAX-1 is two modulo three. */
    const char *expected[] = {"1/2", "0", "1/2"};
    for (unsigned pinned = 0; pinned < 2; ++pinned) {
        MeshValue *state = NULL;
        const MeshApiStatus s = pinned ? mesh_call_specialist(ctx, "S37.markov.evolve.v1", &evolve, inputs, 1, NULL, &state)
                                       : mesh_call(ctx, &evolve, inputs, 1, NULL, &state);
        assert(s == MESH_OK);
        const MeshValue *vector[] = {state};
        MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
        const MeshRequest entry = {"vector.entry", &index, 1};
        for (size_t i = 0; i < 3; ++i) {
            MeshValue *scalar = NULL;
            index.as.u64 = i;
            assert(mesh_call(ctx, &entry, vector, 1, NULL, &scalar) == MESH_OK);
            canonical(ctx, scalar, expected[i]);
            mesh_value_release(scalar);
        }
        mesh_value_release(state);
    }
    mesh_value_release(process);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    printf("registration_oracle S37.markov.evolve.v1 inputs=4 domain=4 case=uint64-step-cycle checks=3\n");
}

static void check_markov_wide_reward(void)
{
    const uint64_t one = 1, numerator = UINT64_MAX, denominator = UINT64_MAX - 2;
    const MeshMarkovRationalInput data = {1, &one, &one, &one, &one};
    const MeshAttr attributes[] = {
        {"steps", MESH_ATTR_U64, {.u64 = 0}},
        {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {&numerator, 1}}},
        {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {&denominator, 1}}},
        {"negative", MESH_ATTR_U64_LIST, {.u64_list = {&one, 1}}},
    };
    const MeshRequest reward = {"distribution.expectation", attributes, 4};
    for (unsigned enclosed = 0; enclosed < 2; ++enclosed) {
        MeshContext *ctx = NULL;
        MeshValue *chain = NULL, *value = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        const char *format = enclosed ? "distribution.markov@1/enclosed-input" : "distribution.markov@1";
        assert(mesh_value_import(ctx, format, &data, sizeof data, &chain) == MESH_OK);
        const MeshValue *args[] = {chain};
        MeshPolicy policy = mesh_policy_default();
        policy.precision = enclosed ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        assert(mesh_call_specialist(ctx, "S37.markov.expectation.v1", &reward, args, 1, &policy, &value) == MESH_OK);
        if (enclosed) {
            MeshInterval result;
            assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
            /* The reward lies strictly between these adjacent binary64 values. */
            assert(result.lower <= nextafter(-1, -INFINITY) && result.upper >= -1);
            assert(result.lower > -1.000000000001 && result.upper < -0.999999999999);
        } else {
            canonical(ctx, value, "-18446744073709551615/18446744073709551613");
        }
        mesh_value_release(value);
        mesh_value_release(chain);
        assert(mesh_context_destroy(ctx) == MESH_OK);
        const int domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        printf("registration_oracle S37.markov.expectation.v1 inputs=%d domain=%d case=full-width-signed-reward checks=1\n",
               domain, domain);
    }
}

static void check_markov_denominator_cap(void)
{
    const uint64_t d[] = {UINT64_C(4294967291), UINT64_C(4294967279), UINT64_C(4294967231)};
    const uint64_t initial[] = {1, 0, 0}, one[] = {1, 1, 1};
    const uint64_t transitions[] = {1, d[0] - 1, 0, 1, d[1] - 1, 0, 1, d[2] - 1, 0};
    const uint64_t denominators[] = {d[0], d[0], 1, d[1], d[1], 1, d[2], d[2], 1};
    const MeshMarkovRationalInput model = {3, initial, one, transitions, denominators};
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1};
    /* The first two denominators fit in u64 together. The third row adds
     * both of its nonzero entry denominators to the logarithmic fallback. */
    for (size_t cap = 128; cap <= 129; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *process = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "distribution.markov@1", &model, sizeof model, &process) == MESH_OK);
        const MeshValue *inputs[] = {process};
        MeshValue *state = process;
        const MeshApiStatus s = mesh_call_specialist(ctx, "S37.markov.evolve.v1", &evolve, inputs, 1, NULL, &state);
        if (cap == 128) {
            assert(s == MESH_BUDGET && state == process);
        } else {
            assert(s == MESH_OK);
            const MeshValue *vector[] = {state};
            MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
            const MeshRequest entry = {"vector.entry", &index, 1};
            const char *expected[] = {"1/4294967291", "4294967290/4294967291", "0"};
            for (size_t i = 0; i < 3; ++i) {
                MeshValue *scalar = NULL;
                index.as.u64 = i;
                assert(mesh_call(ctx, &entry, vector, 1, NULL, &scalar) == MESH_OK);
                canonical(ctx, scalar, expected[i]);
                mesh_value_release(scalar);
            }
            mesh_value_release(state);
        }
        mesh_value_release(process);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("registration_oracle S37.markov.evolve.v1 inputs=4 domain=4 case=wide-denominator-admission checks=3\n");
}
