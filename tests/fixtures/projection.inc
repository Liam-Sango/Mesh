static void check_projection(MeshContext *ctx)
{
    const uint32_t one = 1, three = 3;
    const MeshNumberInput q[] = {NUMBER(one), {.numerator = {0}}};
    const MeshNumberInput a[] = {NUMBER(one), NUMBER(three)};
    const MeshNumericVectorInput basis = {MESH_DOMAIN_Q, 2, NULL, q};
    const MeshNumericVectorInput matrix = {MESH_DOMAIN_Q, 2, NULL, a};
    MeshValue *result = NULL;
    assert(example_projection_residual(ctx, &basis, &matrix, 2, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 9);
    mesh_value_release(result);
}
