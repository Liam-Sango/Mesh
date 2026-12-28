/* Stack two dense row leaves and apply the resulting hierarchy. */
static void check_hmatrix(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput cells[] = {NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 2, NULL, cells};
    MeshValue *row = NULL, *matrix = NULL, *x = NULL, *y = NULL, *cell = NULL;
    assert(example_hmatrix_dense(ctx, &input, 2, NULL, &row) == MESH_OK);
    const MeshRequest stack = {.operation_id = "hmatrix.vstack"};
    const MeshValue *args[] = {row, row};
    assert(mesh_call(ctx, &stack, args, 2, NULL, &matrix) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &x) == MESH_OK);
    const MeshRequest apply = {.operation_id = "hmatrix.matvec"};
    args[0] = matrix;
    args[1] = x;
    assert(mesh_call(ctx, &apply, args, 2, NULL, &y) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest read = {"vector.entry", &index, 1};
    args[0] = y;
    assert(mesh_call(ctx, &read, args, 1, NULL, &cell) == MESH_OK);
    expect_integer(ctx, cell, 5);
    mesh_value_release(cell);
    mesh_value_release(y);
    mesh_value_release(x);
    mesh_value_release(matrix);
    mesh_value_release(row);
}
