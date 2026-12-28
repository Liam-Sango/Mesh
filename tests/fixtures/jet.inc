/* f = 1+x+2y. In f^2 the mixed derivative is four. */
static void check_jet(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput values[6] = {NUMBER(one), NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Q, 6, NULL, values};
    MeshValue *f = NULL, *square = NULL, *mixed = NULL;
    assert(example_jet_build(ctx, &vector, 2, 2, NULL, &f) == MESH_OK);
    const MeshRequest multiply = {.operation_id = "jet.multiply"};
    const MeshValue *args[] = {f, f};
    assert(mesh_call(ctx, &multiply, args, 2, NULL, &square) == MESH_OK);
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 4}};
    const MeshRequest derivative = {"jet.derivative", &index, 1};
    args[0] = square;
    assert(mesh_call(ctx, &derivative, args, 1, NULL, &mixed) == MESH_OK);
    expect_integer(ctx, mixed, 4);
    mesh_value_release(mixed);
    mesh_value_release(square);
    mesh_value_release(f);
}
