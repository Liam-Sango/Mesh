static size_t public_live_boundaries, public_live_call_refusals, public_work_boundaries, public_work_call_refusals;

static void check_public_budget_boundary(const PublicFaultCase *test, PublicBudgetKind kind)
{
    size_t low = 0, high = kind == PUBLIC_LIVE ? mesh_config_default().budget.live_bytes : SIZE_MAX;
    while (high - low > 1) {
        const size_t mid = low + (high - low) / 2;
        if (public_budget_trial(test, kind, mid, NULL) == MESH_OK)
            high = mid;
        else
            low = mid;
    }
    bool reached_call = false;
    assert(high > 1 && public_budget_trial(test, kind, high, NULL) == MESH_OK);
    assert(public_budget_trial(test, kind, high - 1, &reached_call) == MESH_BUDGET);
    if (kind == PUBLIC_LIVE) {
        ++public_live_boundaries;
        if (reached_call)
            ++public_live_call_refusals;
    } else {
        ++public_work_boundaries;
        if (reached_call)
            ++public_work_call_refusals;
    }
    if (!reached_call)
        printf("%s %s cap is set by fixture preparation (%zu).\n", test->implementation,
               kind == PUBLIC_LIVE ? "live-byte" : "work", high);
}

static void check_pinned_operation_budgets(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                          const FaultOperation *op, const MeshRequest *request)
{
    const FaultInput vector = {"vector.number@1", rhs, sizeof *rhs};
    const FaultInput *second = op->operands == SECOND_VECTOR ? &vector :
                               op->operands == SECOND_MATRIX ? input : NULL;
    const PublicFaultCase test = {
        op->implementation, op->result_format, {input, second, NULL}, *request,
        op->result_domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT,
        PUBLIC_DIRECT,
    };
    check_public_budget_boundary(&test, PUBLIC_LIVE);
    check_public_budget_boundary(&test, PUBLIC_WORK);
}

static size_t sweep_public_faults(const FaultInput *input, size_t import_count,
                                  const PublicFaultCase *cases, size_t call_count)
{
    size_t checked = 0;
    for (size_t i = 0; i < import_count; ++i)
        checked += sweep_import(&input[i]);
    for (size_t i = 0; i < call_count; ++i) {
        size_t work;
        const size_t count = run_public_fault(&cases[i], 0, 0, MESH_OK, &work);
        assert(count > 0 && work > 1);
        for (size_t fault = 1; fault <= count; ++fault)
            run_public_fault(&cases[i], fault, 0, MESH_NOMEM, NULL);
        run_public_fault(&cases[i], 0, work, MESH_OK, NULL);
        run_public_fault(&cases[i], 0, work - 1, MESH_BUDGET, NULL);
        check_public_budget_boundary(&cases[i], PUBLIC_LIVE);
        checked += count;
    }
    return checked;
}

