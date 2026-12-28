static const uint64_t bdd_axes[] = {5, 8};
static const MeshBddNode bdd_nodes[] = {{1, 0, 1}, {0, 2, 1}};
static const MeshBddInput bdd_input = {2, 2, 3, bdd_axes, bdd_nodes};

static size_t run_bdd_operation(const MeshRequest *request, size_t operands, size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.robdd@1", &bdd_input, sizeof bdd_input, &value) == MESH_OK);
    const MeshValue *args[] = {value, value};
    const size_t start = allocator.calls;
    const MeshAccounting before = mesh_context_usage(ctx);
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = value;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S32", request, args, operands, NULL, &result);
    const size_t allocations = allocator.calls - start;
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == allocator.bytes && after.charged_work > before.charged_work);
    if (fail_on) {
        assert(status == MESH_NOMEM && result == value && after.live_bytes == before.live_bytes);
    } else {
        assert(status == MESH_OK && result != value);
        mesh_value_release(result);
    }
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static size_t check_bdd_allocations(void)
{
    const uint64_t point[] = {0, 1};
    const MeshAttr eval = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshAttr cond[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 8},
                             {.key = "value", .kind = MESH_ATTR_BOOL, .as.boolean = true}};
    const MeshRequest requests[] = {
        {"predicate.and", NULL, 0}, {"predicate.or", NULL, 0}, {"predicate.not", NULL, 0},
        {"function.condition", cond, 2}, {"function.evaluate", &eval, 1},
        {"constraints.count", NULL, 0}, {"constraints.witness", NULL, 0},
    };
    size_t checked = run_faulted_import("bool.robdd@1", &bdd_input, sizeof bdd_input, 0);
    assert(checked > 0);
    for (size_t fault = 1; fault <= checked; ++fault)
        run_faulted_import("bool.robdd@1", &bdd_input, sizeof bdd_input, fault);
    for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
        const size_t operands = i < 2 ? 2 : 1;
        const size_t count = run_bdd_operation(&requests[i], operands, 0);
        assert(count > 0);
        for (size_t fault = 1; fault <= count; ++fault)
            run_bdd_operation(&requests[i], operands, fault);
        checked += count;
    }
    return checked;
}

/* Check both sides of a capacity change. A failed growth must leave the
 * slot reusable, the caller's output untouched and every live byte owned. */
static void graph_growth(void)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){ &allocator, test_alloc, test_realloc, test_free };
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    size_t halfway = 0, peak = 0;
    for (size_t i = 0; i < 4096; ++i) {
        MeshNodeId id = UINT32_MAX;
        if (i == 2048) {
            MeshAccounting before = mesh_context_usage(ctx);
            halfway = before.charged_work;
            allocator.fail_on = allocator.calls + 1;
            assert(mesh_graph_input(graph, i, &id) == MESH_NOMEM);
            assert(id == UINT32_MAX && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            allocator.fail_on = 0;
        }
        assert(mesh_graph_input(graph, i, &id) == MESH_OK && id == i);
    }
    assert(mesh_context_usage(ctx).charged_work <= 3 * halfway);
    peak = mesh_context_usage(ctx).peak_bytes;
    mesh_graph_release(graph);
    assert(mesh_context_usage(ctx).live_bytes == initial);
    assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.bytes);

    /* One byte below the measured peak must fail when the old and new
     * buffers would coexist. Retain the old prefix for cleanup. */
    config.budget.live_bytes = peak - 1;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId last = 0;
    for (size_t i = 0; i < 2048; ++i)
        assert(mesh_graph_input(graph, i, &last) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_graph_input(graph, 2048, &last) == MESH_BUDGET && last == 2047);
    assert(mesh_context_usage(ctx).live_bytes == live);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.bytes);

    config.budget.live_bytes = peak;
    config.budget.work_units = halfway;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId id = 0;
    for (size_t i = 0; i < 2048; ++i)
        assert(mesh_graph_input(graph, i, &id) == MESH_OK);
    assert(mesh_graph_input(graph, 2048, &id) == MESH_BUDGET && id == 2047);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.bytes);
}
