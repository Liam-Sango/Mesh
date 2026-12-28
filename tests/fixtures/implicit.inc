/* z^2 = theta at z = 1, along v = 2. */
static void check_implicit(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput rows[8] = {0};
    rows[1] = rows[5] = rows[7] = NUMBER(one);
    rows[2] = NUMBER(two);
    rows[5].numerator.sign = -1;
    const MeshNumberInput pair[] = {NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput system = {MESH_DOMAIN_Q, 8, NULL, rows};
    const MeshNumericVectorInput root = {MESH_DOMAIN_Q, 1, NULL, pair};
    const MeshNumericVectorInput parameters = {MESH_DOMAIN_Q, 2, NULL, pair};
    MeshValue *result = NULL;
    assert(example_implicit_directional(ctx, &system, &root, &parameters, 2, NULL, &result) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 1);
    mesh_value_release(scalar);
    mesh_value_release(result);
}
