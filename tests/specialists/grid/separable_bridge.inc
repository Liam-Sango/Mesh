static void check_separable_field_bridge(void)
{
    const MeshNumberInput factors[] = {
        {.numerator = {-1, 1, &one}}, {.numerator = {1, 1, &two}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &four}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 1, &four}},
        {.numerator = {1, 1, &two}},
    };
    const MeshCpInput input = {MESH_DOMAIN_Q, grid_ids, grid_dims, GRID_AXES, 1, factors, 5};
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *cp = import(ctx, "function.cp@1", &input, sizeof input);
    const MeshSeparableFieldInput typed = {cp};
    MeshValue *field = NULL;
    assert(mesh_fields_field(ctx, &typed, &field) == MESH_OK);
    MeshValue *unchanged = field;
    assert(mesh_fields_field(foreign, &typed, &unchanged) == MESH_INVALID && unchanged == field);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    const MeshCpInput line_input = {MESH_DOMAIN_Q, grid_ids, grid_dims, 1, 1, factors, 2};
    MeshValue *line = import(ctx, "function.cp@1", &line_input, sizeof line_input);
    const int64_t ints[] = {1, 2, 3, 4, 5};
    const MeshCpI64Input integer_input = {grid_ids, grid_dims, GRID_AXES, 1, ints, 5};
    MeshValue *integer = import(ctx, "function.cp@1", &integer_input, sizeof integer_input);
    const MeshSeparableFieldInput bad[] = {{line}, {integer}};
    for (size_t i = 0; i < 2; ++i)
        assert(mesh_fields_field(ctx, &bad[i], &unchanged) == MESH_INVALID && unchanged == field);
    mesh_value_release(integer);
    mesh_value_release(line);
    mesh_value_release(cp);
    const MeshValue *in[] = {field};
    const MeshRequest convert = {.operation_id = "convert.cp"};
    MeshValue *alias = NULL;
    assert(mesh_call_specialist(ctx, "B10.separable.cp.v1", &convert, in, 1, NULL, &alias) == MESH_OK && alias == cp);
    mesh_value_release(field);
    const int64_t dense[] = {-1, 3, -8, 2, -6, 16};
    uint64_t point[2];
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    for (size_t i = 0; i < GRID_CELLS; ++i) {
        point[0] = i / 3;
        point[1] = i % 3;
        MeshValue *value = call(ctx, "function.evaluate", &at, alias, NULL);
        check_dyadic(ctx, value, dense[i]);
        mesh_value_release(value);
    }
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle B10.separable.cp.v1 inputs=4 domain=4 case=signed-rational-field-table checks=6");
}

typedef struct { size_t calls, fail_at, live; } BridgeAllocator;

static void *bridge_alloc(void *user, size_t bytes)
{
    BridgeAllocator *allocator = user;
    if (++allocator->calls == allocator->fail_at) return NULL;
    void *result = malloc(bytes);
    if (result) ++allocator->live;
    return result;
}

static void bridge_free(void *user, void *data)
{
    BridgeAllocator *allocator = user;
    if (data) {
        assert(allocator->live);
        --allocator->live;
        free(data);
    }
}

static void *bridge_realloc(void *user, void *data, size_t bytes)
{
    BridgeAllocator *allocator = user;
    if (!data) return bridge_alloc(user, bytes);
    if (++allocator->calls == allocator->fail_at) return NULL;
    if (bytes) return realloc(data, bytes);
    bridge_free(user, data);
    return NULL;
}

static MeshContext *bridge_context(BridgeAllocator *allocator)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){allocator, bridge_alloc, bridge_realloc, bridge_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    return ctx;
}

static void check_bridge_fault(MeshContext *ctx, BridgeAllocator *allocator, size_t live, MeshAccounting before,
                               MeshApiStatus status, MeshValue *output, const MeshValue *marker, const char *operation)
{
    allocator->fail_at = 0;
    if (status != MESH_NOMEM)
        fprintf(stderr, "%s with injected allocation failure: %s (%s)\n", operation,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(status == MESH_NOMEM && output == marker && allocator->live == live);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
}

static size_t sweep_bridge_import(MeshContext *ctx, BridgeAllocator *allocator, const char *format,
                                  const void *input, size_t size, MeshValue *marker)
{
    const size_t start = allocator->calls;
    MeshValue *value = import(ctx, format, input, size);
    const size_t count = allocator->calls - start;
    mesh_value_release(value);
    assert(count > 0);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        allocator->fail_at = allocator->calls + fault;
        value = marker;
        const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &value);
        check_bridge_fault(ctx, allocator, live, before, status, value, marker, format);
    }
    return count;
}

static size_t sweep_operands(MeshContext *ctx, BridgeAllocator *allocator, const char *implementation,
                             const MeshRequest *request, const MeshValue *const *in, size_t n,
                             const MeshPolicy *policy, MeshValue **successful)
{
    const size_t start = allocator->calls;
    MeshValue *value = NULL;
    assert(mesh_call_specialist(ctx, implementation, request, in, n, policy, &value) == MESH_OK);
    const size_t count = allocator->calls - start;
    assert(count > 0);
    if (successful) *successful = value;
    else mesh_value_release(value);
    for (size_t fault = 1; fault <= count; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        allocator->fail_at = allocator->calls + fault;
        value = (MeshValue *)in[0];
        const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, in, n, policy, &value);
        check_bridge_fault(ctx, allocator, live, before, status, value, in[0], implementation);
    }
    return count;
}

static size_t sweep_bridge_call(MeshContext *ctx, BridgeAllocator *allocator, const char *implementation,
                                const MeshRequest *request, MeshValue *input, const MeshPolicy *policy,
                                MeshValue **successful)
{
    const MeshValue *in[] = {input};
    return sweep_operands(ctx, allocator, implementation, request, in, 1, policy, successful);
}

enum { FILTER_AXES = 3, FILTER_TAPS = 4, FILTER_CELLS = 12, FILTER_FACTORS = 14 };
static const uint64_t filter_ids[] = {27, 4, 109}, filter_dims[] = {2, 3, 2};
static const int64_t filter_offsets[FILTER_AXES][FILTER_TAPS] = {{-3, 0, 0, 1}, {-1, 0, 2, 5}, {-1, 0, 1, 3}};
