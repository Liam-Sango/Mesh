/* f(z) = z²/2 and v = 6, rho = 2 give z = g = 4. */
static void check_proximal(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, six = 6;
    const MeshNumberInput pair[] = {NUMBER(six), NUMBER(two)};
    MeshNumberInput row[8] = {0};
    row[0] = row[1] = row[3] = row[5] = NUMBER(one);
    const MeshNumericVectorInput centers = {MESH_DOMAIN_Q, 2, NULL, pair};
    const MeshNumericVectorInput pieces = {MESH_DOMAIN_Q, 8, NULL, row};
    MeshValue *result = NULL;
    assert(example_proximal_solve(ctx, &centers, &pieces, NULL, &result) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
        const MeshRequest request = {"vector.entry", &index, 1};
        const MeshValue *args[] = {result};
        MeshValue *scalar = NULL;
        assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
        expect_integer(ctx, scalar, 4);
        mesh_value_release(scalar);
    }
    mesh_value_release(result);
}
