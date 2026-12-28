/* diag(1,3) has squared rank-one tail 1. */
static void check_rounding(MeshContext *ctx)
{
    const uint32_t one = 1, three = 3;
    const uint64_t ids[] = {1, 2}, dims[] = {2, 2}, ranks[] = {1, 2, 1};
    MeshNumberInput cells[8] = {0};
    cells[0] = cells[3] = cells[4] = NUMBER(one);
    cells[7] = NUMBER(three);
    const MeshTtInput tt = {MESH_DOMAIN_Q, ids, dims, ranks, 2, cells, 8};
    const MeshNumberInput limit = NUMBER(one);
    MeshValue *rounded = NULL, *loss = NULL, *train = NULL;
    assert(example_rounding_compress(ctx, &tt, &limit, 1, NULL, &rounded) == MESH_OK);
    const MeshValue *args[] = {rounded};
    const MeshRequest error = {.operation_id = "rounding.error"};
    const MeshRequest extract = {.operation_id = "rounding.train"};
    assert(mesh_call(ctx, &error, args, 1, NULL, &loss) == MESH_OK);
    expect_integer(ctx, loss, 1);
    assert(mesh_call(ctx, &extract, args, 1, NULL, &train) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(train, &info) == MESH_OK && info.rank_upper == 1);
    mesh_value_release(train);
    mesh_value_release(loss);
    mesh_value_release(rounded);
}
