static void check_taylor(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput state[4] = {[0] = NUMBER(one), [3] = NUMBER(two)};
    const MeshNumberInput field[3] = {NUMBER(one), NUMBER(one)};
    const MeshNumericVectorInput initial = {MESH_DOMAIN_Q, 4, NULL, state};
    const MeshNumericVectorInput terms = {MESH_DOMAIN_Q, 3, NULL, field};
    MeshValue *result = NULL;
    assert(example_taylor_advance(ctx, &initial, &terms, 2, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 2);
    mesh_value_release(scalar);
    mesh_value_release(result);
}
