/* The same two-bit predicate x OR y has three satisfying assignments.
 * The x=1 branch is independent of y. Its mass must include both values. */
static void check_compiled(MeshContext *ctx)
{
    const uint64_t ids[] = {7, 13};
    const size_t binary[] = {2, 2}, y[] = {0, 1}, x[] = {2, 1};
    const MeshCircuitNode nodes[] = {
        {.op = MESH_CIRCUIT_FALSE}, {.op = MESH_CIRCUIT_TRUE},
        {MESH_CIRCUIT_DECISION, 1, 2, y}, {MESH_CIRCUIT_DECISION, 0, 2, x}};
    const MeshCircuitInput model = {2, ids, binary, NULL, 4, nodes};
    MeshValue *v = NULL;
    assert(example_circuit_total(ctx, &model, NULL, &v) == MESH_OK);
    expect_fraction(ctx, v, 3, 1);
    mesh_value_release(v);

    const size_t last[] = {1, 1};
    const uint8_t allowed[] = {0, 1, 1, 1};
    const MeshFrontierConstraint constraint = {2, y, 4, allowed};
    const MeshFrontierInput schedule = {2, ids, binary, NULL, last, 1, &constraint};
    assert(example_frontier_compile(ctx, &schedule, NULL, &v) == MESH_OK);
    MeshValue *total = run_pinned(ctx, "S56", "circuit.total", v, NULL, 0);
    expect_fraction(ctx, total, 3, 1);
    mesh_value_release(total);
    MeshValue *compiled_sampler = run_pinned(ctx, "S59", "circuit.prepare", v, NULL, 0);
    mesh_value_release(v);

    /* Subsets {7}, {13} and {7,13}. The last axis is optional on the
     * high branch. Unlike a Boolean diagram, equal children are retained. */
    const MeshBddNode family[] = {{1, 0, 1}, {1, 1, 1}, {0, 2, 3}};
    const MeshZddInput sets = {2, 3, 4, ids, family};
    assert(example_zdd_count(ctx, &sets, NULL, &v) == MESH_OK);
    expect_integer(ctx, v, 3);
    mesh_value_release(v);

    assert(example_circuit_prepare(ctx, &model, NULL, &v) == MESH_OK);
    const uint64_t tape[] = {1, 1, 0, 1, 0}; /* Reject 3, choose x=1, then y=0. */
    const MeshAttr bits = {.key = "bits", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {tape, 5}};
    MeshValue *sample = run_pinned(ctx, "S59", "circuit.sample", v, &bits, 1);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, sample, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    const uint64_t expected[] = {5, 8, 1, 0};
    assert(blob.size == sizeof expected && !memcmp(blob.data, expected, sizeof expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(sample);
    mesh_value_release(v);

    /* Sampling the compiled schedule must preserve the two completions
     * for x=1, even after the source circuit has been released. */
    sample = run_pinned(ctx, "S59", "circuit.sample", compiled_sampler, &bits, 1);
    assert(mesh_value_export(ctx, sample, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    const uint64_t compiled_expected[] = {5, 10, 1, 0};
    assert(blob.size == sizeof compiled_expected &&
           !memcmp(blob.data, compiled_expected, sizeof compiled_expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(sample);
    mesh_value_release(compiled_sampler);

    /* Indicator leaves and decision IDs match the predicate above. */
    const uint32_t one = 1;
    const MeshNumberInput leaves[] = {[1] = NUMBER(one)};
    const MeshBddNode indicator[] = {{1, 0, 1}, {0, 2, 1}};
    const MeshAddInput numeric = {MESH_DOMAIN_Z, 2, 2, 2, 3, ids, leaves, indicator};
    assert(example_add_sum(ctx, &numeric, NULL, &v) == MESH_OK);
    expect_integer(ctx, v, 3);
    mesh_value_release(v);
}
