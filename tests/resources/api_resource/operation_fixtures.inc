typedef struct {
    const char *format;
    const void *data;
    size_t size;
} FaultInput;

typedef enum { NO_SECOND_OPERAND, SECOND_MATRIX, SECOND_VECTOR } FaultOperands;

typedef struct {
    const char *implementation, *operation, *result_format;
    FaultOperands operands;
    MeshDomain result_domain;
} FaultOperation;

static void check_foreign_operands(MeshContext *ctx, const FaultInput *input,
                                   const MeshNumericVectorInput *rhs, const FaultOperation *operation,
                                   const MeshRequest *request, const MeshValue *const args[2],
                                   size_t n, const MeshPolicy *policy, MeshValue *original)
{
    MeshContext *other = NULL;
    MeshValue *source = NULL, *vector = NULL;
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    assert(mesh_value_import(other, input->format, input->data, input->size, &source) == MESH_OK);
    if (operation->operands == SECOND_VECTOR)
        assert(mesh_value_import(other, "vector.number@1", rhs, sizeof *rhs, &vector) == MESH_OK);
    const MeshValue *foreign[] = {source, vector ? vector : source};
    const MeshAccounting before = mesh_context_usage(ctx);
    for (size_t i = 0; i < n; ++i) {
        const MeshValue *mixed[] = {args[0], args[1]};
        mixed[i] = foreign[i];
        MeshValue *result = original;
        assert(mesh_call_specialist(ctx, operation->implementation, request, mixed, n, policy,
                                    &result) == MESH_INVALID);
        assert(result == original);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(vector);
    mesh_value_release(source);
    assert(mesh_context_destroy(other) == MESH_OK);
}

static size_t run_pinned_operation(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                   const FaultOperation *operation, const MeshRequest *request,
                                   bool explicit_output, size_t fail_on, bool foreign_guards)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *vector = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, input->format, input->data, input->size, &source) == MESH_OK);
    if (operation->operands == SECOND_VECTOR)
        assert(mesh_value_import(ctx, "vector.number@1", rhs, sizeof *rhs, &vector) == MESH_OK);
    const MeshValue *args[] = {source, vector ? vector : source};
    const size_t n = operation->operands == NO_SECOND_OPERAND ? 1 : 2;
    MeshPolicy policy = mesh_policy_default();
    if (operation->result_domain == MESH_DOMAIN_INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    if (explicit_output) {
        policy.compact_only = false;
        policy.allow_dense = true;
    }
    const size_t start = allocator.calls;
    const MeshAccounting before = mesh_context_usage(ctx);
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = source;
    const MeshApiStatus status = mesh_call_specialist(ctx, operation->implementation, request, args, n, &policy,
                                                     &result);
    const size_t allocations = allocator.calls - start;
    if (fail_on) {
        if (status != MESH_NOMEM || result != source)
            fprintf(stderr, "%s fault %zu returned %s\n", operation->implementation, fail_on, mesh_status_string(status));
        assert(status == MESH_NOMEM && result == source && allocations >= fail_on);
    } else {
        if (status != MESH_OK)
            fprintf(stderr, "%s returned %s (%s)\n", operation->implementation, mesh_status_string(status),
                    mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK && result != source);
        MeshValueInfo info;
        assert(mesh_value_describe(result, &info) == MESH_OK);
        assert(!strcmp(info.format_id, operation->result_format) && info.domain == operation->result_domain &&
               info.guarantee == policy.precision);
        mesh_value_release(result);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes);
    if (!fail_on && explicit_output)
        assert(after.emitted_bytes > before.emitted_bytes);
    else
        assert(after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work > before.charged_work);
    if (!fail_on && foreign_guards)
        check_foreign_operands(ctx, input, rhs, operation, request, args, n, &policy, source);
    mesh_value_release(vector);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static size_t sweep_import(const FaultInput *input)
{
    const size_t allocations = run_faulted_import(input->format, input->data, input->size, 0);
    assert(allocations > 0);
    for (size_t fault = 1; fault <= allocations; ++fault)
        run_faulted_import(input->format, input->data, input->size, fault);
    return allocations;
}

static size_t sweep_pinned_request(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                   const FaultOperation *operation, const MeshRequest *request,
                                   bool explicit_output, bool foreign_guards)
{
    const size_t allocations = run_pinned_operation(input, rhs, operation, request, explicit_output, 0, foreign_guards);
    assert(allocations > 0);
    for (size_t fault = 1; fault <= allocations; ++fault)
        run_pinned_operation(input, rhs, operation, request, explicit_output, fault, false);
    return allocations;
}

static void check_pinned_operation_budgets(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                          const FaultOperation *op, const MeshRequest *request);

static size_t sweep_pinned_operations(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                      const FaultOperation *ops, size_t length, const MeshAttr *attr,
                                      bool foreign_guards)
{
    size_t checked = 0;
    for (size_t i = 0; i < length; ++i) {
        const MeshRequest request = {ops[i].operation, attr, attr ? 1 : 0};
        checked += sweep_pinned_request(input, rhs, &ops[i], &request, false, foreign_guards);
        check_pinned_operation_budgets(input, rhs, &ops[i], &request);
    }
    return checked;
}

static size_t check_grouped_allocations(void)
{
    const MeshAxisGroup groups[] = {{8, 2, 2}, {30, 1, 3}};
    const uint64_t multiplicities[] = {1, 1, 0, 1, 0};
    const MeshAttr counts = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {multiplicities, 5}}};
    const uint32_t magnitudes[] = {1, 2, 0, 3, 1}, one = 1, two = 2;
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_BOOL, MESH_DOMAIN_INTERVAL};
    const char *results[] = {"scalar.bigint@1", "scalar.natural@1", "scalar.rational@1", "scalar.bool@1",
                             "scalar.interval@1"};
    size_t checked = 0, imports = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MeshDomain domain = domains[i];
        MeshNumberInput coefficients[5] = {0};
        for (size_t f = 0; f < sizeof coefficients / sizeof *coefficients; ++f) {
            const uint32_t *magnitude = domain == MESH_DOMAIN_BOOL ? &one : magnitudes + f;
            const int sign = f == 0 && (domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_Q) ? -1 : 1;
            if (magnitudes[f])
                coefficients[f].numerator = (MeshIntegerInput){sign, 1, magnitude};
            if (domain == MESH_DOMAIN_Q && magnitudes[f])
                coefficients[f].denominator = (MeshIntegerInput){1, 1, &two};
            if (domain == MESH_DOMAIN_INTERVAL)
                coefficients[f].interval = (MeshInterval){(double)magnitudes[f], (double)magnitudes[f] + 0.25};
        }
        const MeshGroupedProductInput schema = {domain, groups, 2, coefficients, 5};
        const FaultInput input = {"function.grouped_product@1", &schema, sizeof schema};
        const FaultOperation reductions[] = {
            {"S16.grouped.sum.v1", "function.sum", results[i], NO_SECOND_OPERAND, domain},
            {"S16.grouped.contract.v1", "function.contract", results[i], SECOND_MATRIX, domain},
        };
        const FaultOperation evaluate = {"S16.grouped.evaluate_counts.v1", "function.evaluate_counts",
                                         results[i], NO_SECOND_OPERAND, domain};
        imports += sweep_import(&input);
        checked += sweep_pinned_operations(&input, NULL, reductions, 2, NULL, true);
        checked += sweep_pinned_operations(&input, NULL, &evaluate, 1, &counts, true);
    }
    printf("Grouped products passed %zu import and %zu route allocation failures across 15 route and domain pairs.\n",
           imports, checked);
    return imports + checked;
}

