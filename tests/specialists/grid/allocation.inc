static size_t check_stencil_allocation_failures(void)
{
    size_t allocations = 0;
    const uint32_t magnitude[] = {1, 0, 1};
    const int64_t offsets[] = {-1, 1};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        const MeshNumberInput spacing = enclosed ? (MeshNumberInput){.interval = {0.5, 1}}
                                                : (MeshNumberInput){.numerator = {1, 1, &one}};
        const MeshNumberInput weights[] = {
            enclosed ? (MeshNumberInput){.interval = {-1, -0.75}}
                     : (MeshNumberInput){.numerator = {-1, 3, magnitude}, .denominator = {1, 1, &three}},
            enclosed ? (MeshNumberInput){.interval = {0.125, 0.5}} : (MeshNumberInput){.numerator = {1, 1, &one}},
        };
        const MeshGridKernelAxis axes[] = {{91, 2, 1, offsets, weights, spacing}, {17, 3, 1, offsets + 1, weights + 1, spacing}};
        for (size_t periodic = 0; periodic < 2; ++periodic) {
            BridgeAllocator allocator = {0};
            MeshContext *ctx = bridge_context(&allocator);
            const MeshGridKernelInput spec = {domain, periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO, 2, axes};
            MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
            allocations += sweep_bridge_import(ctx, &allocator, "linear.grid_stencil@1", &spec, sizeof spec, grid);
            MeshPolicy policy = mesh_policy_default();
            if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
            const MeshRequest convert = {.operation_id = "linear.to_kronecker"};
            MeshValue *kron = NULL;
            allocations += sweep_bridge_call(ctx, &allocator, "B11.grid.kronecker.v1", &convert, grid, &policy, &kron);
            MeshValueInfo info;
            assert(mesh_value_describe(kron, &info) == MESH_OK && info.domain == domain && info.rank_upper == 2);
            assert(info.coefficient_bits_upper >= (enclosed ? 64u : 65u));
            mesh_value_release(kron);
            mesh_value_release(grid);
            assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
        }
    }
    return allocations;
}

enum { FIELD_FACTORS = 10, FIELD_POINTS = 6, FIELD_OBSERVATIONS = 10 };
static const MeshNumberInput interval_field[] = {
    {.interval = {-1,-0.5}}, {.interval = {2,2.5}}, {.interval = {0.5,1}}, {.interval = {1,2}}, {.interval = {-2,-1}},
    {.interval = {1.5,2}}, {.interval = {0,0.5}}, {.interval = {0,0.5}}, {.interval = {-1,-0.5}}, {.interval = {1,2}},
};

static MeshValue *interval_component(MeshContext *ctx, bool tensor, size_t rank)
{
    if (!tensor) {
        const MeshCpInput schema = {MESH_DOMAIN_INTERVAL, grid_ids, grid_dims, 2, rank, interval_field, rank * 5};
        return import(ctx, "function.cp@1", &schema, sizeof schema);
    }
    MeshNumberInput coefficients[FIELD_FACTORS];
    for (size_t r = 0; r < rank; ++r) {
        for (size_t i = 0; i < 2; ++i) coefficients[i * rank + r] = interval_field[5 * r + i];
        for (size_t i = 0; i < 3; ++i) coefficients[2 * rank + 3 * r + i] = interval_field[5 * r + 2 + i];
    }
    const uint64_t ranks[] = {1, rank, 1};
    const MeshTtInput schema = {MESH_DOMAIN_INTERVAL, grid_ids, grid_dims, ranks, 2, coefficients, rank * 5};
    return import(ctx, "function.tt@1", &schema, sizeof schema);
}

