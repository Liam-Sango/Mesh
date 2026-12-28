static void check_sylvester(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, eight = 8;
    const MeshNumberInput data[] = {NUMBER(two), NUMBER(one), NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput spec = {MESH_DOMAIN_Q, 4, NULL, data};
    const MeshNumberInput rhs[] = {NUMBER(eight)};
    const MeshNumericVectorInput c = {MESH_DOMAIN_Q, 1, NULL, rhs};
    MeshValue *basis = NULL, *v = NULL, *x = NULL, *result = NULL;
    assert(example_sylvester_prepare(ctx, &spec, 1, NULL, &basis) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &c, sizeof c, &v) == MESH_OK);
    const MeshValue *args[] = {basis, basis, v};
    const MeshRequest solve = {.operation_id = "sylvester.solve"};
    assert(mesh_call(ctx, &solve, args, 3, NULL, &x) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest read = {"vector.entry", &index, 1};
    args[0] = x;
    assert(mesh_call(ctx, &read, args, 1, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 2);
    mesh_value_release(result);
    mesh_value_release(x);
    mesh_value_release(v);
    mesh_value_release(basis);
}
