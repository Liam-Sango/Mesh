/* E0=0, kappa=1 and the defect is three on both steps. */
static void check_reduced(MeshContext *ctx)
{
    const size_t rows[] = {0, 1, 2}, basis[] = {0, 1, 1}, cols[] = {0, 0};
    const uint32_t one = 1, three = 3;
    const MeshNumberInput values[] = {NUMBER(one), NUMBER(one)};
    const MeshCsrInput a = {MESH_DOMAIN_Q, 2, 2, 2, rows, cols, 3, 2, values, 2};
    const MeshCsrInput v = {MESH_DOMAIN_Q, 2, 1, 1, basis, cols, 3, 1, values, 1};
    const MeshNumberInput init[2] = {NUMBER(three)};
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 2, NULL, init};
    const MeshNumericVectorInput z = {MESH_DOMAIN_Q, 1, NULL, init};
    MeshValue *model = NULL, *full = NULL, *state = NULL, *error = NULL;
    assert(example_reduced_build(ctx, &a, &v, &v, NULL, &model) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &x, sizeof x, &full) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &z, sizeof z, &state) == MESH_OK);
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 2}};
    const MeshRequest query = {"reduced.error", &steps, 1};
    const MeshValue *args[] = {model, full, state};
    assert(mesh_call(ctx, &query, args, 3, NULL, &error) == MESH_OK);
    expect_integer(ctx, error, 6);
    mesh_value_release(error);
    mesh_value_release(state);
    mesh_value_release(full);
    mesh_value_release(model);
}
