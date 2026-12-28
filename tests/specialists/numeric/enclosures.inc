static MeshValue *numeric_value(MeshContext *ctx, const char *format, const void *input, size_t size)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, size, &value) == MESH_OK);
    return value;
}

static MeshValue *numeric_call(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                               const MeshValue *const *operands, size_t count, const MeshPolicy *policy)
{
    MeshValue *value = NULL;
    const MeshApiStatus status = implementation
        ? mesh_call_specialist(ctx, implementation, request, operands, count, policy, &value)
        : mesh_call(ctx, request, operands, count, policy, &value);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s), work=%zu\n", implementation ? implementation : request->operation_id,
                mesh_status_string(status),
                mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    assert(status == MESH_OK);
    return value;
}

static void numeric_rejected(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                             const MeshValue *const *operands, size_t count, const MeshPolicy *policy,
                             MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *value = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = implementation
        ? mesh_call_specialist(ctx, implementation, request, operands, count, policy, &value)
        : mesh_call(ctx, request, operands, count, policy, &value);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation ? implementation : request->operation_id,
                mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected && value == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void numeric_bad_import(MeshContext *ctx, const char *format, const void *input, size_t size,
                               MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *value = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &value);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", format, mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && value == sentinel);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
}

static void matrix_number_inputs(MeshDomain domain, const int *integers, size_t count,
                                  uint32_t *magnitude, MeshNumberInput *out)
{
    for (size_t i = 0; i < count; ++i) {
        const int value = integers[i];
        out[i] = (MeshNumberInput){0};
        if (domain == MESH_DOMAIN_INTERVAL) {
            out[i].interval = (MeshInterval){(double)value, (double)value};
        } else if (value) {
            magnitude[i] = (unsigned)(value < 0 ? -value : value);
            out[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, magnitude + i};
        }
    }
}

static void check_system_enclosure(MeshContext *ctx, const MeshValue *result, double low, double high)
{
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, result, &bounds) == MESH_OK);
    assert(isfinite(bounds.lower) && isfinite(bounds.upper) && bounds.lower <= low && bounds.upper >= high);
}

