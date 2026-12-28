static const int filter_weights[] = {2, -1, 3, -2, 1, 2, -1, 3, -2, 2, 1, -1};
static const int filter_factors[] = {2, -1, -2, 1, 3, 1, -1, -1, 3, 1, -2, 2, 2, 3};

static void filter_coordinate(size_t i, uint64_t coordinate[FILTER_AXES])
{
    coordinate[0] = i / 6;
    coordinate[1] = (i / 2) % 3;
    coordinate[2] = i % 2;
}

static void filter_oracle(MeshGridBoundary boundary, bool empty, bool interval, MeshInterval *expected)
{
    double source[FILTER_CELLS];
    for (size_t j = 0; j < FILTER_CELLS; ++j) {
        uint64_t at[FILTER_AXES];
        filter_coordinate(j, at);
        source[j] = 0;
        for (size_t r = 0; r < 2; ++r) {
            const int *factor = filter_factors + r * 7;
            source[j] += factor[at[0]] * factor[2 + at[1]] * factor[5 + at[2]];
        }
    }
    for (size_t corner = 0; corner < (interval ? 4u : 1u); ++corner) {
        double total = 0;
        for (size_t i = 0; i < FILTER_CELLS; ++i) {
            uint64_t row[FILTER_AXES];
            filter_coordinate(i, row);
            double value = 0;
            for (size_t j = 0; j < FILTER_CELLS; ++j) {
                uint64_t col[FILTER_AXES];
                filter_coordinate(j, col);
                double coefficient = 1;
                for (size_t axis = 0; axis < FILTER_AXES; ++axis) {
                    const int64_t length = (int64_t)filter_dims[axis], offset = (int64_t)row[axis] - (int64_t)col[axis];
                    double weight = 0;
                    const size_t taps = empty && axis == 1 ? 0 : FILTER_TAPS;
                    for (size_t t = 0; t < taps; ++t) {
                        const int64_t delta = filter_offsets[axis][t] - offset;
                        if ((boundary == MESH_BOUNDARY_ZERO && !delta) ||
                            (boundary == MESH_BOUNDARY_PERIODIC && delta % length == 0)) {
                            weight += filter_weights[axis * FILTER_TAPS + t];
                            if (interval && axis == 0 && t == 1 && (corner & 1)) weight += 0.5;
                            if (interval && axis == 2 && t == 0 && (corner & 2)) weight -= 0.25;
                        }
                    }
                    coefficient *= weight;
                }
                value += source[j] * coefficient;
            }
            if (!corner || value < expected[i].lower) expected[i].lower = value;
            if (!corner || value > expected[i].upper) expected[i].upper = value;
            total += value;
        }
        if (!corner || total < expected[FILTER_CELLS].lower) expected[FILTER_CELLS].lower = total;
        if (!corner || total > expected[FILTER_CELLS].upper) expected[FILTER_CELLS].upper = total;
    }
}

static void check_filter_scalar(MeshContext *ctx, bool interval, MeshValue *value, MeshInterval expected)
{
    if (interval) {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
        assert(actual.lower <= expected.lower && actual.upper >= expected.upper);
        mesh_value_release(value);
    } else {
        check(ctx, value, (int64_t)expected.lower);
    }
}

typedef struct {
    MeshNumberInput weights[FILTER_AXES * FILTER_TAPS], factors[FILTER_FACTORS];
    uint32_t tap_magnitude[FILTER_AXES * FILTER_TAPS], factor_magnitude[FILTER_FACTORS];
    MeshGridKernelAxis axes[FILTER_AXES];
    MeshGridKernelInput kernel;
    MeshCpInput field;
} FilterStorage;

static void filter_storage(FilterStorage *storage, MeshGridBoundary boundary, bool empty, bool interval)
{
    const MeshDomain domain = interval ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    MeshNumberInput *weights = storage->weights, *factors = storage->factors;
    if (interval) {
        for (size_t i = 0; i < FILTER_AXES * FILTER_TAPS; ++i)
            weights[i] = (MeshNumberInput){.interval = {filter_weights[i], filter_weights[i]}};
        weights[1].interval.upper += 0.5;
        weights[2 * FILTER_TAPS].interval.lower -= 0.25;
        for (size_t i = 0; i < FILTER_FACTORS; ++i)
            factors[i] = (MeshNumberInput){.interval = {filter_factors[i], filter_factors[i]}};
    } else {
        rational_inputs(filter_weights, FILTER_AXES * FILTER_TAPS, storage->tap_magnitude, weights);
        rational_inputs(filter_factors, FILTER_FACTORS, storage->factor_magnitude, factors);
    }
    for (size_t a = 0; a < FILTER_AXES; ++a) {
        const size_t count = empty && a == 1 ? 0 : FILTER_TAPS;
        storage->axes[a] = (MeshGridKernelAxis){.axis_id = filter_ids[a], .length = filter_dims[a], .tap_count = count,
                                              .offsets = count ? filter_offsets[a] : NULL,
                                              .weights = count ? weights + a * FILTER_TAPS : NULL};
    }
    storage->kernel = (MeshGridKernelInput){domain, boundary, FILTER_AXES, storage->axes};
    storage->field = (MeshCpInput){domain, filter_ids, filter_dims, FILTER_AXES, 2, factors, FILTER_FACTORS};
}

