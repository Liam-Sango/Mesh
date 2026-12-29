static void check_rational_ridge(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}},
                          half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
                          negative = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshNumberInput u[] = {half, third, zero, half}, v[] = {unit, half, half, unit};
    const MeshNumberInput y[] = {unit, negative};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 2, 2, u, v, y, half};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    const MeshRequest loss = {.operation_id = "optimization.loss"};
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *weights = NULL, *objective = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
    const MeshValue *input[] = {model};
    assert(mesh_call_specialist(ctx, "S50", &solve, input, 1, NULL, &weights) == MESH_OK);
    /* Dense normal equations are [145 74; 74 157] w = [60; 12]. */
    const char *expected[] = {"948/1921", "-300/1921"};
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
    const MeshRequest get = {"vector.entry", &index, 1};
    const MeshValue *weight_args[] = {weights};
    for (uint64_t i = 0; i < 2; ++i) {
        index.as.u64 = i;
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &get, weight_args, 1, NULL, &entry) == MESH_OK);
        check_rational_text(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
    const MeshValue *loss_args[] = {model, weights};
    assert(mesh_call_specialist(ctx, "S50", &loss, loss_args, 2, NULL, &objective) == MESH_OK);
    check_rational_text(ctx, objective, "3472/1921");
    mesh_value_release(objective);
    mesh_value_release(weights);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rational_woodbury(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}},
                          half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
                          negative = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshNumberInput identity[] = {unit, zero, zero, unit};
    const MeshNumberInput u[] = {half, third, zero, half}, v[] = {unit, half, half, unit};
    const MeshNumberInput c[] = {half, third, zero, unit}, forcing[] = {unit, negative};
    const MeshNumberInput observer[] = {half, third};
    const MeshWoodburyInput system = {MESH_DOMAIN_Q, 2, 2, identity, u, v, c, forcing, u, forcing};
    const MeshNumericVectorInput observation = {MESH_DOMAIN_Q, 2, NULL, observer};
    const MeshRequest solve = {.operation_id = "system.solve_updated"},
                      observe = {.operation_id = "system.observe"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 250000000;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *vector = NULL, *x = NULL, *measured = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "system.woodbury@1", &system, sizeof system, &model) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &observation, sizeof observation, &vector) == MESH_OK);
    const MeshValue *args[] = {model, vector};
    assert(mesh_call_specialist(ctx, "S28", &solve, args, 1, NULL, &x) == MESH_OK);
    /* The dense system is [12 5; 2 12] x = [8; -8]. */
    const char *expected[] = {"68/67", "-56/67"};
    const MeshValue *entry_args[] = {x};
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
    const MeshRequest get = {"vector.entry", &index, 1};
    for (uint64_t i = 0; i < 2; ++i) {
        index.as.u64 = i;
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &get, entry_args, 1, NULL, &entry) == MESH_OK);
        check_rational_text(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
    assert(mesh_call_specialist(ctx, "S28", &observe, args, 2, NULL, &measured) == MESH_OK);
    check_rational_text(ctx, measured, "46/201");
    mesh_value_release(measured);
    mesh_value_release(x);
    mesh_value_release(vector);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_ridge_coefficient_cap(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput a = {.numerator = {1, 1, &one}}, b = {.numerator = {1, 1, &two}};
    const MeshNumberInput u[] = {a, b}, v[] = {a, a};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 2, 1, u, v, u, a};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    for (size_t cap = 10; cap <= 11; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *model = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
        const MeshValue *input[] = {model};
        MeshValue *weights = model;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S50", &solve, input, 1, NULL, &weights);
        if (cap == 10) {
            assert(status == MESH_BUDGET && weights == model);
        } else {
            assert(status == MESH_OK && weights != model);
            const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 1};
            const MeshRequest get = {"vector.entry", &index, 1};
            const MeshValue *weight_args[] = {weights};
            MeshValue *entry = NULL;
            assert(mesh_call(ctx, &get, weight_args, 1, NULL, &entry) == MESH_OK);
            check_rational_text(ctx, entry, "5/11");
            mesh_value_release(entry);
            mesh_value_release(weights);
        }
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_integer_ridge_plan(void)
{
    enum { ROWS = 8, COLS = 4, RANK = 2 };
    const uint32_t one = 1, two = 2, penalty = ROWS / RANK, scale = 511;
    const uint32_t target = (COLS / RANK) * scale * scale + 1;
    MeshNumberInput u[ROWS * RANK] = {0}, v[COLS * RANK] = {0}, y[ROWS];
    for (size_t i = 0; i < ROWS; ++i) {
        u[i * RANK + i % RANK].numerator = (MeshIntegerInput){1, 1, &one};
        y[i] = (MeshNumberInput){.numerator = {i % RANK ? -1 : 1, 1, &target}};
    }
    for (size_t i = 0; i < COLS; ++i)
        v[i * RANK + i % RANK].numerator = (MeshIntegerInput){1, 1, &scale};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, ROWS, COLS, RANK, u, v, y,
                                        {.numerator = {1, 1, &penalty}}};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = 512 * 1024;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *fractional = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
    v[0].denominator = (MeshIntegerInput){1, 1, &two};
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &fractional) == MESH_OK);
    MeshValueInfo integer_info, fractional_info = {0};
    assert(mesh_value_describe(model, &integer_info) == MESH_OK && mesh_value_describe(fractional, &fractional_info) == MESH_OK);
    assert(integer_info.coefficient_bits_upper == fractional_info.coefficient_bits_upper);
    assert(integer_info.stored_bytes == fractional_info.stored_bytes);
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    const MeshValue *args[] = {model};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId input, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    assert(mesh_graph_add(graph, &solve, &input, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshValue *weights = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &weights, 1) == MESH_OK);
    const int64_t expected[] = {511, -511, 511, -511};
    MeshBlob entries = {0};
    assert(mesh_value_export(ctx, weights, "array/row-major-i64", NULL, 0, &entries) == MESH_OK);
    assert(entries.size == sizeof expected && !memcmp(entries.data, expected, sizeof expected));
    mesh_blob_release(ctx, &entries);
    const MeshValue *changed[] = {fractional};
    MeshValue *unchanged = weights;
    assert(mesh_plan_run(ctx, plan, changed, 1, &unchanged, 1) == MESH_STALE_PLAN && unchanged == weights);
    mesh_value_release(weights);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(fractional);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *system_vector_entry(MeshContext *ctx, const MeshValue *vector, uint64_t index,
                                      const MeshPolicy *policy)
{
    const MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest request = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {vector};
    MeshValue *entry = NULL;
    assert(mesh_call(ctx, &request, args, 1, policy, &entry) == MESH_OK);
    return entry;
}

