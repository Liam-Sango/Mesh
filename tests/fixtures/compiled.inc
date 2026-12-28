/* The two-bit predicate x OR y has three satisfying assignments.
 * The x=1 branch is independent of y. Its mass must include both values. */
static const uint64_t compiled_ids[] = {7, 13};
static const size_t compiled_binary[] = {2, 2}, compiled_y[] = {0, 1}, compiled_x[] = {2, 1};
static const MeshCircuitNode compiled_nodes[] = {
    {.op = MESH_CIRCUIT_FALSE}, {.op = MESH_CIRCUIT_TRUE},
    {MESH_CIRCUIT_DECISION, 1, 2, compiled_y}, {MESH_CIRCUIT_DECISION, 0, 2, compiled_x}};
static const MeshCircuitInput compiled_model = {2, compiled_ids, compiled_binary, NULL, 4, compiled_nodes};

static void check_circuit_total(MeshContext *ctx)
{
    MeshValue *total = NULL;
    assert(example_circuit_total(ctx, &compiled_model, NULL, &total) == MESH_OK);
    expect_fraction(ctx, total, 3, 1);
    mesh_value_release(total);
}

static void check_circuit_sample(MeshContext *ctx, const MeshValue *sampler, const uint64_t expected[4])
{
    const uint64_t tape[] = {1, 1, 0, 1, 0}; /* Reject 3, choose x=1, then y=0. */
    const MeshAttr bits = {.key = "bits", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {tape, 5}};
    MeshValue *sample = run_pinned(ctx, "S59", "circuit.sample", sampler, &bits, 1);
    const size_t size = 4 * sizeof *expected;
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, sample, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == size && !memcmp(blob.data, expected, size));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(sample);
}

static void check_frontier_compile(MeshContext *ctx)
{
    const size_t last[] = {1, 1};
    const uint8_t allowed[] = {0, 1, 1, 1};
    const MeshFrontierConstraint constraint = {2, compiled_y, 4, allowed};
    const MeshFrontierInput schedule = {2, compiled_ids, compiled_binary, NULL, last, 1, &constraint};
    MeshValue *circuit = NULL;
    assert(example_frontier_compile(ctx, &schedule, NULL, &circuit) == MESH_OK);
    MeshValue *total = run_pinned(ctx, "S56", "circuit.total", circuit, NULL, 0);
    expect_fraction(ctx, total, 3, 1);
    mesh_value_release(total);

    /* Sampling the compiled schedule must preserve the two completions
     * for x=1, even after the source circuit has been released. */
    MeshValue *sampler = run_pinned(ctx, "S59", "circuit.prepare", circuit, NULL, 0);
    mesh_value_release(circuit);
    const uint64_t expected[] = {5, 10, 1, 0};
    check_circuit_sample(ctx, sampler, expected);
    mesh_value_release(sampler);
}

static void check_zdd_count(MeshContext *ctx)
{
    /* Subsets {7}, {13} and {7,13}. The last axis is optional on the
     * high branch. Unlike a Boolean diagram, equal children are retained. */
    const MeshBddNode family[] = {{1, 0, 1}, {1, 1, 1}, {0, 2, 3}};
    const MeshZddInput sets = {2, 3, 4, compiled_ids, family};
    MeshValue *value = NULL;
    assert(example_zdd_count(ctx, &sets, NULL, &value) == MESH_OK);
    expect_integer(ctx, value, 3);
    mesh_value_release(value);
}

static void check_circuit_prepare(MeshContext *ctx)
{
    MeshValue *sampler = NULL;
    assert(example_circuit_prepare(ctx, &compiled_model, NULL, &sampler) == MESH_OK);
    const uint64_t expected[] = {5, 8, 1, 0};
    check_circuit_sample(ctx, sampler, expected);
    mesh_value_release(sampler);
}

static void check_add_sum(MeshContext *ctx)
{
    /* Indicator leaves and decision IDs match the predicate above. */
    const uint32_t one = 1;
    const MeshNumberInput leaves[] = {[1] = NUMBER(one)};
    const MeshBddNode indicator[] = {{1, 0, 1}, {0, 2, 1}};
    const MeshAddInput numeric = {MESH_DOMAIN_Z, 2, 2, 2, 3, compiled_ids, leaves, indicator};
    MeshValue *value = NULL;
    assert(example_add_sum(ctx, &numeric, NULL, &value) == MESH_OK);
    expect_integer(ctx, value, 3);
    mesh_value_release(value);
}
