/* The upper triangular operator has eigenvectors (1,0) and (1,1).
 * Both the original and the transformed equations give x = (1,1). */
static void check_block_solve(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput a[4] = {NUMBER(two), NUMBER(one), {0}, NUMBER(three)};
    const MeshNumberInput u[4] = {NUMBER(one), NUMBER(one), {0}, NUMBER(one)};
    MeshNumberInput v[4] = {NUMBER(one), NUMBER(one), {0}, NUMBER(one)};
    v[1].numerator.sign = -1;
    const size_t offsets[] = {0, 1, 2};
    const MeshBlocksInput blocks = {2, a, u, v, 4, offsets, 3};
    const MeshNumberInput b[] = {NUMBER(three), NUMBER(three)};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, b};
    MeshValue *x = NULL;
    assert(example_block_solve(ctx, &blocks, &rhs, NULL, &x) == MESH_OK);
    expect_vector_pair(ctx, x, 1, 1);
    mesh_value_release(x);
}

static void check_bareiss_solve(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput a[4] = {NUMBER(two), NUMBER(one), {0}, NUMBER(three)};
    const MeshBareissInput dense = {2, a, 4};
    const MeshNumberInput b[] = {NUMBER(three), NUMBER(three)};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, b};
    MeshValue *x = NULL;
    assert(example_bareiss_solve(ctx, &dense, &rhs, NULL, &x) == MESH_OK);
    expect_vector_pair(ctx, x, 1, 1);
    mesh_value_release(x);
}

static const size_t pattern_rows[] = {0, 2, 4}, pattern_columns[] = {0, 1, 0, 1};
static const uint64_t pattern_order[] = {1, 0};

static void check_elimination_pattern(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput a[] = {NUMBER(two), NUMBER(one), NUMBER(one), NUMBER(two)};
    const MeshCsrInput matrix = {MESH_DOMAIN_Q, 2, 2, 4, pattern_rows, pattern_columns, 3, 4, a, 4};
    MeshValue *pattern = NULL;
    assert(example_analyze_pattern(ctx, &matrix, pattern_order, 2, NULL, &pattern) == MESH_OK);
    MeshValue *summary = run_pinned(ctx, "S66", "linear.describe_pattern", pattern, NULL, 0);
    const int64_t expected[] = {2, 1, 0, 1, 1, 1, 1, 1, 0, 2, 0, 1};
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        MeshValue *entry = read_vector_entry(ctx, summary, i);
        expect_integer(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
    mesh_value_release(summary);
    mesh_value_release(pattern);
}

static void check_ldlt_factor(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, four = 4, five = 5;
    const MeshNumberInput a[] = {NUMBER(two), NUMBER(one), NUMBER(one), NUMBER(two)};
    const MeshCsrInput matrix = {MESH_DOMAIN_Q, 2, 2, 4, pattern_rows, pattern_columns, 3, 4, a, 4};
    const MeshNumberInput b[] = {NUMBER(four), NUMBER(five)};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, b};
    MeshValue *factor = NULL, *load = NULL, *x = NULL;
    assert(example_prepare_ldlt(ctx, &matrix, pattern_order, 2, NULL, &factor) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &rhs, sizeof rhs, &load) == MESH_OK);
    const MeshValue *args[] = {factor, load};
    const MeshRequest solve = {.operation_id = "linear.solve"};
    assert(mesh_call(ctx, &solve, args, 2, NULL, &x) == MESH_OK);
    expect_vector_pair(ctx, x, 1, 2);
    mesh_value_release(x);
    mesh_value_release(load);
    mesh_value_release(factor);
}

static void check_schur(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, five = 5, six = 6, eight = 8, fourteen = 14;
    const size_t sizes[] = {1, 1};
    const MeshNumberInput arrow[] = {NUMBER(five), NUMBER(two), NUMBER(one), NUMBER(one),
                                     NUMBER(three), NUMBER(one), NUMBER(one)};
    const MeshSchurInput matrix = {1, 2, sizes, arrow, 7};
    const MeshNumberInput b[] = {NUMBER(fourteen), NUMBER(six), NUMBER(eight)};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 3, NULL, b};
    MeshValue *x = NULL;
    assert(example_boundary_solve(ctx, &matrix, &rhs, NULL, &x) == MESH_OK);
    /* 5y + x0 + x1 = 14, y + 2x0 = 6, y + 3x1 = 8. */
    MeshValue *y = read_vector_entry(ctx, x, 0);
    expect_integer(ctx, y, 2);
    mesh_value_release(y);
    mesh_value_release(x);
}