static void check_wide_woodbury_boundaries(void)
{
    const uint32_t one = 1, two = 2, three = 3, limbs[] = {1, 0, 1}, doubled[] = {2, 0, 2};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput base_x = {.numerator = {1, 3, limbs}}, force = {.numerator = {1, 3, doubled}};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput a0[] = {zero, twice, unit, zero}, u[] = {twice, zero}, v[] = {half, half};
    const MeshNumberInput w[] = {zero, unit}, x0[] = {unit, base_x}, f[] = {force, unit};
    const MeshNumberInput obs[] = {{.numerator = {-1, 1, &one}},
                                   {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}}};
    const MeshWoodburyInput system = {MESH_DOMAIN_Q, 2, 1, a0, u, v, &twice, f, w, x0};
    const MeshNumericVectorInput observer = {MESH_DOMAIN_Q, 2, NULL, obs};
    const MeshRequest solve = {.operation_id = "system.solve_updated"}, observe = {.operation_id = "system.observe"};
    const size_t caps[] = {464, 465, 469, 470};
    for (size_t i = 0; i < sizeof caps / sizeof *caps; ++i) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = caps[i];
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *model = NULL, *vector = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "system.woodbury@1", &system, sizeof system, &model) == MESH_OK);
        assert(mesh_value_import(ctx, "vector.number@1", &observer, sizeof observer, &vector) == MESH_OK);
        const MeshValue *args[] = {model, vector};
        MeshValue *solution = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &solve, args, 1, NULL, &solution) :
            mesh_call_specialist(ctx, "S28.solve.v1", &solve, args, 1, NULL, &solution);
        if (i == 0) {
            assert(status == MESH_BUDGET && solution == model);
        } else {
            assert(status == MESH_OK && solution != model);
            /* The dense updated matrix has rows [2,4], [1,0] and RHS [2T,1],
             * where T=2^64+1. Its solution is [1, 2^63]. */
            const char *expected[] = {"1", "9223372036854775808"};
            for (size_t j = 0; j < 2; ++j) {
                MeshValue *entry = system_vector_entry(ctx, solution, j, NULL);
                check_rational_text(ctx, entry, expected[j]);
                mesh_value_release(entry);
            }
            mesh_value_release(solution);
        }
        const size_t emitted = mesh_context_usage(ctx).emitted_bytes;
        MeshValue *measurement = model;
        const MeshApiStatus observed = i == 3 ? mesh_call(ctx, &observe, args, 2, NULL, &measurement) :
            mesh_call_specialist(ctx, "S28.observe.v1", &observe, args, 2, NULL, &measurement);
        if (i < 3) {
            if (observed != MESH_BUDGET)
                fprintf(stderr, "Woodbury observation at %zu bits returned %s (%s)\n",
                        caps[i], mesh_status_string(observed), mesh_context_diagnostic(ctx).message);
            assert(observed == MESH_BUDGET && measurement == model);
            assert(mesh_context_usage(ctx).emitted_bytes == emitted);
        } else {
            assert(observed == MESH_OK && measurement != model);
            check_rational_text(ctx, measurement, "9223372036854775805/3");
            mesh_value_release(measurement);
            MeshWoodburyInput malformed = system;
            malformed.dimension = SIZE_MAX;
            MeshValue *unchanged = model;
            assert(mesh_value_import(ctx, "system.woodbury@1", &malformed, sizeof malformed, &unchanged) == MESH_BUDGET);
            malformed = system;
            malformed.x0 = f;
            assert(mesh_value_import(ctx, "system.woodbury@1", &malformed, sizeof malformed, &unchanged) == MESH_GUARANTEE);
            malformed = system;
            malformed.w = u;
            assert(mesh_value_import(ctx, "system.woodbury@1/enclosed-input", &malformed, sizeof malformed,
                                     &unchanged) == MESH_GUARANTEE);
            assert(unchanged == model);
            const uint64_t shifted[] = {1, 2};
            const MeshNumericVectorInput misaligned = {MESH_DOMAIN_Q, 2, shifted, obs};
            MeshValue *bad_vector = NULL;
            assert(mesh_value_import(ctx, "vector.number@1", &misaligned, sizeof misaligned, &bad_vector) == MESH_OK);
            const MeshValue *bad_args[] = {model, bad_vector};
            assert(mesh_call_specialist(ctx, "S28.observe.v1", &observe, bad_args, 2, NULL, &unchanged) == MESH_INVALID);
            assert(unchanged == model);
            mesh_value_release(bad_vector);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(vector);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_wide_ridge_boundaries(void)
{
    const uint32_t one = 1, two = 2, three = 3, limbs[] = {1, 0, 1}, doubled[] = {2, 0, 2};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput u[] = {unit, twice}, v[] = {unit, {.numerator = {-1, 1, &one}}, twice};
    const MeshNumberInput y[] = {{.numerator = {1, 3, limbs}, .denominator = {1, 1, &three}},
                                 {.numerator = {1, 3, doubled}, .denominator = {1, 1, &three}}};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 3, 1, u, v, y, unit};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"}, loss = {.operation_id = "optimization.loss"};
    const size_t caps[] = {926, 927, 1404, 1405};
    for (size_t i = 0; i < sizeof caps / sizeof *caps; ++i) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = caps[i];
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *model = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
        const MeshValue *args[] = {model};
        MeshValue *weights = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &solve, args, 1, NULL, &weights) :
            mesh_call_specialist(ctx, "S50.ridge.v1", &solve, args, 1, NULL, &weights);
        if (i == 0) {
            assert(status == MESH_BUDGET && weights == model);
        } else {
            assert(status == MESH_OK && weights != model);
            /* With y=T U/3, the dense normal equations give w=5T V/93.
             * The minimum loss is 5T^2/279. T=2^64+1. */
            const char *expected[] = {"92233720368547758085/93", "-92233720368547758085/93", "184467440737095516170/93"};
            for (size_t j = 0; j < 3; ++j) {
                MeshValue *entry = system_vector_entry(ctx, weights, j, NULL);
                check_rational_text(ctx, entry, expected[j]);
                mesh_value_release(entry);
            }
            const MeshValue *loss_args[] = {model, weights};
            MeshValue *objective = model;
            const MeshApiStatus evaluated = mesh_call_specialist(ctx, "S50.loss.v1", &loss, loss_args, 2, NULL, &objective);
            if (i < 3) {
                assert(evaluated == MESH_BUDGET && objective == model);
            } else {
                assert(evaluated == MESH_OK && objective != model);
                check_rational_text(ctx, objective, "1701411834604692317501340477895936573445/279");
                puts("registration_oracle S50.loss.v1 inputs=4,4 domain=4 case=multilimb-dense-ridge-loss checks=1");
                mesh_value_release(objective);
                MeshRidgeDesignInput malformed = design;
                malformed.columns = SIZE_MAX;
                MeshValue *unchanged = model;
                assert(mesh_value_import(ctx, "linear.design_low_rank@1", &malformed, sizeof malformed,
                                         &unchanged) == MESH_BUDGET);
                const uint64_t shifted[] = {1, 2, 3};
                const MeshNumericVectorInput wrong_label = {MESH_DOMAIN_Q, 3, shifted, v};
                const MeshNumericVectorInput wrong_size = {MESH_DOMAIN_Q, 2, NULL, u};
                const MeshNumericVectorInput invalid[] = {wrong_label, wrong_size};
                for (size_t j = 0; j < sizeof invalid / sizeof *invalid; ++j) {
                    MeshValue *vector = NULL;
                    assert(mesh_value_import(ctx, "vector.number@1", &invalid[j], sizeof invalid[j], &vector) == MESH_OK);
                    const MeshValue *wrong[] = {model, vector};
                    assert(mesh_call_specialist(ctx, "S50.loss.v1", &loss, wrong, 2, NULL, &unchanged) == MESH_INVALID);
                    assert(unchanged == model);
                    mesh_value_release(vector);
                }
            }
            mesh_value_release(weights);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_enclosed_correction_guards(void)
{
    const uint32_t one = 1, almost_53[] = {UINT32_MAX, (UINT32_C(1) << 21) - 1},
                   almost_54[] = {UINT32_MAX, (UINT32_C(1) << 22) - 1},
                   power_53[] = {0, UINT32_C(1) << 21}, power_54[] = {0, UINT32_C(1) << 22};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput corrections[] = {
        {.numerator = {-1, 2, almost_53}, .denominator = {1, 2, power_53}},
        {.numerator = {-1, 2, almost_54}, .denominator = {1, 2, power_54}},
    };
    const MeshNumberInput enclosed_unit = {.interval = {1, 1}};
    const MeshNumericVectorInput observer = {MESH_DOMAIN_INTERVAL, 1, NULL, &enclosed_unit};
    const MeshRequest solve = {.operation_id = "system.solve_updated"}, observe = {.operation_id = "system.observe"};
    MeshContext *ctx = NULL;
    MeshValue *vector = NULL;
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &observer, sizeof observer, &vector) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        const MeshWoodburyInput system = {MESH_DOMAIN_Q, 1, 1, &unit, &unit, &unit, &corrections[i], &unit, &unit, &unit};
        MeshValue *model = NULL;
        assert(mesh_value_import(ctx, "system.woodbury@1/enclosed-input", &system, sizeof system, &model) == MESH_OK);
        const MeshValue *args[] = {model, vector};
        MeshValue *solution = model, *measurement = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus solved = mesh_call_specialist(ctx, "S28.solve.v1", &solve, args, 1, &enclosed, &solution);
        const MeshApiStatus observed = mesh_call_specialist(ctx, "S28.observe.interval.v1", &observe, args, 2,
                                                           &enclosed, &measurement);
        /* The exact pivot is 2^-53 or 2^-54. The latter input enclosure
         * reaches -1, leaving zero in the interval correction pivot. */
        if (i) {
            assert(solved == MESH_GUARANTEE && solution == model);
            assert(observed == MESH_GUARANTEE && measurement == model);
            assert(mesh_call(ctx, &solve, args, 1, &enclosed, &solution) == MESH_GUARANTEE && solution == model);
            assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
        } else {
            assert(solved == MESH_OK && observed == MESH_OK);
            MeshValue *entry = system_vector_entry(ctx, solution, 0, &enclosed);
            const MeshValue *results[] = {entry, measurement};
            for (size_t j = 0; j < 2; ++j) {
                MeshInterval interval;
                assert(mesh_value_get_interval(ctx, results[j], &interval) == MESH_OK);
                assert(interval.lower <= 0x1p53 && interval.upper >= 0x1p53);
                assert(isfinite(interval.lower) && isfinite(interval.upper) && interval.upper - interval.lower < 128);
            }
            mesh_value_release(entry);
            mesh_value_release(measurement);
            mesh_value_release(solution);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(model);
    }
    mesh_value_release(vector);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_enclosed_ridge_guards(void)
{
    const MeshNumberInput unit = {.interval = {1, 1}}, half = {.interval = {0.5, 0.5}};
    const MeshNumberInput factors[] = {unit, unit};
    const MeshNumericVectorInput fixed_weight = {MESH_DOMAIN_INTERVAL, 1, NULL, &half};
    MeshRidgeDesignInput design = {MESH_DOMAIN_INTERVAL, 1, 1, 2, factors, factors, &unit, {.interval = {0.25, 0.25}}};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"}, loss = {.operation_id = "optimization.loss"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *fixed = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &fixed_weight, sizeof fixed_weight, &fixed) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        if (i) design.lambda.interval = (MeshInterval){0x1p-54, 0x1p-53};
        MeshValue *model = NULL;
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
        const MeshValue *args[] = {model};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *weights = model, *objective = model;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S50.ridge.v1", &solve, args, 1, &enclosed, &weights);
        const MeshValue *loss_args[] = {model, i ? fixed : weights};
        MeshInterval interval;
        if (i) {
            /* The reduced matrix is [[2+lambda,2],[2,2+lambda]].
             * Its second pivot cannot be separated from zero at this width. */
            assert(status == MESH_GUARANTEE && weights == model);
            assert(mesh_call(ctx, &solve, args, 1, &enclosed, &weights) == MESH_GUARANTEE && weights == model);
            assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
            assert(mesh_call_specialist(ctx, "S50.loss.interval.v1", &loss, loss_args, 2, &enclosed, &objective) ==
                   MESH_OK);
            assert(mesh_value_get_interval(ctx, objective, &interval) == MESH_OK);
            assert(interval.lower <= 0x1p-56 && interval.upper >= 0x1p-55);
            assert(interval.upper - interval.lower < 0x1p-54);
            puts("registration_oracle S50.loss.interval.v1 inputs=7,7 domain=7 case=dyadic-ridge-loss-corners checks=2");
        } else {
            /* The dense design is [2] and y=[1]. Its minimizer is 8/17. */
            assert(status == MESH_OK);
            MeshValue *entry = system_vector_entry(ctx, weights, 0, &enclosed);
            assert(mesh_value_get_interval(ctx, entry, &interval) == MESH_OK);
            assert(fma(interval.lower, 17, -8) <= 0 && fma(interval.upper, 17, -8) >= 0);
            assert(interval.upper - interval.lower < 1e-9);
            puts("registration_oracle S50.ridge.v1 inputs=7 domain=7 case=enclosed-dense-ridge-minimum checks=1");
            mesh_value_release(entry);
            assert(mesh_call(ctx, &loss, loss_args, 2, &enclosed, &objective) == MESH_OK);
            assert(mesh_value_get_interval(ctx, objective, &interval) == MESH_OK);
            assert(interval.lower <= 1.0 / 17 && interval.upper >= 1.0 / 17 && interval.upper - interval.lower < 1e-9);
            mesh_value_release(weights);
        }
        mesh_value_release(objective);
        design.lambda.interval.lower = 0;
        MeshValue *unchanged = model;
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &unchanged) == MESH_GUARANTEE);
        assert(unchanged == model && mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(model);
    }
    mesh_value_release(fixed);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
