/* A fixed replay fixture exercises the statistic without claiming randomness. */
static void check_monte(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput model[4] = {0};
    model[0] = model[1] = NUMBER(one);
    model[3] = NUMBER(two);
    model[1].denominator = (MeshIntegerInput){1, 1, &two};
    MeshNumberInput bits[6] = {0};
    bits[1] = bits[3] = bits[5] = NUMBER(one);
    const MeshNumericVectorInput observable = {MESH_DOMAIN_Q, 4, NULL, model};
    const MeshNumericVectorInput tape = {MESH_DOMAIN_Q, 6, NULL, bits};
    MeshValue *result = NULL;
    assert(example_monte_estimate(ctx, &observable, &tape, 1, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 1);
    mesh_value_release(scalar);
    mesh_value_release(result);
}
