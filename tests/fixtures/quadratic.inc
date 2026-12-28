static void check_quadratic(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput p[] = {NUMBER(two), {.numerator = {0}},
                                 {.numerator = {-1,1,&one}}, {.numerator = {-1,1,&one}}};
    const MeshNumberInput w[] = {NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput problem = {MESH_DOMAIN_Q, 4, NULL, p};
    const MeshNumericVectorInput witness = {MESH_DOMAIN_Q, 2, NULL, w};
    MeshValue *result = NULL;
    assert(example_quadratic_optimality(ctx, &problem, &witness, 1, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 1);
    mesh_value_release(result);
}
