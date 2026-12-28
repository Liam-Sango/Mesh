static void check_chebyshev(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput entries[8] = {0};
    entries[1] = entries[4] = NUMBER(one);
    entries[6] = NUMBER(two);
    const MeshNumericVectorInput model = {MESH_DOMAIN_Q, 8, NULL, entries};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Q, 1, NULL, entries + 1};
    MeshValue *result = NULL;
    assert(example_chebyshev_evaluate(ctx, &model, &point, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 3);
    mesh_value_release(scalar);
    mesh_value_release(result);
}
