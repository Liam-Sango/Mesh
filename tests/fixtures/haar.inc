/* Root sum 16, details -8, -2, -2. Removing the last two gives
 * samples 2,2,6,6 and squared error four. */
static void check_haar(MeshContext *ctx)
{
    const uint32_t one = 1, three = 3, five = 5, seven = 7;
    const MeshNumberInput values[] = {NUMBER(one), NUMBER(three), NUMBER(five), NUMBER(seven)};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 4, NULL, values};
    MeshValue *field = NULL, *filtered = NULL, *error = NULL, *point = NULL;
    assert(example_haar_analyze(ctx, &input, NULL, &field) == MESH_OK);
    const MeshAttr cutoff = {"limit", MESH_ATTR_U64, {.u64 = 2}};
    const MeshRequest threshold = {"haar.threshold", &cutoff, 1};
    const MeshValue *arg[] = {field};
    assert(mesh_call(ctx, &threshold, arg, 1, NULL, &filtered) == MESH_OK);
    arg[0] = filtered;
    const MeshRequest loss = {.operation_id = "haar.error"};
    assert(mesh_call(ctx, &loss, arg, 1, NULL, &error) == MESH_OK);
    expect_integer(ctx, error, 4);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 3}};
    const MeshRequest sample = {"haar.point", &index, 1};
    assert(mesh_call(ctx, &sample, arg, 1, NULL, &point) == MESH_OK);
    expect_integer(ctx, point, 6);
    mesh_value_release(point);
    mesh_value_release(error);
    mesh_value_release(filtered);
    mesh_value_release(field);
}
