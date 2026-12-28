static void check_quadrature(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput headers[8] = {0}, coefficients[8] = {0};
    headers[1] = headers[5] = coefficients[2] = coefficients[6] = NUMBER(one);
    coefficients[0] = coefficients[4] = NUMBER(two);
    const MeshNumericVectorInput factors = {MESH_DOMAIN_Q, 8, NULL, headers};
    const MeshNumericVectorInput pairs = {MESH_DOMAIN_Q, 8, NULL, coefficients};
    MeshValue *result = NULL;
    assert(example_quadrature_integrate(ctx, &factors, &pairs, 2, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 4);
    mesh_value_release(scalar);
    mesh_value_release(result);
}
