static const uint64_t grid_ids[] = {91, 17}, grid_dims[] = {2, 3};
static const int64_t grid_offsets[GRID_AXES][GRID_TAPS] = {
    {INT64_MIN, -2, -1, 0, 0, INT64_MAX},
    {INT64_MIN, -4, -1, 0, 2, INT64_MAX},
};
static const int32_t grid_weights[GRID_AXES][GRID_TAPS] = {{-2, 3, 1, 4, -8, 5}, {4, -5, 8, 2, -2, 3}};
static const uint32_t one = 1, two = 2, three = 3, four = 4;

typedef struct {
    MeshGridKernelAxis axes[GRID_AXES];
    int64_t offsets[GRID_AXES][GRID_TAPS];
    uint32_t magnitude[GRID_AXES][GRID_TAPS];
    MeshNumberInput weights[GRID_AXES][GRID_TAPS];
} StencilStorage;

static void stencil_storage(StencilStorage *storage)
{
    memcpy(storage->offsets, grid_offsets, sizeof grid_offsets);
    const MeshNumberInput spacing[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}},
    };
    for (size_t axis = 0; axis < GRID_AXES; ++axis) {
        storage->axes[axis] = (MeshGridKernelAxis){grid_ids[axis], grid_dims[axis], GRID_TAPS,
                                                 storage->offsets[axis], storage->weights[axis], spacing[axis]};
        for (size_t i = 0; i < GRID_TAPS; ++i) {
            const int32_t weight = grid_weights[axis][i];
            storage->magnitude[axis][i] = (uint32_t)(weight < 0 ? -weight : weight);
            storage->weights[axis][i] = (MeshNumberInput){
                .numerator = {weight < 0 ? -1 : 1, 1, &storage->magnitude[axis][i]},
                .denominator = {1, 1, &four},
            };
        }
    }
}

static int64_t stencil_weight(MeshGridBoundary boundary, size_t row, size_t column)
{
    const int64_t r[] = {(int64_t)(row / 3), (int64_t)(row % 3)};
    const int64_t c[] = {(int64_t)(column / 3), (int64_t)(column % 3)};
    int64_t sum = 0;
    for (size_t axis = 0; axis < GRID_AXES; ++axis) {
        if (r[1 - axis] != c[1 - axis]) continue;
        const int64_t modulus = (int64_t)grid_dims[axis], difference = c[axis] - r[axis];
        for (size_t tap = 0; tap < GRID_TAPS; ++tap) {
            const int64_t offset = grid_offsets[axis][tap];
            const bool matches = boundary == MESH_BOUNDARY_ZERO ? offset == difference
                : (offset % modulus + modulus) % modulus == (difference + modulus) % modulus;
            if (matches) sum += grid_weights[axis][tap];
        }
    }
    return sum;
}

static void check_rational(MeshContext *ctx, const MeshValue *value, int64_t numerator, unsigned denominator)
{
    unsigned a = denominator, b = (unsigned)(numerator < 0 ? -numerator : numerator) % denominator;
    while (b) {
        const unsigned remainder = a % b;
        a = b;
        b = remainder;
    }
    numerator /= a;
    denominator /= a;
    char expected[40];
    if (denominator == 1) snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else snprintf(expected, sizeof expected, "%" PRId64 "/%u", numerator, denominator);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void check_dyadic(MeshContext *ctx, const MeshValue *value, int64_t numerator)
{
    check_rational(ctx, value, numerator, 4);
}

static void rational_inputs(const int *source, size_t count, uint32_t *magnitude, MeshNumberInput *target)
{
    for (size_t i = 0; i < count; ++i) {
        const int n = source[i];
        magnitude[i] = (uint32_t)(n < 0 ? -n : n);
        target[i] = (MeshNumberInput){.numerator = {n < 0 ? -1 : n > 0, n ? 1u : 0u, n ? &magnitude[i] : NULL}};
    }
}

static void check_operator_action(MeshContext *ctx, const MeshValue *operator, const MeshValue *basis,
                                  const char *apply_id, const char *evaluate_id, MeshGridBoundary boundary,
                                  size_t column)
{
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *operands[] = {operator, basis};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, apply_id, &apply, operands, 2, NULL, &result) == MESH_OK);
    uint64_t coordinate[2];
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, 2}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *in[] = {result};
    for (size_t row = 0; row < GRID_CELLS; ++row) {
        coordinate[0] = row / 3;
        coordinate[1] = row % 3;
        MeshValue *entry = NULL;
        assert(mesh_call_specialist(ctx, evaluate_id, &evaluate, in, 1, NULL, &entry) == MESH_OK);
        check_dyadic(ctx, entry, stencil_weight(boundary, row, column));
        mesh_value_release(entry);
    }
    mesh_value_release(result);
}

