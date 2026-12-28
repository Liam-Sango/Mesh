/* Two parallel edges and a negative bridge. */
static void check_matroid(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    MeshNumberInput data[7] = {0};
    data[0] = NUMBER(three);
    data[2] = data[4] = data[5] = NUMBER(one);
    data[6] = NUMBER(two);
    const MeshNumberInput w[] = {NUMBER(one), NUMBER(two), {.numerator = {-1,1,&one}}};
    const MeshNumericVectorInput representation = {MESH_DOMAIN_Q, 7, NULL, data};
    const MeshNumericVectorInput weights = {MESH_DOMAIN_Q, 3, NULL, w};
    MeshValue *result = NULL;
    assert(example_matroid_graphic_independent(ctx, &representation, &weights, 2, NULL, &result)
           == MESH_OK);
    for (size_t i = 0; i < 3; ++i) {
        MeshValue *cell = read_vector_entry(ctx, result, i);
        expect_integer(ctx, cell, i == 1);
        mesh_value_release(cell);
    }
    mesh_value_release(result);
}
