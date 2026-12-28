/* Evaluate 1 + 2z at zero and two. The same coefficient representation
 * also lets the series route feed a prepared tree directly. */
static void check_multipoint(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput points[2] = {0};
    points[1] = NUMBER(two);
    const MeshNumberInput polynomial[] = {NUMBER(one), NUMBER(two)};
    const MeshNumericVectorInput nodes = {MESH_DOMAIN_Q, 2, NULL, points};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 2, NULL, polynomial};
    MeshValue *tree = NULL, *coeff = NULL, *values = NULL;
    assert(example_tree_build(ctx, &nodes, NULL, &tree) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &coeff) == MESH_OK);
    const MeshRequest evaluate = {.operation_id = "polynomial.tree_evaluate"};
    const MeshValue *args[] = {tree, coeff};
    assert(mesh_call(ctx, &evaluate, args, 2, NULL, &values) == MESH_OK);
    expect_vector_pair(ctx, values, 1, 5);
    mesh_value_release(values);
    /* Reuse the same points for the truncated reciprocal 1 - 2z. */
    MeshValue *inverse = run_pinned(ctx, "S77", "series.reciprocal", coeff, NULL, 0);
    args[1] = inverse;
    values = NULL;
    assert(mesh_call(ctx, &evaluate, args, 2, NULL, &values) == MESH_OK);
    expect_vector_pair(ctx, values, 1, -3);
    mesh_value_release(values);
    mesh_value_release(inverse);
    mesh_value_release(coeff);
    mesh_value_release(tree);
}

static void check_series(MeshContext *ctx)
{
    const uint32_t one = 1;
    const MeshNumberInput terms[3] = {NUMBER(one), NUMBER(one)};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 3, NULL, terms};
    MeshValue *inverse = NULL;
    assert(example_series_reciprocal(ctx, &input, NULL, &inverse) == MESH_OK);
    for (size_t i = 0; i < 3; ++i) {
        MeshValue *v = read_vector_entry(ctx, inverse, i);
        expect_integer(ctx, v, i == 1 ? -1 : 1);
        mesh_value_release(v);
    }
    mesh_value_release(inverse);
}

static void check_reconstruction(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput terms[] = {NUMBER(one), NUMBER(two)};
    terms[1].numerator.sign = -1;
    const MeshNumericVectorInput input = {MESH_DOMAIN_Z, 2, NULL, terms};
    MeshValue *square = NULL;
    assert(example_convolve_integer(ctx, &input, &input, NULL, &square) == MESH_OK);
    const int64_t expected[] = {1, -4, 4};
    for (size_t i = 0; i < 3; ++i) {
        MeshValue *v = read_vector_entry(ctx, square, i);
        expect_integer(ctx, v, expected[i]);
        mesh_value_release(v);
    }
    mesh_value_release(square);
}
