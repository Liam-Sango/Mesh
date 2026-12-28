/* S -> S S | a has two derivations of aaa. */
static void check_parse(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput rows[10] = {0}, tokens[3] = {0};
    rows[1] = NUMBER(two);
    rows[4] = rows[6] = rows[9] = NUMBER(one);
    const MeshNumericVectorInput grammar = {MESH_DOMAIN_Q, 10, NULL, rows};
    const MeshNumericVectorInput word = {MESH_DOMAIN_Q, 3, NULL, tokens};
    MeshValue *result = NULL;
    assert(example_parse_count(ctx, &grammar, &word, 1, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 2);
    mesh_value_release(result);
}