static void check_rank_three_woodbury(void)
{
    enum { DIMENSION = 4, RANK = 3 };
    const int base[] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const int update[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    const int observation_update[] = {-1, 0, 4, 2, -1, 1, 0, -3, 0, -1, 2, 1};
    const int coefficient[] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const int forcing[] = {-4, -5, 12, 2}, observer[] = {-2, 3, -1, 4};
    const int dense_updated[] = {0, 2, 0, -1, 0, 0, -3, 2, 4, 1, 1, 1, 0, 0, 0, 1};
    const int64_t solution[] = {2, -1, 3, 2};
    /* The leading three-by-three block needs row swaps in the first and
     * second elimination columns. Check the proposed answer against A*x=f. */
    int64_t dot = 0;
    for (size_t i = 0; i < DIMENSION; ++i) {
        int64_t check = 0;
        for (size_t j = 0; j < DIMENSION; ++j)
            check += dense_updated[i * DIMENSION + j] * solution[j];
        assert(check == forcing[i]);
        dot += observer[i] * solution[i];
    }
    assert(dot == -2);

    MeshNumberInput a0[16], u[12], v[12], c[9], f[4], z[4];
    uint32_t ma[16], mu[12], mv[12], mc[9], mf[4], mz[4];
    matrix_number_inputs(MESH_DOMAIN_Q, base, 16, ma, a0);
    matrix_number_inputs(MESH_DOMAIN_Q, update, 12, mu, u);
    matrix_number_inputs(MESH_DOMAIN_Q, observation_update, 12, mv, v);
    matrix_number_inputs(MESH_DOMAIN_Q, coefficient, 9, mc, c);
    matrix_number_inputs(MESH_DOMAIN_Q, forcing, 4, mf, f);
    const MeshWoodburyInput model = {MESH_DOMAIN_Q, DIMENSION, RANK, a0, u, v, c, f, u, f};
    const MeshRequest solve = {.operation_id = "system.solve_updated"}, observe = {.operation_id = "system.observe"};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        const char *format = enclosed ? "system.woodbury@1/enclosed-input" : "system.woodbury@1";
        const char *observe_pin = enclosed ? "S28.observe.interval.v1" : "S28.observe.v1";
        matrix_number_inputs(domain, observer, 4, mz, z);
        if (enclosed)
            z[1].interval.upper += 0.5;
        const MeshNumericVectorInput observing = {domain, DIMENSION, NULL, z};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        if (enclosed)
            config.budget.max_coefficient_bits = 64;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *system = numeric_value(ctx, format, &model, sizeof model);
        MeshValue *observe_vector = numeric_value(ctx, "vector.number@1", &observing, sizeof observing);
        const MeshValue *args[] = {system, observe_vector};
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *weights = numeric_call(ctx, "S28.solve.v1", &solve, args, 1, &policy);
        for (size_t i = 0; i < DIMENSION; ++i) {
            MeshValue *entry = system_vector_entry(ctx, weights, i, &policy);
            if (enclosed)
                check_system_enclosure(ctx, entry, (double)solution[i], (double)solution[i]);
            else {
                int64_t got;
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == solution[i]);
            }
            mesh_value_release(entry);
        }
        MeshValue *result = numeric_call(ctx, observe_pin, &observe, args, 2, &policy);
        if (enclosed)
            check_system_enclosure(ctx, result, -2.5, -2.0);
        else
            check_rational_text(ctx, result, "-2");
        printf("registration_oracle %s inputs=%d,%d domain=%d case=dense-woodbury-observation checks=%d\n",
               observe_pin, (int)domain, (int)domain, (int)domain, enclosed ? 2 : 1);
        printf("registration_oracle S28.solve.v1 inputs=%d domain=%d case=dense-woodbury-solution checks=%d\n",
               (int)domain, (int)domain, DIMENSION);
        mesh_value_release(result);
        if (!enclosed) {
            MeshGraph *graph = NULL;
            MeshPlan *plan = NULL;
            MeshNodeId slot, output;
            assert(mesh_graph_create(ctx, &graph) == MESH_OK);
            assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
            assert(mesh_graph_add(graph, &solve, &slot, 1, &output) == MESH_OK);
            assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
            assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
            mesh_graph_release(graph);
            const uint32_t one = 1, two = 2;
            const MeshNumberInput original = v[0];
            v[0] = (MeshNumberInput){.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
            MeshValue *fractional = numeric_value(ctx, format, &model, sizeof model);
            v[0] = original;
            MeshValueInfo whole_info, fractional_info;
            assert(mesh_value_describe(system, &whole_info) == MESH_OK);
            assert(mesh_value_describe(fractional, &fractional_info) == MESH_OK);
            assert(whole_info.stored_bytes == fractional_info.stored_bytes);
            assert(whole_info.coefficient_bits_upper == fractional_info.coefficient_bits_upper);
            const MeshValue *replacement[] = {fractional};
            MeshValue *untouched = weights;
            assert(mesh_plan_run(ctx, plan, replacement, 1, &untouched, 1) == MESH_STALE_PLAN);
            assert(untouched == weights);
            MeshValue *replayed = NULL;
            assert(mesh_plan_run(ctx, plan, args, 1, &replayed, 1) == MESH_OK);
            for (size_t i = 0; i < DIMENSION; ++i) {
                MeshValue *entry = system_vector_entry(ctx, replayed, i, &policy);
                int64_t got;
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == solution[i]);
                mesh_value_release(entry);
            }
            mesh_value_release(replayed);
            mesh_value_release(fractional);
            mesh_plan_release(plan);
        }
        mesh_value_release(weights);
        mesh_value_release(observe_vector);
        mesh_value_release(system);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_rank_three_ridge_plan(void)
{
    enum { ROWS = 4, COLS = 3, RANK = 3 };
    const int left[] = {1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1};
    const int right[] = {1, 0, 0, 1, 1, 0, -1, 1, 1};
    const int target[] = {-12, 7, 10, 0};
    const int dense[] = {1, 2, 0, 0, 1, 2, 1, 1, 0, 1, 2, 1};
    const int64_t expected[] = {1, -2, 3};
    const int64_t endpoint[] = {392, -735, 1136};
    const int64_t endpoint_denominator = 386;
    const int penalty = 2;
    /* Verify both proposed answers against the dense regularized normal
     * equations. At the second endpoint the first target is -23/2. */
    for (size_t corner = 0; corner < 2; ++corner) {
        const int64_t *weights = corner ? endpoint : expected;
        const int64_t divisor = corner ? endpoint_denominator : 1;
        int64_t loss = 0, gradient[COLS];
        for (size_t j = 0; j < COLS; ++j) {
            gradient[j] = penalty * weights[j];
            loss += penalty * weights[j] * weights[j];
        }
        for (size_t i = 0; i < ROWS; ++i) {
            const int *row = dense + i * COLS;
            int64_t residual = -(int64_t)target[i] * divisor;
            if (corner && !i)
                residual -= divisor / 2;
            for (size_t j = 0; j < COLS; ++j)
                residual += row[j] * weights[j];
            loss += residual * residual;
            for (size_t j = 0; j < COLS; ++j)
                gradient[j] += row[j] * residual;
        }
        for (size_t j = 0; j < COLS; ++j)
            assert(gradient[j] == 0);
        if (corner)
            assert(loss * 772 == INT64_C(177673) * divisor * divisor);
        else
            assert(loss == 239);
    }

    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"}, loss = {.operation_id = "optimization.loss"};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        MeshNumberInput u[ROWS * RANK], v[COLS * RANK], y[ROWS], lambda;
        uint32_t mu[ROWS * RANK], mv[COLS * RANK], my[ROWS], ml;
        matrix_number_inputs(domain, left, ROWS * RANK, mu, u);
        matrix_number_inputs(domain, right, COLS * RANK, mv, v);
        matrix_number_inputs(domain, target, ROWS, my, y);
        matrix_number_inputs(domain, &penalty, 1, &ml, &lambda);
        if (enclosed)
            y[0].interval.upper = -11.5;
        const MeshRidgeDesignInput input = {domain, ROWS, COLS, RANK, u, v, y, lambda};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        if (enclosed)
            config.budget.max_coefficient_bits = 64;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *model = numeric_value(ctx, "linear.design_low_rank@1", &input, sizeof input);
        MeshGraph *graph = NULL;
        MeshNodeId slot, outputs[2];
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
        assert(mesh_graph_add(graph, &solve, &slot, 1, &outputs[0]) == MESH_OK);
        const MeshNodeId loss_args[] = {slot, outputs[0]};
        assert(mesh_graph_add(graph, &loss, loss_args, 2, &outputs[1]) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
        const MeshValue *args[] = {model};
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
        mesh_graph_release(graph);
        MeshValue *results[2] = {0};
        assert(mesh_plan_run(ctx, plan, args, 1, results, 2) == MESH_OK);
        for (size_t j = 0; j < COLS; ++j) {
            MeshValue *entry = system_vector_entry(ctx, results[0], j, &policy);
            if (enclosed) {
                const double a = (double)expected[j], b = (double)endpoint[j] / endpoint_denominator;
                check_system_enclosure(ctx, entry, a < b ? a : b, a > b ? a : b);
            } else {
                int64_t got;
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == expected[j]);
            }
            mesh_value_release(entry);
        }
        if (enclosed)
            check_system_enclosure(ctx, results[1], 177673.0 / 772, 239);
        else
            check_rational_text(ctx, results[1], "239");
        mesh_value_release(results[1]);
        mesh_value_release(results[0]);
        mesh_plan_release(plan);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}