static size_t check_filter_support(MeshGridBoundary boundary, bool empty, bool interval)
{
    BridgeAllocator allocator = {0};
    MeshContext *ctx = bridge_context(&allocator);
    FilterStorage storage;
    filter_storage(&storage, boundary, empty, interval);
    MeshGridKernelInput *spec = &storage.kernel;
    MeshValue *kernel = import(ctx, "signal.separable_kernel@1", spec, sizeof *spec);
    MeshValue *source = import(ctx, "function.cp@1", &storage.field, sizeof storage.field);
    const MeshSeparableFieldInput wrap = {source};
    MeshValue *wrapper = import(ctx, "field.separable_discrete@1", &wrap, sizeof wrap);
    const MeshValue *fields[] = {source, wrapper};
    const MeshRequest filter = {.operation_id = "signal.filter"};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const char *pins[] = {"S48.filter.cp.v1", "S48.filter.field.v1"};
    MeshPolicy policy = mesh_policy_default();
    if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshInterval expected[FILTER_CELLS + 1];
    filter_oracle(boundary, empty, interval, expected);
    size_t faults = 0;
    if (interval && !empty)
        faults += sweep_bridge_import(ctx, &allocator, "signal.separable_kernel@1", spec, sizeof *spec, kernel);
    const bool check_rounding = boundary == MESH_BOUNDARY_PERIODIC && !empty;
    for (size_t route = 0; route < 2; ++route) {
        const MeshValue *operands[] = {kernel, fields[route]};
        MeshValue *result = NULL;
        if (check_rounding && interval) {
            MeshValue *unchanged = kernel;
            grid_upward_call(ctx, pins[route], &filter, operands, 2, &policy, MESH_GUARANTEE, &unchanged);
        }
        if (interval && !empty)
            faults += sweep_operands(ctx, &allocator, pins[route], &filter, operands, 2, &policy, &result);
        else if (!check_rounding || !grid_upward_call(ctx, pins[route], &filter, operands, 2, &policy, MESH_OK, &result))
            assert(mesh_call_specialist(ctx, pins[route], &filter, operands, 2, &policy, &result) == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(result, &info) == MESH_OK && info.rank_upper == 2 && info.domain == spec->domain);
        const MeshValue *field[] = {result};
        for (size_t i = 0; i < FILTER_CELLS; ++i) {
            uint64_t coordinate[FILTER_AXES];
            filter_coordinate(i, coordinate);
            const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, FILTER_AXES}};
            const MeshRequest evaluate = {"function.evaluate", &at, 1};
            if (check_rounding && interval && !route && !i) {
                MeshValue *unchanged = result;
                grid_upward_call(ctx, "S48.field.eval.v1", &evaluate, field, 1, &policy, MESH_GUARANTEE, &unchanged);
            }
            MeshValue *cell = NULL;
            if (interval && !empty && !route && !i)
                faults += sweep_bridge_call(ctx, &allocator, "S48.field.eval.v1", &evaluate, result, &policy, &cell);
            else
                assert(mesh_call_specialist(ctx, "S48.field.eval.v1", &evaluate, field, 1, &policy, &cell) == MESH_OK);
            check_filter_scalar(ctx, interval, cell, expected[i]);
        }
        if (check_rounding && interval && !route) {
            MeshValue *unchanged = result;
            grid_upward_call(ctx, "S48.field.sum.v1", &sum, field, 1, &policy, MESH_GUARANTEE, &unchanged);
        }
        MeshValue *total = NULL;
        if (interval && !empty && !route)
            faults += sweep_bridge_call(ctx, &allocator, "S48.field.sum.v1", &sum, result, &policy, &total);
        else
            assert(mesh_call_specialist(ctx, "S48.field.sum.v1", &sum, field, 1, &policy, &total) == MESH_OK);
        check_filter_scalar(ctx, interval, total, expected[FILTER_CELLS]);
        mesh_value_release(result);
    }
    storage.axes[2].axis_id = storage.axes[0].axis_id;
    MeshValue *unchanged = kernel;
    assert(mesh_value_import(ctx, "signal.separable_kernel@1", spec, sizeof *spec, &unchanged) == MESH_INVALID &&
           unchanged == kernel);
    storage.axes[2].axis_id = 110;
    MeshValue *mismatched = import(ctx, "signal.separable_kernel@1", spec, sizeof *spec);
    const MeshValue *bad[] = {mismatched, wrapper};
    assert(mesh_call_specialist(ctx, pins[1], &filter, bad, 2, &policy, &unchanged) == MESH_INVALID &&
           unchanged == kernel);
    mesh_value_release(mismatched);
    mesh_value_release(wrapper);
    mesh_value_release(source);
    mesh_value_release(kernel);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return faults;
}

