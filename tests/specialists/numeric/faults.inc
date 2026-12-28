static void *analytic_alloc(void *state, size_t bytes)
{
    AnalyticFault *fault = state;
    if (++fault->requests == fault->fail_on)
        return NULL;
    void *result = malloc(bytes);
    assert(result != NULL);
    ++fault->outstanding;
    return result;
}

static void *analytic_realloc(void *state, void *allocation, size_t bytes)
{
    if (!allocation)
        return analytic_alloc(state, bytes);
    AnalyticFault *fault = state;
    if (++fault->requests == fault->fail_on)
        return NULL;
    void *result = realloc(allocation, bytes);
    assert(result != NULL);
    return result;
}

static void analytic_free(void *state, void *allocation)
{
    AnalyticFault *fault = state;
    assert(allocation != NULL && fault->outstanding);
    --fault->outstanding;
    free(allocation);
}

typedef struct {
    const char *format;
    const void *data;
    size_t size;
} AnalyticInput;

static size_t analytic_import_faults(MeshContext *ctx, AnalyticFault *fault, const AnalyticInput *schema,
                                    MeshValue *sentinel)
{
    const size_t initial = fault->requests, occupied = fault->outstanding;
    MeshValue *value = numeric_value(ctx, schema->format, schema->data, schema->size);
    const size_t count = fault->requests - initial;
    mesh_value_release(value);
    assert(count > 0 && fault->outstanding == occupied);
    for (size_t i = 1; i <= count; ++i) {
        fault->fail_on = fault->requests + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        numeric_bad_import(ctx, schema->format, schema->data, schema->size, sentinel, MESH_NOMEM);
        assert(fault->requests >= fault->fail_on && fault->outstanding == occupied &&
               mesh_context_usage(ctx).charged_work > work);
        fault->fail_on = 0;
    }
    return count;
}

typedef struct {
    const char *implementation;
    MeshRequest request;
    AnalyticInput first, second;
    const MeshPolicy *policy;
} AnalyticCase;

static size_t analytic_route_faults(const AnalyticCase *test, size_t *imports)
{
    AnalyticFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, analytic_alloc, analytic_realloc, analytic_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *a = numeric_value(ctx, test->first.format, test->first.data, test->first.size);
    MeshValue *b = test->second.format ? numeric_value(ctx, test->second.format, test->second.data, test->second.size) : NULL;
    if (imports)
        *imports += analytic_import_faults(ctx, &fault, &test->first, a);
    const MeshValue *args[] = {a, b};
    const size_t inputs = b ? 2 : 1, initial = fault.requests, occupied = fault.outstanding;
    MeshValue *result = numeric_call(ctx, test->implementation, &test->request, args, inputs, test->policy);
    const size_t count = fault.requests - initial;
    mesh_value_release(result);
    assert(count > 0 && fault.outstanding == occupied);
    for (size_t i = 1; i <= count; ++i) {
        fault.fail_on = fault.requests + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        numeric_rejected(ctx, test->implementation, &test->request, args, inputs, test->policy, a, MESH_NOMEM);
        assert(fault.requests >= fault.fail_on && fault.outstanding == occupied &&
               mesh_context_usage(ctx).charged_work > work);
        fault.fail_on = 0;
    }
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.outstanding == 0);
    return count;
}

static void analytic_allocation_sweeps(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0}, half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          third = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput q_nodes[] = {zero, half}, q_values[] = {third, half};
    const MeshNumberInput i_nodes[] = {{.interval = {-0.5, -0.25}}, {.interval = {0.5, 0.75}}},
                          i_values[] = {{.interval = {-0.25, 0.125}}, {.interval = {0.5, 0.5}}};
    const MeshNumericVectorInput qx = {MESH_DOMAIN_Q, 2, NULL, q_nodes}, qy = {MESH_DOMAIN_Q, 2, NULL, q_values};
    const MeshNumericVectorInput ix = {MESH_DOMAIN_INTERVAL, 2, NULL, i_nodes},
                                 iy = {MESH_DOMAIN_INTERVAL, 2, NULL, i_values};
    const MeshNewtonPolynomialInput q_model = {MESH_DOMAIN_Q, 2, q_nodes, q_values};
    const MeshNewtonPolynomialInput i_model = {MESH_DOMAIN_INTERVAL, 2, i_nodes, i_values};
    const MeshInterval i_point = {0, 0.125};
    const uint32_t samples[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    const MeshModularSignalInput direct = {8, samples}, long_conv = {9, samples};
    const AnalyticInput qxs = {"vector.number@1", &qx, sizeof qx}, qys = {"vector.number@1", &qy, sizeof qy};
    const AnalyticInput ixs = {"vector.number@1", &ix, sizeof ix}, iys = {"vector.number@1", &iy, sizeof iy};
    const AnalyticInput qp = {"polynomial.newton@1", &q_model, sizeof q_model},
                        ip = {"polynomial.newton@1", &i_model, sizeof i_model};
    const AnalyticInput q_t = {"scalar.rational@1", &half, sizeof half},
                        i_t = {"scalar.interval@1", &i_point, sizeof i_point};
    const AnalyticInput short_signal = {"signal.modular@1", &direct, sizeof direct},
                        longer_signal = {"signal.modular@1", &long_conv, sizeof long_conv};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest monomial = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest ntt = {.operation_id = "spectral.ntt"};
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest intt = {"spectral.ntt", &inverse, 1};
    const MeshRequest convolve = {.operation_id = "signal.convolve"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const AnalyticCase cases[] = {
        {"S40.interpolate.v1", interpolate, qxs, qys, NULL},
        {"S40.interpolate.v1", interpolate, ixs, iys, &enclosed},
        {"S40.evaluate.v1", evaluate, qp, q_t, NULL},
        {"S40.evaluate.interval.v1", evaluate, ip, i_t, &enclosed},
        {"S40.monomial.v1", monomial, qp, {0}, NULL},
        {"S40.monomial.v1", monomial, ip, {0}, &enclosed},
        {"S41.ntt.v1", ntt, short_signal, {0}, NULL},
        {"S41.ntt.v1", intt, short_signal, {0}, NULL},
        {"S41.convolve.v1", convolve, short_signal, short_signal, NULL},
        {"S41.convolve.v1", convolve, longer_signal, short_signal, NULL},
    };
    size_t routes = 0, imports = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        routes += analytic_route_faults(&cases[i], i == 2 || i == 3 || i == 6 ? &imports : NULL);
    printf("Interpolation and NTT allocation faults passed (%zu import and %zu route allocations).\n", imports, routes);
}
