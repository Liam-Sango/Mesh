static void check_support(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput data[] = {NUMBER(one), NUMBER(three), NUMBER(two), NUMBER(one)};
    const MeshNumberInput weights[] = {NUMBER(two), NUMBER(three)};
    const MeshNumericVectorInput points = {MESH_DOMAIN_Q, 4, NULL, data};
    const MeshNumericVectorInput direction = {MESH_DOMAIN_Q, 2, NULL, weights};
    MeshValue *observation = NULL, *value = NULL;
    assert(example_support_vertices(ctx, &points, &direction, NULL, &observation) == MESH_OK);
    const MeshRequest req = {.operation_id = "support.value"};
    const MeshValue *args[] = {observation};
    assert(mesh_call(ctx, &req, args, 1, NULL, &value) == MESH_OK);
    expect_integer(ctx, value, 11);
    mesh_value_release(value);
    mesh_value_release(observation);
}
