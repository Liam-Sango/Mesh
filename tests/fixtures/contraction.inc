static void check_contraction(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput terms[6] = {0}, cells[3] = {0};
    terms[1] = terms[2] = terms[4] = cells[2] = NUMBER(one);
    terms[4].numerator.sign = -1;
    cells[1] = NUMBER(two);
    const MeshNumericVectorInput system = {MESH_DOMAIN_Q, 6, NULL, terms};
    const MeshNumericVectorInput box = {MESH_DOMAIN_Q, 3, NULL, cells};
    MeshValue *result = NULL;
    assert(example_contraction_enclose(ctx, &system, &box, 1, NULL, &result) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        const MeshAttr idx = {"index", MESH_ATTR_U64, {.u64 = i}};
        const MeshRequest read = {"vector.entry", &idx, 1};
        const MeshValue *args[] = {result};
        MeshValue *cell = NULL;
        assert(mesh_call(ctx, &read, args, 1, NULL, &cell) == MESH_OK);
        expect_integer(ctx, cell, 1);
        mesh_value_release(cell);
    }
    mesh_value_release(result);
}