static void check_filter_tap_cap(void)
{
    MeshNumberInput weights[FILTER_AXES * FILTER_TAPS];
    uint32_t magnitudes[FILTER_AXES * FILTER_TAPS];
    rational_inputs(filter_weights, FILTER_AXES * FILTER_TAPS, magnitudes, weights);
    MeshGridKernelAxis axes[FILTER_AXES];
    for (size_t a = 0; a < FILTER_AXES; ++a)
        axes[a] = (MeshGridKernelAxis){.axis_id = filter_ids[a], .length = filter_dims[a], .tap_count = FILTER_TAPS,
                                      .offsets = filter_offsets[a], .weights = weights + a * FILTER_TAPS};
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, FILTER_AXES, axes};
    for (size_t cap = FILTER_AXES * FILTER_TAPS - 1; cap <= FILTER_AXES * FILTER_TAPS; ++cap) {
        MeshConfig cfg = mesh_config_default();
        cfg.budget.max_terms = cap;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        MeshValue *result = NULL;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_value_import(ctx, "signal.separable_kernel@1", &spec, sizeof spec, &result);
        if (cap == FILTER_AXES * FILTER_TAPS) {
            assert(status == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == cap);
            mesh_value_release(result);
        } else {
            assert(status == MESH_BUDGET && result == NULL);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static MeshApiStatus bounded_filter_call(const MeshConfig *config, bool interval, size_t route, bool routed,
                                         bool *entered_call)
{
    const uint64_t point[] = {1, 1, 0};
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, FILTER_AXES}};
    const MeshRequest requests[] = {{.operation_id = "signal.filter"}, {.operation_id = "signal.filter"},
                                    {.operation_id = "function.sum"}, {"function.evaluate", &at, 1},
                                    {.operation_id = "convert.cp"}};
    const char *pins[] = {"S48.filter.cp.v1", "S48.filter.field.v1", "S48.field.sum.v1", "S48.field.eval.v1",
                          "B10.separable.cp.v1"};
    MeshContext *ctx = NULL;
    *entered_call = false;
    MeshApiStatus status = mesh_context_create(config, &ctx);
    if (status != MESH_OK) return status;
    FilterStorage storage;
    filter_storage(&storage, MESH_BOUNDARY_PERIODIC, false, interval);
    MeshValue *source = NULL, *wrapper = NULL, *kernel = NULL;
    status = mesh_value_import(ctx, "function.cp@1", &storage.field, sizeof storage.field, &source);
    if (status == MESH_OK && route) {
        const MeshSeparableFieldInput input = {source};
        status = mesh_value_import(ctx, "field.separable_discrete@1", &input, sizeof input, &wrapper);
    }
    if (status == MESH_OK && route < 2)
        status = mesh_value_import(ctx, "signal.separable_kernel@1", &storage.kernel, sizeof storage.kernel, &kernel);
    if (status == MESH_OK) {
        *entered_call = true;
        const MeshValue *args[] = {kernel ? kernel : wrapper, wrapper ? wrapper : source};
        const size_t count = kernel ? 2 : 1;
        MeshPolicy policy = mesh_policy_default();
        if (interval) policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *output = source;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = routed ? mesh_call(ctx, &requests[route], args, count, &policy, &output)
                        : mesh_call_specialist(ctx, pins[route], &requests[route], args, count, &policy, &output);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert(mesh_value_describe(output, &info) == MESH_OK && info.domain == storage.field.domain &&
                   info.guarantee == policy.precision);
            if (route < 2) assert(!strcmp(info.format_id, "field.separable_discrete@1") && info.rank_upper == 2);
            if (route == 4) assert(output == source);
            mesh_value_release(output);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(output == source && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(kernel);
    mesh_value_release(wrapper);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

typedef MeshApiStatus (*GridBudgetTrial)(const MeshConfig *, bool, size_t, bool, bool *);

static size_t check_grid_envelopes(GridBudgetTrial trial, size_t routes)
{
    size_t call_refusals = 0;
    for (size_t route = 0; route < routes; ++route)
        for (size_t interval = 0; interval < 2; ++interval)
            for (size_t routed = 0; routed < 2; ++routed)
                for (size_t live = 0; live < 2; ++live) {
                    MeshConfig config = mesh_config_default();
                    size_t *budget = live ? &config.budget.live_bytes : &config.budget.work_units;
                    size_t lo = 0, hi = *budget;
                    bool entered;
                    assert(trial(&config, interval != 0, route, routed != 0, &entered) == MESH_OK && entered);
                    while (hi - lo > 1) {
                        *budget = lo + (hi - lo) / 2;
                        const MeshApiStatus status = trial(&config, interval != 0, route, routed != 0, &entered);
                        if (status == MESH_OK) hi = *budget;
                        else {
                            assert(status == MESH_BUDGET);
                            lo = *budget;
                        }
                    }
                    *budget = hi;
                    assert(trial(&config, interval != 0, route, routed != 0, &entered) == MESH_OK && entered);
                    *budget = lo;
                    assert(trial(&config, interval != 0, route, routed != 0, &entered) == MESH_BUDGET);
                    call_refusals += entered;
                }
    assert(call_refusals == routes * 8);
    return call_refusals;
}