static void check_stencil_bridge(MeshGridBoundary boundary)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL, *other = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &other) == MESH_OK);
    StencilStorage storage;
    stencil_storage(&storage);
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, boundary, GRID_AXES, storage.axes};
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    /* The admitted stencil retains copied tap indices, weights and dimensions. */
    storage.offsets[0][3] = 99;
    storage.magnitude[1][4] = 11;
    storage.axes[0].axis_id = 8;
    const MeshValue *in[] = {grid};
    const MeshRequest convert = {.operation_id = "linear.to_kronecker"};
    MeshValue *kron = NULL;
    assert(mesh_call_specialist(ctx, "B11.grid.kronecker.v1", &convert, in, 1, NULL, &kron) == MESH_OK);
    MeshValueInfo description;
    assert(mesh_value_describe(kron, &description) == MESH_OK && description.rank_upper == 2);
    assert(!strcmp(description.format_id, "linear.kronecker_sum@1"));
    for (size_t axis = 0; axis < GRID_AXES; ++axis) {
        MeshAxisGroup input, output;
        assert(mesh_value_axis_group(kron, "input", axis, &input) == MESH_OK);
        assert(mesh_value_axis_group(kron, "output", axis, &output) == MESH_OK);
        assert(input.id_base == grid_ids[axis] && input.arity == grid_dims[axis]);
        assert(output.id_base == input.id_base && output.arity == input.arity);
    }
    MeshValue *unchanged = grid;
    assert(mesh_call_specialist(other, "S47", &convert, in, 1, NULL, &unchanged) == MESH_INVALID && unchanged == grid);
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const uint64_t ranks[] = {1, 1, 1};
    for (size_t column = 0; column < GRID_CELLS; ++column) {
        MeshNumberInput factors[5] = {0};
        factors[column / 3] = unit;
        factors[2 + column % 3] = unit;
        const MeshCpInput cp_input = {MESH_DOMAIN_Q, grid_ids, grid_dims, GRID_AXES, 1, factors, 5};
        const MeshTtInput tt_input = {MESH_DOMAIN_Q, grid_ids, grid_dims, ranks, GRID_AXES, factors, 5};
        MeshValue *cp = import(ctx, "function.cp@1", &cp_input, sizeof cp_input);
        MeshValue *tt = import(ctx, "function.tt@1", &tt_input, sizeof tt_input);
        check_operator_action(ctx, grid, cp, "S47.grid.cp.v1", "S15", boundary, column);
        check_operator_action(ctx, kron, cp, "S17", "S15", boundary, column);
        check_operator_action(ctx, grid, tt, "S47.grid.tt.v1", "S18", boundary, column);
        mesh_value_release(tt);
        mesh_value_release(cp);
    }
    const uint64_t reversed[] = {17, 91};
    const MeshNumberInput factors[] = {unit, unit, unit, unit, unit};
    const MeshCpInput wrong_order = {MESH_DOMAIN_Q, reversed, grid_dims, GRID_AXES, 1, factors, 5};
    MeshValue *incompatible = import(ctx, "function.cp@1", &wrong_order, sizeof wrong_order);
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *grid_bad[] = {grid, incompatible}, *kron_bad[] = {kron, incompatible};
    assert(mesh_call_specialist(ctx, "S47", &apply, grid_bad, 2, NULL, &unchanged) == MESH_INVALID && unchanged == grid);
    assert(mesh_call_specialist(ctx, "S17", &apply, kron_bad, 2, NULL, &unchanged) == MESH_INVALID && unchanged == grid);
    mesh_value_release(incompatible);
    int64_t trace = 0;
    for (size_t i = 0; i < GRID_CELLS; ++i) trace += stencil_weight(boundary, i, i);
    MeshGraph *graph = NULL;
    MeshNodeId source, answer;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    const MeshRequest trace_request = {.operation_id = "linear.trace"};
    assert(mesh_graph_add(graph, &trace_request, &source, 1, &answer) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &answer, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, in, 1, NULL, &plan) == MESH_OK);
    MeshBlob explain = {0};
    assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
    assert(strstr(explain.data, "conversion=B11.grid.kronecker.v1"));
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, in, 1, &result, 1) == MESH_OK);
    check_dyadic(ctx, result, trace);
    mesh_value_release(result);
    mesh_blob_release(ctx, &explain);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(kron);
    mesh_value_release(grid);
    assert(mesh_context_destroy(other) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus bounded_stencil_conversion(const MeshConfig *cfg, MeshAccounting *usage)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(cfg, &ctx);
    if (status != MESH_OK) return status;
    StencilStorage storage;
    stencil_storage(&storage);
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, MESH_BOUNDARY_PERIODIC, GRID_AXES, storage.axes};
    MeshValue *grid = NULL;
    status = mesh_value_import(ctx, "linear.grid_stencil@1", &spec, sizeof spec, &grid);
    if (status == MESH_OK) {
        const MeshValue *in[] = {grid};
        const MeshRequest request = {.operation_id = "linear.to_kronecker"};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *result = grid;
        status = mesh_call_specialist(ctx, "S47", &request, in, 1, NULL, &result);
        if (status == MESH_OK) mesh_value_release(result);
        else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == grid);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    if (usage) *usage = mesh_context_usage(ctx);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_stencil_caps(void)
{
    MeshConfig cfg = mesh_config_default();
    MeshAccounting admitted;
    assert(bounded_stencil_conversion(&cfg, &admitted) == MESH_OK);
    cfg.budget.work_units = admitted.charged_work;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_OK);
    --cfg.budget.work_units;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_BUDGET);
    cfg = mesh_config_default();
    size_t lo = 0, hi = cfg.budget.live_bytes;
    while (hi - lo > 1) {
        cfg.budget.live_bytes = lo + (hi - lo) / 2;
        const MeshApiStatus status = bounded_stencil_conversion(&cfg, NULL);
        if (status == MESH_OK) hi = cfg.budget.live_bytes;
        else {
            assert(status == MESH_BUDGET);
            lo = cfg.budget.live_bytes;
        }
    }
    cfg.budget.live_bytes = hi;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_OK);
    cfg.budget.live_bytes = lo;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_BUDGET);
    cfg = mesh_config_default();
    cfg.budget.max_rank = 2;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_OK);
    cfg.budget.max_rank = 1;
    assert(bounded_stencil_conversion(&cfg, NULL) == MESH_BUDGET);

    cfg = mesh_config_default();
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    StencilStorage storage;
    stencil_storage(&storage);
    MeshGridKernelInput invalid = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, GRID_AXES, storage.axes};
    MeshValue *sentinel = import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid);
    MeshValue *out = sentinel;
    storage.axes[1].spacing.numerator.sign = -1;
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid, &out) == MESH_GUARANTEE && out == sentinel);
    stencil_storage(&storage);
    storage.axes[1].axis_id = grid_ids[0];
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid, &out) == MESH_INVALID && out == sentinel);
    stencil_storage(&storage);
    invalid.boundary = (MeshGridBoundary)2;
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid, &out) == MESH_INVALID && out == sentinel);
    invalid.boundary = MESH_BOUNDARY_PERIODIC;
    invalid.axis_count = 1;
    storage.axes[0].length = SIZE_MAX;
    MeshValue *oversized = import(ctx, "linear.grid_stencil@1", &invalid, sizeof invalid);
    const MeshValue *in[] = {oversized};
    const MeshRequest request = {.operation_id = "linear.to_kronecker"};
    assert(mesh_call_specialist(ctx, "S47", &request, in, 1, NULL, &out) == MESH_BUDGET && out == sentinel);
    mesh_value_release(oversized);
    mesh_value_release(sentinel);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_interval_stencil_bridge(void)
{
    const uint64_t id = 12, length = 3;
    const int64_t offsets[] = {-1, 1};
    const double input[] = {1, -2, 3};
    const MeshNumberInput weights[] = {{.interval = {0.25, 0.5}}, {.interval = {-0.5, 0.25}}};
    const MeshNumberInput factors[] = {{.interval = {1, 1}}, {.interval = {-2, -2}}, {.interval = {3, 3}}};
    MeshGridKernelAxis axis = {id, length, 2, offsets, weights, {.interval = {0.5, 1.0}}};
    const MeshGridKernelInput spec = {MESH_DOMAIN_INTERVAL, MESH_BOUNDARY_PERIODIC, 1, &axis};
    const MeshCpInput cp = {MESH_DOMAIN_INTERVAL, &id, &length, 1, 1, factors, 3};
    const uint64_t ranks[] = {1, 1};
    const MeshTtInput tt = {MESH_DOMAIN_INTERVAL, &id, &length, ranks, 1, factors, 3};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    MeshValue *vector = import(ctx, "function.cp@1", &cp, sizeof cp);
    MeshValue *train = import(ctx, "function.tt@1", &tt, sizeof tt);
    MeshValue *converted = grid;
    const MeshValue *in[] = {grid};
    const MeshRequest convert = {.operation_id = "linear.to_kronecker"};
    assert(mesh_call_specialist(ctx, "S47", &convert, in, 1, NULL, &converted) == MESH_GUARANTEE && converted == grid);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "B11.grid.kronecker.v1", &convert, in, 1, &policy, &converted) == MESH_OK);
    axis.spacing.interval.lower = 0;
    MeshValue *unchanged = grid;
    assert(mesh_value_import(ctx, "linear.grid_stencil@1", &spec, sizeof spec, &unchanged) == MESH_GUARANTEE && unchanged == grid);
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const char *pins[] = {"S47.grid.cp.v1", NULL, "S47.grid.tt.v1"};
    const MeshValue *operators[] = {grid, converted, grid}, *vectors[] = {vector, vector, train};
    for (size_t op = 0; op < sizeof operators / sizeof *operators; ++op) {
        const MeshValue *operands[] = {operators[op], vectors[op]};
        MeshValue *rejected = grid;
        if (pins[op]) grid_upward_call(ctx, pins[op], &apply, operands, 2, &policy, MESH_GUARANTEE, &rejected);
        MeshValue *result = NULL;
        assert(mesh_call_specialist(ctx, pins[op] ? pins[op] : "S17", &apply, operands, 2, &policy, &result) == MESH_OK);
        for (uint64_t i = 0; i < length; ++i) {
            const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&i, 1}};
            const MeshRequest evaluate = {"function.evaluate", &at, 1};
            const MeshValue *acted[] = {result};
            MeshValue *cell = NULL;
            MeshInterval actual;
            assert(mesh_call_specialist(ctx, vectors[op] == train ? "S18" : "S15", &evaluate, acted, 1, &policy, &cell) == MESH_OK);
            assert(mesh_value_get_interval(ctx, cell, &actual) == MESH_OK);
            const double a = input[(i + 2) % 3], b = input[(i + 1) % 3];
            const double corners[] = {0.25*a - 0.5*b, 0.25*a + 0.25*b, 0.5*a - 0.5*b, 0.5*a + 0.25*b};
            for (size_t j = 0; j < 4; ++j) assert(actual.lower <= corners[j] && actual.upper >= corners[j]);
            mesh_value_release(cell);
        }
        mesh_value_release(result);
    }
    const MeshRequest rayleigh = {.operation_id = "linear.rayleigh"};
    const MeshValue *pair[] = {grid, vector};
    MeshValue *rejected = grid;
    grid_upward_call(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, MESH_GUARANTEE, &rejected);
    MeshValue *quotient = NULL;
    MeshInterval enclosure;
    assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, &quotient) == MESH_OK);
    assert(mesh_value_get_interval(ctx, quotient, &enclosure) == MESH_OK);
    const double endpoints[][2] = {{0.25, -0.5}, {0.25, 0.25}, {0.5, -0.5}, {0.5, 0.25}};
    for (size_t corner = 0; corner < 4; ++corner) {
        double numerator = 0;
        for (size_t i = 0; i < length; ++i)
            numerator += input[i] * (endpoints[corner][0] * input[(i + 2) % 3] +
                                     endpoints[corner][1] * input[(i + 1) % 3]);
        const double expected = numerator / 14;
        assert(enclosure.lower <= nextafter(expected, -INFINITY));
        assert(enclosure.upper >= nextafter(expected, INFINITY));
    }
    mesh_value_release(quotient);
    const MeshNumberInput uncertain[] = {{.interval = {-1, 1}}, {.interval = {0, 0}}, {.interval = {0, 0}}};
    const MeshCpInput uncertain_cp = {MESH_DOMAIN_INTERVAL, &id, &length, 1, 1, uncertain, 3};
    MeshValue *possibly_zero = import(ctx, "function.cp@1", &uncertain_cp, sizeof uncertain_cp);
    pair[1] = possibly_zero;
    quotient = grid;
    assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, &policy, &quotient) == MESH_GUARANTEE &&
           quotient == grid);
    mesh_value_release(possibly_zero);
    mesh_value_release(converted);
    mesh_value_release(train);
    mesh_value_release(vector);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle B11.grid.kronecker.v1 inputs=7 domain=7 case=interval-stencil-corners checks=12");
    puts("registration_oracle S47.grid.cp.v1 inputs=7,7 domain=7 case=interval-stencil-corners checks=12");
    puts("registration_oracle S47.grid.tt.v1 inputs=7,7 domain=7 case=interval-stencil-corners checks=12");
    puts("registration_oracle S47.grid.rayleigh.v1 inputs=7,7 domain=7 case=interval-rayleigh-corners checks=4");
}

