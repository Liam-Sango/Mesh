/* f=x²+xy, so H(1,2)=(4,1). */
static void check_hvp(MeshContext *ctx)
{
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_POWER, .left = 0, .exponent = 2},
        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1},
        {.op = MESH_EXPR_ADD, .left = 2, .right = 3},
    };
    const MeshExpressionInput expression = {MESH_DOMAIN_Q, 2, 5, 4, NULL, nodes};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput coordinates[] = {NUMBER(one), NUMBER(two), NUMBER(three)};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Q, 2, NULL, coordinates + 1};
    const MeshNumericVectorInput direction = {MESH_DOMAIN_Q, 2, NULL, coordinates};
    MeshValue *product = NULL;
    assert(example_hvp(ctx, &expression, &point, &direction, NULL, &product) == MESH_OK);
    expect_vector_pair(ctx, product, 4, 1);
    mesh_value_release(product);
}
