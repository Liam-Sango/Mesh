/* Two labelled words share the middle histogram. */
static void check_histogram_sum(MeshContext *ctx)
{
    const uint32_t one = 1, four = 4, nine = 9;
    const MeshNumberInput values[] = {NUMBER(one), NUMBER(four), NUMBER(nine)};
    const MeshHistogramInput table = {2, 2, 3, values};
    MeshValue *v = NULL;
    assert(example_histogram_sum(ctx, &table, NULL, &v) == MESH_OK);
    expect_integer(ctx, v, 18);
    mesh_value_release(v);
}

/* The cyclic action on three bits has representatives 000, 001, 011 and 111. */
static void check_group_orbits(MeshContext *ctx)
{
    const size_t rotations[] = {0,1,2, 1,2,0, 2,0,1};
    const MeshActionInput group = {MESH_ACTION_COLORINGS, 3, 3, rotations, 2};
    MeshValue *v = NULL;
    assert(example_group_orbits(ctx, &group, NULL, &v) == MESH_OK);
    expect_integer(ctx, v, 4);
    mesh_value_release(v);
}

static void check_lumping(MeshContext *ctx)
{
    const uint64_t pi[] = {1,0,0}, p[] = {0,0,1, 0,0,1, 0,1,0};
    const uint64_t den[] = {1,1,1, 1,1,1, 1,1,1};
    const size_t block[] = {0,0,1};
    const MeshLumpingInput model = {{3, pi, den, p, den}, 2, block};
    MeshValue *chain = NULL;
    assert(example_markov_quotient(ctx, &model, NULL, &chain) == MESH_OK);
    const MeshAttr steps = {.key = "steps", .kind = MESH_ATTR_U64, .as.u64 = 3};
    MeshValue *result = run_pinned(ctx, "S37", "distribution.evolve", chain, &steps, 1);
    expect_vector_pair(ctx, result, 0, 1);
    mesh_value_release(result);
    mesh_value_release(chain);
}

/* Drawing two of four objects gives four mixed pairs out of six. */
static void check_population_factorial(MeshContext *ctx)
{
    const uint64_t sizes[] = {2,2}, orders[] = {1,1};
    const MeshPopulationInput pop = {2, 2, sizes};
    MeshValue *v = NULL;
    assert(example_population_factorial(ctx, &pop, orders, 2, NULL, &v) == MESH_OK);
    expect_fraction(ctx, v, 2, 3);
    mesh_value_release(v);
}

/* For independent 0/2 variables, E[(X+Y)X] = E[X²] + E[X]E[Y] = 3. */
static void check_moments_apply(MeshContext *ctx)
{
    const uint64_t sizes[] = {2,2}, orders[] = {1,1};
    const MeshPopulationInput pop = {2, 2, sizes};
    MeshValue *v = NULL;
    const uint32_t one = 1, two = 2;
    const MeshNumberInput entries[] = {NUMBER(one), NUMBER(one), NUMBER(two),
                                       NUMBER(one), NUMBER(one), NUMBER(two)};
    const MeshNumberInput matrix[4] = {NUMBER(one), NUMBER(one), NUMBER(one)};
    const MeshNumberInput offset[2] = {0};
    const MeshMomentsInput source = {2, 2, 6, entries, true};
    const MeshMomentTransferInput update = {2, 2, matrix, offset};
    assert(example_moments_apply(ctx, &source, &update, NULL, &v) == MESH_OK);
    const MeshAttr query = {"orders", MESH_ATTR_U64_LIST, {.u64_list = {orders, 2}}};
    MeshValue *value = run_pinned(ctx, "S91", "moments.get", v, &query, 1);
    expect_integer(ctx, value, 3);
    mesh_value_release(value);
    mesh_value_release(v);

    /* With the actual correlated population X+Y=2 identically. */
    MeshValue *population = NULL, *transfer = NULL;
    assert(mesh_value_import(ctx, "population@1", &pop, sizeof pop, &population) == MESH_OK);
    const MeshAttr degree = {"order", MESH_ATTR_U64, {.u64 = 2}};
    MeshValue *moments = run_pinned(ctx, "S65", "population.moments", population, &degree, 1);
    assert(mesh_value_import(ctx, "moments.transfer@1", &update, sizeof update, &transfer) == MESH_OK);
    const MeshValue *args[] = {moments, transfer};
    const MeshRequest request = {.operation_id = "moments.apply"};
    assert(mesh_call(ctx, &request, args, 2, NULL, &v) == MESH_OK);
    value = run_pinned(ctx, "S91", "moments.get", v, &query, 1);
    expect_integer(ctx, value, 2);
    mesh_value_release(value);
    mesh_value_release(v);
    mesh_value_release(transfer);
    mesh_value_release(moments);
    mesh_value_release(population);
}