static void check_rayleigh_distinct_axis_denominators(void)
{
    const MeshContextConfigV2 config = {
        .version = MESH_CONTEXT_CONFIG_V2_VERSION, .config = mesh_config_default(),
        .work_model = MESH_WORK_MODEL_V2, .work_policy = MESH_WORK_GUARANTEED, .work_limit = SIZE_MAX,
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    const uint32_t unit_limb = 1, p = 65537, q = 65539;
    const MeshNumberInput unit = {.numerator = {1, 1, &unit_limb}};
    const MeshNumberInput weights[] = {
        {.numerator = {1, 1, &unit_limb}, .denominator = {1, 1, &p}},
        {.numerator = {1, 1, &unit_limb}, .denominator = {1, 1, &q}},
    };
    const uint64_t ids[] = {0, 1}, extents[] = {2, 2};
    const int64_t offset = 0;
    const MeshGridKernelAxis axes[] = {
        {.axis_id = ids[0], .length = extents[0], .spacing = unit, .tap_count = 1,
         .offsets = &offset, .weights = &weights[0]},
        {.axis_id = ids[1], .length = extents[1], .spacing = unit, .tap_count = 1,
         .offsets = &offset, .weights = &weights[1]},
    };
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, axes};
    const MeshNumberInput factors[] = {unit, unit, unit, unit};
    const MeshCpInput cp = {MESH_DOMAIN_Q, ids, extents, 2, 1, factors, 4};
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    MeshValue *vector = import(ctx, "function.cp@1", &cp, sizeof cp);
    const MeshValue *inputs[] = {grid, vector};

    MeshGraph *graph = NULL;
    MeshNodeId input_nodes[2], output_node;
    const MeshRequest rayleigh = {.operation_id = "linear.rayleigh"};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input_nodes[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &input_nodes[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &rayleigh, input_nodes, 2, &output_node) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output_node, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan) == MESH_OK);
    MeshValue *quotient = NULL;
    assert(mesh_plan_run(ctx, plan, inputs, 2, &quotient, 1) == MESH_OK);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, quotient, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, "131076/4295229443"));

    mesh_blob_release(ctx, &text);
    mesh_value_release(quotient);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(vector);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_stencil_rank(MeshGridBoundary boundary, size_t cap)
{
    const int factors[] = {1, -2, 2, 0, 1, 0, 1, -1, 2, 3, 2, 1, 1, -1, 2};
    enum { TERMS = 3, COEFFICIENTS = 15 };
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.budget.max_rank = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    StencilStorage storage;
    stencil_storage(&storage);
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, boundary, GRID_AXES, storage.axes};
    MeshValue *grid = import(ctx, "linear.grid_stencil@1", &spec, sizeof spec);
    uint32_t magnitude[COEFFICIENTS];
    MeshNumberInput coefficients[COEFFICIENTS], cores[COEFFICIENTS];
    rational_inputs(factors, COEFFICIENTS, magnitude, coefficients);
    const uint64_t ranks[] = {1, TERMS, 1};
    for (size_t r = 0; r < TERMS; ++r) {
        for (size_t x = 0; x < 2; ++x)
            cores[x * TERMS + r] = coefficients[5 * r + x];
        for (size_t y = 0; y < 3; ++y)
            cores[2 * TERMS + 3 * r + y] = coefficients[5 * r + 2 + y];
    }
    const MeshCpInput cp = {MESH_DOMAIN_Q, grid_ids, grid_dims, GRID_AXES, TERMS, coefficients, COEFFICIENTS};
    const MeshTtInput tt = {MESH_DOMAIN_Q, grid_ids, grid_dims, ranks, GRID_AXES, cores, COEFFICIENTS};
    MeshValue *sources[] = {import(ctx, "function.cp@1", &cp, sizeof cp), import(ctx, "function.tt@1", &tt, sizeof tt)};
    int64_t dense[GRID_CELLS] = {0}, rank_one[GRID_CELLS];
    for (size_t i = 0; i < GRID_CELLS; ++i) {
        rank_one[i] = factors[i / 3] * factors[2 + i % 3];
        for (size_t r = 0; r < TERMS; ++r)
            dense[i] += factors[5 * r + i / 3] * factors[5 * r + 2 + i % 3];
    }
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const char *operations[] = {"S47.grid.cp.v1", "S47.grid.tt.v1"};
    const char *evaluators[] = {"S15", "S18"};
    for (size_t kind = 0; kind < 2; ++kind) {
        const MeshValue *operands[] = {grid, sources[kind]};
        MeshValue *result = sources[kind];
        MeshApiStatus status = MESH_OK;
        const bool checked_upward = boundary == MESH_BOUNDARY_PERIODIC && cap == 6 &&
                                    grid_upward_call(ctx, operations[kind], &apply, operands, 2, NULL, MESH_OK, &result);
        if (!checked_upward) status = mesh_call_specialist(ctx, operations[kind], &apply, operands, 2, NULL, &result);
        if (cap == 5) {
            assert(status == MESH_BUDGET && result == sources[kind]);
            continue;
        }
        assert(status == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(result, &info) == MESH_OK && info.rank_upper == 6);
        const MeshValue *in[] = {result};
        for (size_t i = 0; i < GRID_CELLS; ++i) {
            const uint64_t at[] = {i / 3, i % 3};
            const MeshAttr coords = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {at, GRID_AXES}};
            const MeshRequest evaluate = {"function.evaluate", &coords, 1};
            int64_t numerator = 0;
            for (size_t j = 0; j < GRID_CELLS; ++j)
                numerator += stencil_weight(boundary, i, j) * dense[j];
            MeshValue *cell = NULL;
            assert(mesh_call_specialist(ctx, evaluators[kind], &evaluate, in, 1, NULL, &cell) == MESH_OK);
            check_dyadic(ctx, cell, numerator);
            mesh_value_release(cell);
        }
        mesh_value_release(result);
    }
    if (cap == 6) {
        MeshCpInput rank_one_cp = cp;
        rank_one_cp.term_count = 1;
        rank_one_cp.coefficient_count = 5;
        MeshValue *vector = import(ctx, "function.cp@1", &rank_one_cp, sizeof rank_one_cp);
        const MeshRequest rayleigh = {.operation_id = "linear.rayleigh"};
        const MeshValue *pair[] = {grid, vector};
        MeshValue *quotient = NULL;
        assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, NULL, &quotient) == MESH_OK);
        int64_t numerator = 0;
        unsigned norm = 0;
        for (size_t i = 0; i < GRID_CELLS; ++i) {
            norm += (unsigned)(rank_one[i] * rank_one[i]);
            for (size_t j = 0; j < GRID_CELLS; ++j)
                numerator += rank_one[i] * stencil_weight(boundary, i, j) * rank_one[j];
        }
        check_rational(ctx, quotient, numerator, 4 * norm);
        mesh_value_release(quotient);
        mesh_value_release(vector);
        pair[1] = sources[0];
        quotient = grid;
        assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, NULL, &quotient) == MESH_INVALID &&
               quotient == grid);
        const MeshNumberInput zero[] = {{.numerator = {0}}, {.numerator = {0}}, coefficients[2], coefficients[3], coefficients[4]};
        rank_one_cp.coefficients = zero;
        vector = import(ctx, "function.cp@1", &rank_one_cp, sizeof rank_one_cp);
        pair[1] = vector;
        assert(mesh_call_specialist(ctx, "S47.grid.rayleigh.v1", &rayleigh, pair, 2, NULL, &quotient) == MESH_GUARANTEE &&
               quotient == grid);
        mesh_value_release(vector);
    }
    mesh_value_release(sources[1]);
    mesh_value_release(sources[0]);
    mesh_value_release(grid);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
