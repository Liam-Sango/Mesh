static void check_subset(MeshContext *ctx)
{
    const uint32_t one = 1;
    const MeshNumberInput values[] = {NUMBER(one), NUMBER(one), NUMBER(one), NUMBER(one)};
    const MeshNumericVectorInput table = {MESH_DOMAIN_Q, 4, NULL, values};
    MeshValue *result = NULL;
    assert(example_subset_zeta(ctx, &table, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 3}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 4);
    mesh_value_release(scalar);
    mesh_value_release(result);
}