static size_t check_scalar_promotion_allocations(void)
{
    const uint32_t magnitude[] = {9, 1, 1, 1}, divisor[] = {3, 0, 1};
    const MeshNumberInput integer = {.numerator = {-1, 4, magnitude}};
    const MeshNumberInput natural = {.numerator = {1, 4, magnitude}};
    const MeshNumberInput rational = {.numerator = {-1, 4, magnitude}, .denominator = {1, 3, divisor}};
    const int64_t small = INT64_MIN;
    const FaultInput inputs[] = {{"scalar.bigint@1", &integer, sizeof integer},
                                  {"scalar.natural@1", &natural, sizeof natural},
                                  {"scalar.i64@1", &small, sizeof small},
                                  {"scalar.rational@1", &rational, sizeof rational}};
    const FaultOperation exact[] = {
        {"S08.rational.bigint.v1", "convert.rational", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
        {"S08.rational.natural.v1", "convert.rational", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
        {"S08.rational.i64.v1", "convert.rational", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
    };
    const FaultOperation enclosed[] = {
        {"S08.interval.bigint.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
        {"S08.interval.natural.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
        {"S08.interval.i64.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
        {"S08.interval.rational.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        checked += sweep_import(&inputs[i]);
        checked += sweep_pinned_operations(&inputs[i], NULL, &enclosed[i], 1, NULL, true);
    }
    for (size_t i = 0; i < sizeof exact / sizeof *exact; ++i)
        checked += sweep_pinned_operations(&inputs[i], NULL, &exact[i], 1, NULL, true);
    return checked;
}

static size_t check_small_system_allocations(void)
{
    const uint32_t one = 1, two = 2, three = 3, limbs[] = {1, 0, 1}, doubled[] = {2, 0, 2};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput big = {.numerator = {1, 3, limbs}}, big2 = {.numerator = {1, 3, doubled}};
    const MeshNumberInput a0[] = {zero, twice, unit, zero}, u[] = {twice, zero}, v[] = {unit, unit};
    const MeshNumberInput w[] = {zero, unit}, x0[] = {unit, big}, f[] = {big2, unit};
    const MeshWoodburyInput wood = {MESH_DOMAIN_Q, 2, 1, a0, u, v, &unit, f, w, x0};
    const MeshNumberInput third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput observation[] = {third, big};
    const MeshNumericVectorInput q_observer = {MESH_DOMAIN_Q, 2, NULL, observation};
    const MeshNumberInput enclosed_observation[] = {{.interval = {0.25, 0.5}}, {.interval = {-1.25, -1}}};
    const MeshNumericVectorInput i_observer = {MESH_DOMAIN_INTERVAL, 2, NULL, enclosed_observation};
    const MeshNumberInput design_u[] = {unit, twice}, design_v[] = {unit, {.numerator = {-1, 1, &one}}, twice};
    const MeshNumberInput responses[] = {{.numerator = {1, 3, limbs}, .denominator = {1, 1, &three}},
                                         {.numerator = {1, 3, doubled}, .denominator = {1, 1, &three}}};
    const MeshRidgeDesignInput ridge_q = {MESH_DOMAIN_Q, 2, 3, 1, design_u, design_v, responses, unit};
    const MeshNumberInput rational_weights[] = {responses[0], {.numerator = {-1, 3, limbs}}, responses[1]};
    const MeshNumericVectorInput q_weights = {MESH_DOMAIN_Q, 3, NULL, rational_weights};
    const MeshNumberInput iu[] = {{.interval = {1, 1.125}}, {.interval = {2, 2.125}}};
    const MeshNumberInput iv[] = {{.interval = {1, 1}}, {.interval = {-1, -1}}, {.interval = {2, 2}}};
    const MeshRidgeDesignInput ridge_interval = {MESH_DOMAIN_INTERVAL, 2, 3, 1, iu, iv, iu,
                                                  {.interval = {0.5, 0.75}}};
    const MeshNumberInput fixed[] = {{.interval = {0.375, 0.5}}, {.interval = {-0.5, -0.375}}, {.interval = {1, 1}}};
    const MeshNumericVectorInput i_weights = {MESH_DOMAIN_INTERVAL, 3, NULL, fixed};
    const struct {
        FaultInput model;
        const MeshNumericVectorInput *rhs;
        FaultOperation ops[2];
    } cases[] = {
        {{"system.woodbury@1", &wood, sizeof wood}, &q_observer,
         {{"S28.solve.v1", "system.solve_updated", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
          {"S28.observe.v1", "system.observe", "scalar.rational@1", SECOND_VECTOR, MESH_DOMAIN_Q}}},
        {{"system.woodbury@1/enclosed-input", &wood, sizeof wood}, &i_observer,
         {{"S28.solve.v1", "system.solve_updated", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
          {"S28.observe.interval.v1", "system.observe", "scalar.interval@1", SECOND_VECTOR, MESH_DOMAIN_INTERVAL}}},
        {{"linear.design_low_rank@1", &ridge_q, sizeof ridge_q}, &q_weights,
         {{"S50.ridge.v1", "optimization.ridge_solve", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
          {"S50.loss.v1", "optimization.loss", "scalar.rational@1", SECOND_VECTOR, MESH_DOMAIN_Q}}},
        {{"linear.design_low_rank@1", &ridge_interval, sizeof ridge_interval}, &i_weights,
         {{"S50.ridge.v1", "optimization.ridge_solve", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
          {"S50.loss.interval.v1", "optimization.loss", "scalar.interval@1", SECOND_VECTOR, MESH_DOMAIN_INTERVAL}}},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        checked += sweep_import(&cases[i].model);
        const FaultInput vector = {"vector.number@1", cases[i].rhs, sizeof *cases[i].rhs};
        checked += sweep_import(&vector);
        checked += sweep_pinned_operations(&cases[i].model, cases[i].rhs, cases[i].ops, 2, NULL, true);
    }
    return checked;
}

typedef enum { PUBLIC_DIRECT, PUBLIC_SUMMARY, PUBLIC_ALIAS } PublicBehavior;

typedef struct {
    const char *implementation, *result_format;
    const FaultInput *inputs[3];
    MeshRequest request;
    MeshPrecision precision;
    PublicBehavior behavior;
} PublicFaultCase;

static MeshApiStatus import_public_operand(MeshContext *ctx, const FaultInput *input, bool summarize,
                                           MeshValue **out)
{
    if (!summarize)
        return mesh_value_import(ctx, input->format, input->data, input->size, out);
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_value_import(ctx, input->format, input->data, input->size, &value);
    if (status != MESH_OK)
        return status;
    const MeshRequest request = {.operation_id = "dynamics.summarize"};
    const MeshValue *args[] = {value};
    status = mesh_call_specialist(ctx, "S06.summarize.v1", &request, args, 1, NULL, out);
    mesh_value_release(value);
    return status;
}

static MeshValue *public_fault_operand(MeshContext *ctx, const FaultInput *input, bool summarize)
{
    MeshValue *value = NULL;
    assert(import_public_operand(ctx, input, summarize, &value) == MESH_OK);
    return value;
}

static size_t run_public_fault(const PublicFaultCase *test, size_t fail_on, size_t work_limit,
                               MeshApiStatus expected, size_t *total_work)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    config.budget.work_units = work_limit ? work_limit : SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *inputs[3] = {0};
    const MeshValue *args[3] = {0};
    size_t n = 0;
    for (; n < 3 && test->inputs[n]; ++n) {
        inputs[n] = public_fault_operand(ctx, test->inputs[n], n == 0 && test->behavior == PUBLIC_SUMMARY);
        args[n] = inputs[n];
    }
    MeshValue *left = inputs[0];
    MeshPolicy policy = mesh_policy_default();
    policy.precision = test->precision;
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t start = allocator.calls;
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = left;
    const MeshApiStatus status = mesh_call_specialist(ctx, test->implementation, &test->request, args, n,
                                                     &policy, &result);
    const size_t allocations = allocator.calls - start;
    if (status != expected)
        fprintf(stderr, "%s at fault %zu, work %zu returned %s (%s)\n", test->implementation, fail_on, work_limit,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == expected);
    if (status == MESH_OK) {
        MeshValueInfo info;
        assert((result == left) == (test->behavior == PUBLIC_ALIAS));
        assert(mesh_value_describe(result, &info) == MESH_OK);
        assert(!strcmp(info.format_id, test->result_format) && info.guarantee == test->precision);
        mesh_value_release(result);
    } else {
        assert(result == left);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes);
    assert(after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    if (total_work) {
        *total_work = after.charged_work;
        MeshContext *other = NULL;
        MeshConfig other_config = mesh_config_default();
        other_config.budget.work_units = SIZE_MAX;
        assert(mesh_context_create(&other_config, &other) == MESH_OK);
        for (size_t i = 0; i < n; ++i) {
            MeshValue *foreign = public_fault_operand(other, test->inputs[i], i == 0 && test->behavior == PUBLIC_SUMMARY);
            const MeshValue *mixed[] = {args[0], args[1], args[2]};
            mixed[i] = foreign;
            result = left;
            assert(mesh_call_specialist(ctx, test->implementation, &test->request, mixed, n, &policy,
                                        &result) == MESH_INVALID);
            assert(result == left && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(foreign);
        }
        assert(mesh_context_destroy(other) == MESH_OK);
    }
    for (size_t i = 0; i < n; ++i) mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

typedef enum { PUBLIC_LIVE, PUBLIC_WORK } PublicBudgetKind;

static MeshApiStatus public_budget_trial(const PublicFaultCase *test, PublicBudgetKind kind, size_t limit,
                                        bool *reached_call)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    config.budget.work_units = kind == PUBLIC_WORK ? limit : SIZE_MAX;
    if (kind == PUBLIC_LIVE)
        config.budget.live_bytes = limit;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *inputs[3] = {0};
    const MeshValue *args[3] = {0};
    MeshApiStatus status = MESH_OK;
    size_t count = 0;
    for (; count < 3 && test->inputs[count]; ++count) {
        const MeshAccounting before = mesh_context_usage(ctx);
        status = import_public_operand(ctx, test->inputs[count], count == 0 && test->behavior == PUBLIC_SUMMARY,
                                       &inputs[count]);
        if (status != MESH_OK) {
            assert(inputs[count] == NULL && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            break;
        }
        args[count] = inputs[count];
    }
    if (reached_call)
        *reached_call = status == MESH_OK;
    if (status == MESH_OK) {
        MeshPolicy policy = mesh_policy_default();
        policy.precision = test->precision;
        MeshValue *out = inputs[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        status = mesh_call_specialist(ctx, test->implementation, &test->request, args, count, &policy, &out);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert((out == inputs[0]) == (test->behavior == PUBLIC_ALIAS));
            assert(mesh_value_describe(out, &info) == MESH_OK);
            assert(!strcmp(info.format_id, test->result_format) && info.guarantee == test->precision);
            mesh_value_release(out);
        } else {
            assert(out == inputs[0] && mesh_context_usage(ctx).charged_work >= before.charged_work);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    if (status != MESH_OK && status != MESH_BUDGET)
        fprintf(stderr, "%s at %s cap %zu returned %s (%s)\n", test->implementation,
                kind == PUBLIC_LIVE ? "live" : "work", limit,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK || status == MESH_BUDGET);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.peak_bytes <= config.budget.live_bytes && after.charged_work <= config.budget.work_units &&
           after.live_bytes == allocator.bytes);
    for (size_t i = 0; i < count; ++i)
        mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return status;
}