static size_t check_legacy_allocations(void)
{
    const MeshIntegerAffine left = {-3, 7}, right = {5, -2};
    const MeshModularAffineInput left_mod = {8, &left, 1}, right_mod = {8, &right, 1};
    const MeshGroupedBernoulli groups[] = {{2, -3, 0.25}, {2, 2, 0.75}};
    const MeshGroupedBernoulliInput moments = {0.125, groups, 2};
    const MeshLinearAxisGroup axes[] = {{2, {1, -2}, {6, 2}, -1}, {1, {-3, 1}, {-3, 5}, 2}};
    const MeshLinearModel rayleigh = {axes, 2};
    const MeshNonlinearMap xor1 = {{1, 2}}, xor2 = {{3, 4}};
    const MeshProbabilityGroup trials[] = {{2, 0.25}, {2, 0.75}};
    const MeshProbabilityModel parity = {trials, 2};
    const MeshDynamicsInput dynamics = {65, {1, 2, 3, 4, 5, 6, 7, 0}, 1};
    const MeshCalculusGroup factors[] = {{2, 2, 4}, {3, 3, -3}};
    const MeshCalculusModel sensitivity = {factors, 2};
    const FaultInput input[] = {
        {"legacy.integer_affine@1", &left, sizeof left}, {"legacy.integer_affine@1", &right, sizeof right},
        {"map.modular_affine@1", &left_mod, sizeof left_mod}, {"map.modular_affine@1", &right_mod, sizeof right_mod},
        {"legacy.fp_groups@1", &moments, sizeof moments}, {"legacy.linear_groups@1", &rayleigh, sizeof rayleigh},
        {"legacy.nonlinear_map@1", &xor1, sizeof xor1}, {"legacy.nonlinear_map@1", &xor2, sizeof xor2},
        {"legacy.parity_groups@1", &parity, sizeof parity}, {"legacy.dynamics@1", &dynamics, sizeof dynamics},
        {"legacy.calculus_groups@1", &sensitivity, sizeof sensitivity},
    };
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = 8}}, horizon = {"horizon", MESH_ATTR_U64, {.u64 = 8}};
    const PublicFaultCase cases[] = {
        {"S01.affine.compose.v1", "legacy.integer_affine@1", {&input[0], &input[1], NULL},
         {"map.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S01.affine.compare.v1", "tuple@1", {&input[0], &input[1], NULL},
         {"map.compare", &bits, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S01.modular.compose.v1", "map.modular_affine@1", {&input[2], &input[3], NULL},
         {"map.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S01.modular.compare.v1", "tuple@1", {&input[2], &input[3], NULL},
         {"map.compare", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S02.moments.v1", "tuple@1", {&input[4], NULL, NULL}, {"distribution.moments12", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S03.rayleigh.v1", "scalar.interval@1", {&input[5], NULL, NULL}, {"linear.rayleigh", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S04.xor.compose.v1", "legacy.nonlinear_map@1", {&input[6], &input[7], NULL},
         {"map.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S04.xor.compare.v1", "tuple@1", {&input[6], &input[7], NULL},
         {"map.compare", &bits, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S05.parity.v1", "scalar.interval@1", {&input[8], NULL, NULL}, {"distribution.parity_odd", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S06.summarize.v1", "legacy.dynamics_summary@1", {&input[9], NULL, NULL}, {"dynamics.summarize", NULL, 0},
         MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S06.event_count.v1", "count.dyadic_sparse@1", {&input[9], NULL, NULL}, {"dynamics.event_count", &horizon, 1},
         MESH_PRECISION_EXACT, PUBLIC_SUMMARY},
        {"S07.sensitivity.v1", "scalar.interval@1", {&input[10], NULL, NULL}, {"calculus.log_derivative_at_zero", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_piecewise_allocations(void)
{
    const uint32_t one = 1, three = 3, wide[] = {1, 0, 1};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput rational = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumberInput q_breaks[] = {zero, unit};
    const MeshPolynomialTermInput q_terms[] = {{1, rational}};
    const MeshUnivariateInput q_cell = {MESH_DOMAIN_Q, 1, q_terms};
    const MeshPiecewisePolynomialInput q_field = {MESH_DOMAIN_Q, 1, q_breaks, &q_cell};
    const MeshNumberInput interval_breaks[] = {{.interval = {-1, -1}}, {.interval = {0, 0}}, {.interval = {1, 1}}};
    const MeshPolynomialTermInput i_terms[] = {{1, {.interval = {2, 2}}}, {2, {.interval = {0.25, 0.5}}}};
    const MeshUnivariateInput i_cells[] = {{MESH_DOMAIN_INTERVAL, 2, i_terms}, {MESH_DOMAIN_INTERVAL, 1, i_terms}};
    const MeshPiecewisePolynomialInput i_field = {MESH_DOMAIN_INTERVAL, 2, interval_breaks, i_cells};
    const FaultInput input[] = {
        {"field.piecewise_polynomial@1", &q_field, sizeof q_field},
        {"scalar.rational@1", &zero, sizeof zero}, {"scalar.rational@1", &unit, sizeof unit},
        {"field.piecewise_polynomial@1", &i_field, sizeof i_field},
        {"scalar.interval@1", &interval_breaks[0].interval, sizeof(MeshInterval)},
        {"scalar.interval@1", &interval_breaks[2].interval, sizeof(MeshInterval)},
    };
    const PublicFaultCase cases[] = {
        {"S42.piecewise.evaluate.q.v1", "scalar.rational@1", {&input[0], &input[2], NULL},
         {"function.evaluate", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S42.piecewise.integral.q.v1", "scalar.rational@1", {&input[0], &input[1], &input[2]},
         {"calculus.definite_integral", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S42.piecewise.partial.v1", "field.piecewise_polynomial@1", {&input[0], NULL, NULL},
         {"calculus.partial", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S42.piecewise.evaluate.interval.v1", "scalar.interval@1", {&input[3], &input[4], NULL},
         {"function.evaluate", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S42.piecewise.integral.interval.v1", "scalar.interval@1", {&input[3], &input[4], &input[5]},
         {"calculus.definite_integral", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S42.piecewise.partial.v1", "field.piecewise_polynomial@1", {&input[3], NULL, NULL},
         {"calculus.partial", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_bounds_allocations(void)
{
    const uint32_t wide[] = {1, 0, 1}, doubled[] = {2, 0, 2}, three = 3, two = 2;
    const MeshNumberInput w = {.numerator = {1, 3, wide}}, tw = {.numerator = {1, 3, doubled}};
    const MeshNumberInput minus_w = {.numerator = {-1, 3, wide}}, minus_tw = {.numerator = {-1, 3, doubled}};
    const MeshNumberInput slope = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshBoxInput q_a = {MESH_DOMAIN_Q, 1, &minus_tw, &w}, q_b = {MESH_DOMAIN_Q, 1, &minus_w, &tw};
    const MeshAffineBoundsInput q_map = {MESH_DOMAIN_Q, 1, 1, &slope, &w, 1, 1};
    const MeshNumberInput p[] = {{.interval = {-1.5, -1.5}}, {.interval = {-0.5, -0.5}}, {.interval = {0.5, 0.5}},
                                 {.interval = {1.5, 1.5}}, {.interval = {-2, -2}}};
    const MeshBoxInput i_a = {MESH_DOMAIN_INTERVAL, 1, &p[0], &p[2]}, i_b = {MESH_DOMAIN_INTERVAL, 1, &p[1], &p[3]};
    const MeshAffineBoundsInput i_map = {MESH_DOMAIN_INTERVAL, 1, 1, &p[4], &p[1], 1, 1};
    const FaultInput input[] = {
        {"bounds.box@1", &q_a, sizeof q_a}, {"bounds.box@1", &q_b, sizeof q_b},
        {"bounds.affine_map@1", &q_map, sizeof q_map},
        {"bounds.box@1", &i_a, sizeof i_a}, {"bounds.box@1", &i_b, sizeof i_b},
        {"bounds.affine_map@1", &i_map, sizeof i_map},
    };
    const MeshAttr endpoint[] = {{"axis", MESH_ATTR_U64, {.u64 = 0}}, {"upper", MESH_ATTR_BOOL, {.boolean = true}}};
    const PublicFaultCase cases[] = {
        {"S43.box.intersect.v1", "bounds.box@1", {&input[0], &input[1], NULL},
         {"bounds.intersect", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.dot.v1", "bounds.box@1", {&input[0], &input[1], NULL},
         {"bounds.dot", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.affine.v1", "bounds.box@1", {&input[2], &input[0], NULL},
         {"bounds.affine", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.endpoint.v1", "scalar.rational@1", {&input[0], NULL, NULL},
         {"bounds.endpoint", endpoint, 2}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.empty.v1", "scalar.bool@1", {&input[0], NULL, NULL},
         {"bounds.is_empty", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.intersect.v1", "bounds.box@1", {&input[3], &input[4], NULL},
         {"bounds.intersect", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.dot.v1", "bounds.box@1", {&input[3], &input[4], NULL},
         {"bounds.dot", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.affine.v1", "bounds.box@1", {&input[5], &input[3], NULL},
         {"bounds.affine", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.endpoint.v1", "scalar.interval@1", {&input[3], NULL, NULL},
         {"bounds.endpoint", endpoint, 2}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.empty.v1", "scalar.bool@1", {&input[3], NULL, NULL},
         {"bounds.is_empty", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_relation_allocations(void)
{
    const uint64_t label = 17;
    const uint32_t one = 1, three = 3, five = 5, wide[] = {1, 0, 1};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, five_units = {.numerator = {1, 1, &five}};
    const MeshNumberInput fraction = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumberInput cost = {.numerator = {-1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumberInput infinity = {.positive_infinity = true};
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const MeshNumberInput *left[] = {&unit, &five_units, &fraction, &cost};
    const MeshNumberInput *right[] = {&unit, &unit, &unit, &infinity};
    const char *formats[] = {"scalar.bool@1", "scalar.natural@1", "scalar.rational@1", "scalar.minplus@1"};
    const MeshAttr exponent = {"power", MESH_ATTR_U64, {.u64 = 2}};
    const MeshAttr position[] = {{"row", MESH_ATTR_U64, {.u64 = 0}}, {"col", MESH_ATTR_U64, {.u64 = 0}}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MeshRelationInput a = {domains[i], 1, 1, &label, &label, left[i]};
        const MeshRelationInput b = {domains[i], 1, 1, &label, &label, right[i]};
        const FaultInput input[] = {{"relation.chain@1", &a, sizeof a}, {"relation.chain@1", &b, sizeof b}};
        const PublicFaultCase cases[] = {
            {"S14.relation.compose.v1", "relation.chain@1", {&input[0], &input[1], NULL},
             {"relation.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S14.relation.power.v1", "relation.chain@1", {&input[0], NULL, NULL},
             {"relation.power", &exponent, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S14.relation.endpoint.v1", formats[i], {&input[0], NULL, NULL},
             {"relation.endpoint", position, 2}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S14.relation.endpoint.v1", "relation.chain@1", {&input[0], NULL, NULL},
             {"relation.endpoint", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_ALIAS},
        };
        checked += sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t check_tropical_allocations(void)
{
    const uint64_t axes[] = {7, 33}, shape[] = {2, 2}, point[] = {0, 1};
    const int64_t integers[] = {2, 3, 1, -1, 0, 2, 0, -2};
    const bool flags[] = {false, false, false, false, true, false, false, false};
    const uint32_t one = 1, two = 2, three = 3, magnitude[] = {3, 0, 1};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput wide = {.numerator = {-1, 3, magnitude}, .denominator = {1, 1, &three}};
    const MeshNumberInput infinity = {.positive_infinity = true};
    const MeshNumberInput rationals[] = {wide, half, unit, wide, infinity, zero, half, wide};
    const MeshTropicalI64Input i_model = {{axes, shape, 2, 2, integers, 8}, flags, 8};
    const MeshCpInput q_model = {MESH_DOMAIN_MINPLUS, axes, shape, 2, 2, rationals, 8};
    const FaultInput inputs[] = {{"function.cp_tropical@1", &i_model, sizeof i_model},
                                  {"function.cp_tropical@1", &q_model, sizeof q_model}};
    const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 2}}};
    const MeshAttr minimum = {"mode", MESH_ATTR_STRING, {.string = "min"}},
                   witness = {"mode", MESH_ATTR_STRING, {.string = "min_with_witness"}};
    const MeshAttr select[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes + 1, 1}}},
                               {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point + 1, 1}}}};
    const MeshAttr identity[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {NULL, 0}}},
                                  {"indices", MESH_ATTR_U64_LIST, {.u64_list = {NULL, 0}}}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        const PublicFaultCase cases[] = {
            {"S34.tropical.evaluate.v1", "scalar.minplus@1", {&inputs[i], NULL, NULL},
             {"function.evaluate", &indices, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.extrema.v1", "scalar.minplus@1", {&inputs[i], NULL, NULL},
             {"function.extrema", &minimum, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.extrema.v1", "tuple@1", {&inputs[i], NULL, NULL},
             {"function.extrema", &witness, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.condition.v1", "function.cp_tropical@1", {&inputs[i], NULL, NULL},
             {"function.condition", select, 2}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.condition.v1", "function.cp_tropical@1", {&inputs[i], NULL, NULL},
             {"function.condition", identity, 2}, MESH_PRECISION_EXACT, PUBLIC_ALIAS},
        };
        checked += sweep_public_faults(&inputs[i], 1, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

typedef struct {
    FaultInput input;
    const char *target;
    const MeshAttr *attrs;
    size_t attr_count, bytes;
} ExportFaultCase;

static size_t run_export_fault(const ExportFaultCase *test, size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *marker = NULL;
    MeshBlob original = {0};
    const int64_t value = -109;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, test->input.format, test->input.data, test->input.size, &source) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.i64@1", &value, sizeof value, &marker) == MESH_OK);
    assert(mesh_value_export(ctx, marker, "array/row-major-i64", NULL, 0, &original) == MESH_OK);
    mesh_value_release(marker);
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t start = allocator.calls;
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshBlob result = original;
    const MeshApiStatus status = mesh_value_export(ctx, source, test->target, test->attrs, test->attr_count, &result);
    const size_t allocations = allocator.calls - start;
    if (fail_on) {
        if (status != MESH_NOMEM)
            fprintf(stderr, "%s %s fault %zu returned %s\n", test->input.format, test->target, fail_on,
                    mesh_status_string(status));
        assert(status == MESH_NOMEM && allocations >= fail_on);
        assert(result.data == original.data && result.size == original.size && result._owned == original._owned);
    } else {
        if (status != MESH_OK)
            fprintf(stderr, "%s %s export returned %s\n", test->input.format, test->target, mesh_status_string(status));
        assert(status == MESH_OK && result.data != original.data && result.size == test->bytes);
        mesh_blob_release(ctx, &result);
        MeshContext *foreign = NULL;
        assert(mesh_context_create(NULL, &foreign) == MESH_OK);
        result = original;
        assert(mesh_value_export(foreign, source, test->target, test->attrs, test->attr_count, &result) == MESH_INVALID);
        assert(result.data == original.data && result.size == original.size && result._owned == original._owned);
        assert(mesh_context_destroy(foreign) == MESH_OK);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes);
    assert(after.emitted_bytes == before.emitted_bytes + (fail_on ? 0 : test->bytes));
    assert(after.charged_work > before.charged_work);
    mesh_blob_release(ctx, &original);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static size_t check_bounded_output_allocations(void)
{
    const uint32_t one = 1, two = 2, magnitude[] = {9, 1, 1}, denominator[] = {13, 0, 1};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput wide = {.numerator = {-1, 3, magnitude}, .denominator = {1, 3, denominator}};
    const MeshNumberInput rationals[] = {wide, half};
    const MeshNumberInput integers[] = {{.numerator = {-1, 1, &one}}, {.numerator = {1, 1, &two}}};
    const MeshNumericVectorInput q_vector = {MESH_DOMAIN_Q, 2, NULL, rationals};
    const MeshNumericVectorInput z_vector = {MESH_DOMAIN_Z, 2, NULL, integers};
    const uint64_t ids[] = {31, 2}, dims[] = {2, 3}, ranks[] = {1, 2, 1};
    const int64_t factors[] = {2, -1, 3, 4, -2, 1, 2, 0, -3, 5};
    const int64_t cores[] = {1, 0, 0, 1, 6, 5, 1, -3, -10, 12};
    const MeshCpI64Input cp = {ids, dims, 2, 2, factors, 10};
    const MeshTtI64Input tt = {ids, dims, ranks, 2, cores, 10};
    const MeshCpInput q_cp = {MESH_DOMAIN_Q, ids, dims, 1, 1, rationals, 2};
    const int64_t scalar = -16;
    const MeshAttr rounding = {"rounding", MESH_ATTR_STRING, {.string = "nearest-even"}};
    const MeshAttr block_i64[] = {{"offset", MESH_ATTR_U64, {.u64 = 2}}, {"length", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshAttr block_f64[] = {{"offset", MESH_ATTR_U64, {.u64 = 0}}, {"length", MESH_ATTR_U64, {.u64 = 2}}, rounding};
    const ExportFaultCase exports[] = {
        {{"scalar.i64@1", &scalar, sizeof scalar}, "array/row-major-i64", NULL, 0, sizeof(int64_t)},
        {{"scalar.rational@1", &wide, sizeof wide}, "array/row-major-f64", &rounding, 1, sizeof(double)},
        {{"vector.number@1", &z_vector, sizeof z_vector}, "array/row-major-i64", NULL, 0, 2 * sizeof(int64_t)},
        {{"vector.number@1", &q_vector, sizeof q_vector}, "array/row-major-f64", &rounding, 1, 2 * sizeof(double)},
        {{"function.cp@1", &cp, sizeof cp}, "array/row-major-i64", block_i64, 2, 3 * sizeof(int64_t)},
        {{"function.cp@1", &q_cp, sizeof q_cp}, "array/row-major-f64", block_f64, 3, 2 * sizeof(double)},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof exports / sizeof *exports; ++i) {
        const size_t count = run_export_fault(&exports[i], 0);
        assert(count > 0);
        for (size_t fault = 1; fault <= count; ++fault)
            run_export_fault(&exports[i], fault);
        checked += count;
    }
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2}, points[] = {1, 2, 0, 1, 0, 1};
    const MeshAttr tile[] = {{"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts, 2}}},
                             {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {sizes, 2}}}};
    const MeshAttr projected_tile[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids, 1}}},
                                       {"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts + 1, 1}}},
                                       {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {sizes, 1}}}};
    const MeshAttr sampling[] = {{"points", MESH_ATTR_U64_LIST, {.u64_list = {points, 6}}},
                                 {"count", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshRequest requests[] = {{"field.materialize_tile", tile, 2},
                                    {"field.materialize_projected_tile", projected_tile, 3},
                                    {"field.sample_points", sampling, 2}};
    const FaultInput fields[] = {{"function.cp@1", &cp, sizeof cp}, {"function.tt@1", &tt, sizeof tt}};
    const char *pins[][3] = {{"S49.field.cp.tile.v1", "S49.field.cp.projected_tile.v1", "S49.field.cp.sample_points.v1"},
                             {"S49.field.tt.tile.v1", "S49.field.tt.projected_tile.v1", "S49.field.tt.sample.v1"}};
    for (size_t i = 0; i < sizeof fields / sizeof *fields; ++i)
        for (size_t j = 0; j < sizeof requests / sizeof *requests; ++j) {
            const FaultOperation op = {pins[i][j], requests[j].operation_id, "vector.number@1",
                                       NO_SECOND_OPERAND, MESH_DOMAIN_Z};
            checked += sweep_pinned_request(&fields[i], NULL, &op, &requests[j], true, true);
        }
    return checked;
}

static size_t check_tensor_bridge_allocations(void)
{
    const uint64_t ids[] = {7, 33, 12}, dual[] = {101, 4, 5};
    const uint64_t dims[] = {2, 2, 2}, rows[] = {1, 1, 1};
    const uint32_t one = 1, two = 2, three = 3, magnitude[] = {5, 0, 1};
    const MeshNumberInput half = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput wide = {.numerator = {1, 3, magnitude}, .denominator = {1, 1, &three}};
    const MeshNumberInput entries[] = {wide, half, half, wide, wide, half, half, wide, wide, half, half, wide};
    const MeshCpInput cp[] = {{MESH_DOMAIN_Q, ids, dims, 3, 2, entries, 12},
                              {MESH_DOMAIN_Q, ids, dims, 1, 2, entries, 4}};
    const MeshKroneckerInput kron[] = {{MESH_DOMAIN_Q, dual, ids, rows, dims, 3, 2, entries, 12},
                                       {MESH_DOMAIN_Q, dual, ids, rows, dims, 1, 2, entries, 4}};
    const FaultOperation b05 = {"B05.cp_to_tt.v1", "convert.tt", "function.tt@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q};
    const FaultOperation b06 = {"B06.kronecker_to_mpo.v1", "convert.mpo", "linear.mpo@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q};
    size_t checked = 0;
    for (size_t i = 0; i < 2; ++i) {
        const FaultInput cp_input = {"function.cp@1", &cp[i], sizeof cp[i]};
        const FaultInput kron_input = {"linear.kronecker_sum@1", &kron[i], sizeof kron[i]};
        checked += sweep_import(&cp_input);
        checked += sweep_import(&kron_input);
        checked += sweep_pinned_operations(&cp_input, NULL, &b05, 1, NULL, true);
        checked += sweep_pinned_operations(&kron_input, NULL, &b06, 1, NULL, true);
    }
    return checked;
}
