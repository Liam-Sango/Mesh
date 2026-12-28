/* Maximize 2x + y on the unit triangle. */
static void check_lp(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput data[7] = {0};
    for (size_t i = 2; i < 7; ++i)
        data[i] = NUMBER(one);
    const MeshNumberInput costs[] = {NUMBER(two), NUMBER(one)};
    const MeshNumericVectorInput problem = {MESH_DOMAIN_Q, 7, NULL, data};
    const MeshNumericVectorInput objective = {MESH_DOMAIN_Q, 2, NULL, costs};
    MeshValue *vertex = NULL;
    assert(example_lp_maximize(ctx, &problem, &objective, NULL, &vertex) == MESH_OK);
    const MeshValue *args[] = {vertex};
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *cell = NULL;
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
        const MeshRequest read = {"vector.entry", &index, 1};
        assert(mesh_call(ctx, &read, args, 1, NULL, &cell) == MESH_OK);
        expect_integer(ctx, cell, i == 0);
        mesh_value_release(cell);
    }
    mesh_value_release(vertex);
}