static MeshApiStatus bounded_stencil_call(const MeshConfig *config, bool interval, size_t route, bool routed,
                                          bool *entered_call)
{
    const MeshDomain domain = interval ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    const MeshRequest requests[] = {{.operation_id = "linear.to_kronecker"}, {.operation_id = "linear.apply"},
                                    {.operation_id = "linear.apply"}, {.operation_id = "linear.rayleigh"}};
    const char *pins[] = {"B11.grid.kronecker.v1", "S47.grid.cp.v1", "S47.grid.tt.v1", "S47.grid.rayleigh.v1"};
    MeshContext *ctx = NULL;
    *entered_call = false;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status != MESH_OK) return status;
    StencilStorage stencil;
    stencil_storage(&stencil);
    if (interval) {
        for (size_t a = 0; a < GRID_AXES; ++a) {
            stencil.axes[a].spacing = (MeshNumberInput){.interval = {1, 1}};
            for (size_t t = 0; t < GRID_TAPS; ++t) {
                const double weight = grid_weights[a][t] / 4.0;
                stencil.weights[a][t] = (MeshNumberInput){.interval = {weight, weight + (t == 1 ? 0.125 : 0)}};
            }
        }
    }
    const MeshGridKernelInput kernel = {domain, MESH_BOUNDARY_ZERO, GRID_AXES, stencil.axes};
    MeshValue *grid = NULL, *source = NULL;
    status = mesh_value_import(ctx, "linear.grid_stencil@1", &kernel, sizeof kernel, &grid);
    if (status == MESH_OK && route) {
        const size_t rank = route == 3 ? 1 : 2;
        const int factors[] = {1, -2, 2, 0, 1, 0, 1, -1, 2, 3};
        uint32_t magnitudes[FIELD_FACTORS];
        MeshNumberInput rational[FIELD_FACTORS], cores[FIELD_FACTORS];
        rational_inputs(factors, FIELD_FACTORS, magnitudes, rational);
        const MeshNumberInput *coefficients = interval ? interval_field : rational;
        if (route == 2) {
            for (size_t r = 0; r < rank; ++r) {
                for (size_t i = 0; i < 2; ++i) cores[i * rank + r] = coefficients[5 * r + i];
                for (size_t i = 0; i < 3; ++i) cores[2 * rank + 3 * r + i] = coefficients[5 * r + 2 + i];
            }
            const uint64_t bonds[] = {1, rank, 1};
            const MeshTtInput train = {domain, grid_ids, grid_dims, bonds, GRID_AXES, cores, 5 * rank};
            status = mesh_value_import(ctx, "function.tt@1", &train, sizeof train, &source);
        } else {
            const MeshCpInput cp = {domain, grid_ids, grid_dims, GRID_AXES, rank, coefficients, 5 * rank};
            status = mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &source);
        }
    }
    if (status == MESH_OK) {
        *entered_call = true;
        const MeshValue *args[] = {grid, source};
        const size_t count = route ? 2 : 1;
        MeshPolicy policy = mesh_policy_default();
        if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *output = grid;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = routed ? mesh_call(ctx, &requests[route], args, count, &policy, &output)
                        : mesh_call_specialist(ctx, pins[route], &requests[route], args, count, &policy, &output);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert(mesh_value_describe(output, &info) == MESH_OK && info.domain == domain &&
                   info.guarantee == policy.precision);
            if (!route) assert(!strcmp(info.format_id, "linear.kronecker_sum@1") && info.rank_upper == 2);
            mesh_value_release(output);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(output == grid && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(source);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static size_t check_stencil_operator_faults(void)
{
    const int64_t offsets[] = {-1, 0, 1};
    const MeshNumberInput weights[] = {{.interval = {-0.5, -0.25}}, {.interval = {1, 2}}, {.interval = {0, 0.5}}};
    const MeshNumberInput spacing = {.interval = {1, 1}};
    const MeshGridKernelAxis axes[] = {
        {grid_ids[0], grid_dims[0], 3, offsets, weights, spacing}, {grid_ids[1], grid_dims[1], 3, offsets, weights, spacing},
    };
    const MeshRequest apply = {.operation_id = "linear.apply"}, rayleigh = {.operation_id = "linear.rayleigh"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    size_t faults = 0;
    for (size_t periodic = 0; periodic < 2; ++periodic) {
        BridgeAllocator allocator = {0};
        MeshContext *ctx = bridge_context(&allocator);
        const MeshGridKernelInput spec = {MESH_DOMAIN_INTERVAL, periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO,
                                          GRID_AXES, axes};
        MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
        MeshValue *cp = interval_component(ctx, false, 1);
        MeshValue *tt = interval_component(ctx, true, 2);
        const MeshValue *pair[] = {grid, cp};
        faults += sweep_operands(ctx, &allocator, "S47.grid.cp.v1", &apply, pair, 2, &policy, NULL);
        faults += sweep_operands(ctx, &allocator, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, NULL);
        pair[1] = tt;
        faults += sweep_operands(ctx, &allocator, "S47.grid.tt.v1", &apply, pair, 2, &policy, NULL);
        mesh_value_release(tt);
        mesh_value_release(cp);
        mesh_value_release(grid);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    return faults;
}

/* The samples, projected entries and full sum are multi-affine in the ten
 * original coefficients. Exhaust their independent binary corners. */
static void interval_field_oracle(bool second_term, MeshInterval expected[FIELD_OBSERVATIONS])
{
    for (size_t sample = 0; sample < ((size_t)1 << FIELD_FACTORS); ++sample) {
        double values[FIELD_FACTORS], cells[FIELD_OBSERVATIONS] = {0};
        for (size_t i = 0; i < FIELD_FACTORS; ++i)
            values[i] = (sample >> i) & 1u ? interval_field[i].interval.upper : interval_field[i].interval.lower;
        for (size_t i = 0; i < 2; ++i) {
            for (size_t j = 0; j < 3; ++j) {
                const double x = values[i] * values[2 + j] +
                                 (second_term ? values[5 + i] * values[7 + j] : 0);
                cells[3 * i + j] = x;
                cells[6 + j] += x;
                cells[9] += x;
            }
        }
        for (size_t i = 0; i < FIELD_OBSERVATIONS; ++i) {
            if (!sample || cells[i] < expected[i].lower) expected[i].lower = cells[i];
            if (!sample || cells[i] > expected[i].upper) expected[i].upper = cells[i];
        }
    }
}

static void check_interval_entries(MeshContext *ctx, MeshValue *vector, const size_t *order, size_t count,
                                   const MeshInterval *expected)
{
    MeshValueInfo info;
    assert(mesh_value_describe(vector, &info) == MESH_OK && info.logical_axis_count == count);
    const MeshValue *args[] = {vector};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    for (size_t i = 0; i < count; ++i) {
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        const MeshRequest entry = {"vector.entry", &index, 1};
        MeshValue *scalar = NULL;
        MeshInterval actual;
        assert(mesh_call(ctx, &entry, args, 1, &policy, &scalar) == MESH_OK);
        assert(mesh_value_get_interval(ctx, scalar, &actual) == MESH_OK);
        assert(actual.lower <= expected[order[i]].lower && actual.upper >= expected[order[i]].upper);
        mesh_value_release(scalar);
    }
}

static size_t sweep_field_plan(MeshContext *ctx, BridgeAllocator *allocator, const MeshRequest *requests,
                               MeshValue *source, const MeshPolicy *policy, const MeshInterval *expected)
{
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId input, roots[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    assert(mesh_graph_add(graph, &requests[0], &input, 1, &roots[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &requests[1], &input, 1, &roots[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    const MeshValue *in[] = {source};
    assert(mesh_plan_compile(ctx, graph, in, 1, policy, &plan) == MESH_OK);
    const size_t start = allocator->calls;
    MeshValue *results[2] = {NULL, NULL};
    assert(mesh_plan_run(ctx, plan, in, 1, results, 2) == MESH_OK);
    const size_t count = allocator->calls - start;
    assert(count > 0);
    const size_t tile_order[] = {1, 2, 4, 5}, sample_order[] = {5, 0, 5};
    check_interval_entries(ctx, results[0], tile_order, 4, expected);
    check_interval_entries(ctx, results[1], sample_order, 3, expected);
    mesh_value_release(results[0]);
    mesh_value_release(results[1]);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        results[0] = results[1] = source;
        allocator->fail_at = allocator->calls + fault;
        const MeshApiStatus status = mesh_plan_run(ctx, plan, in, 1, results, 2);
        check_bridge_fault(ctx, allocator, live, before, status, results[0], source, "interval two-output field plan");
        assert(results[1] == source);
        if (fault == count) assert(mesh_context_usage(ctx).charged_work > before.charged_work);
    }
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    return count;
}
