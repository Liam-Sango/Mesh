static void check_low_rank_apply(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, six = 6;
    const MeshNumberInput u[] = {NUMBER(one), NUMBER(two)};
    const MeshNumberInput v[] = {NUMBER(three), NUMBER(four)};
    const MeshNumberInput x[] = {NUMBER(five), NUMBER(six)};
    const MeshLowRankInput matrix = {MESH_DOMAIN_Z, 2, 2, 1, u, v, 2, 2};
    const MeshNumericVectorInput vector = {MESH_DOMAIN_Z, 2, NULL, x};
    MeshValue *result = NULL;
    assert(example_low_rank_apply(ctx, &matrix, &vector, NULL, &result) == MESH_OK);
    expect_vector_pair(ctx, result, 39, 78);
    mesh_value_release(result);
}

static void check_boolean_expectation(MeshContext *ctx)
{
    const uint32_t two = 2, three = 3;
    const uint64_t ids[] = {0, 1}, monomials[] = {2, 3}, numerator[] = {1, 1}, denominator[] = {2, 2};
    const MeshNumberInput poly_coeff[] = {NUMBER(three), NUMBER(two)};
    const MeshSymbolicInput polynomial = {2, 2, ids, monomials, poly_coeff, MESH_DOMAIN_Z};
    MeshValue *result = NULL;
    assert(example_boolean_polynomial_expectation(ctx, &polynomial, numerator, denominator, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 2);
    mesh_value_release(result);
}

static void check_walsh_pullback(MeshContext *ctx)
{
    const uint32_t two = 2, three = 3;
    const uint64_t ids[] = {0, 1};
    const MeshNumberInput poly_coeff[] = {NUMBER(three), NUMBER(two)};
    const uint64_t wid[] = {2}, support[] = {0, 1}, columns = 3, bias = 1;
    const MeshSymbolicInput spectrum = {1, 2, wid, support, poly_coeff, MESH_DOMAIN_Z};
    const MeshAffineGF2Input affine = {1, 2, ids, wid, &columns, &bias};
    MeshValue *result = NULL;
    assert(example_walsh_pullback(ctx, &spectrum, &affine, NULL, &result) == MESH_OK);
    uint64_t point[] = {0, 0};
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshValue *arguments[] = {result};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &evaluate, arguments, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 1);
    mesh_value_release(scalar);
    point[0] = 1;
    assert(mesh_call(ctx, &evaluate, arguments, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 5);
    mesh_value_release(scalar);
    mesh_value_release(result);
}

static void check_woodbury_solve(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput zero = {0};
    const MeshNumberInput v[] = {NUMBER(three), NUMBER(four)};
    const MeshNumberInput identity[] = {NUMBER(one), zero, zero, NUMBER(one)};
    const MeshNumberInput axis[] = {NUMBER(one), zero}, correction = NUMBER(two);
    const MeshWoodburyInput update = {MESH_DOMAIN_Q, 2, 1, identity, axis, axis, &correction, v, axis, v};
    MeshValue *result = NULL;
    assert(example_solve_updated(ctx, &update, NULL, &result) == MESH_OK);
    expect_vector_pair(ctx, result, 1, 4);
    mesh_value_release(result);
}

static const MeshExpressionNode calculus_nodes[] = {
    {.op = MESH_EXPR_INPUT, .slot = 0}, {.op = MESH_EXPR_INPUT, .slot = 1},
    {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1},
    {.op = MESH_EXPR_POWER, .left = 0, .exponent = 2},
    {.op = MESH_EXPR_ADD, .left = 2, .right = 3},
};

static const MeshExpressionInput calculus_expression = {MESH_DOMAIN_Q, 2, 5, 4, NULL, calculus_nodes};

static void check_directional_derivative(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0};
    const MeshNumberInput axis[] = {NUMBER(one), zero};
    const MeshNumberInput at[] = {NUMBER(two), NUMBER(three)};
    const MeshNumericVectorInput position = {MESH_DOMAIN_Q, 2, NULL, at};
    const MeshNumericVectorInput direction = {MESH_DOMAIN_Q, 2, NULL, axis};
    MeshValue *result = NULL, *scalar = NULL;
    assert(example_directional_derivative(ctx, &calculus_expression, &position, &direction, NULL, &result) == MESH_OK);
    assert(mesh_tuple_get(ctx, result, 0, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 10);
    mesh_value_release(scalar);
    assert(mesh_tuple_get(ctx, result, 1, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, 7);
    mesh_value_release(scalar);
    mesh_value_release(result);
}

static void check_gradient(MeshContext *ctx)
{
    const uint32_t two = 2, three = 3;
    const MeshNumberInput at[] = {NUMBER(two), NUMBER(three)};
    const MeshNumericVectorInput position = {MESH_DOMAIN_Q, 2, NULL, at};
    MeshValue *result = NULL;
    assert(example_gradient(ctx, &calculus_expression, &position, NULL, &result) == MESH_OK);
    expect_vector_pair(ctx, result, 7, 2);
    mesh_value_release(result);
}

static void check_ridge_solve(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput u[] = {NUMBER(one), NUMBER(two)};
    const MeshNumberInput features[] = {NUMBER(one), NUMBER(one)};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 2, 1, u, features, u, NUMBER(one)};
    MeshValue *result = NULL;
    assert(example_ridge_solve(ctx, &design, NULL, &result) == MESH_OK);
    for (uint64_t i = 0; i < 2; ++i) {
        MeshBlob rational = {0};
        MeshValue *number = read_vector_entry(ctx, result, i);
        assert(mesh_value_export(ctx, number, "text/canonical", NULL, 0, &rational) == MESH_OK);
        assert(!strcmp(rational.data, "5/11"));
        mesh_blob_release(ctx, &rational);
        mesh_value_release(number);
    }
    mesh_value_release(result);
}
