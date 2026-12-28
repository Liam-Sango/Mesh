/* Two states, one leaf symbol, one binary symbol. Every run weighs one. */
static void check_tree(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    MeshNumberInput data[14] = {0}, nodes[3] = {0};
    for (size_t i = 0; i < 14; ++i)
        if (i != 2)
            data[i] = i == 5 ? NUMBER(two) : NUMBER(one);
    nodes[2] = NUMBER(one);
    const MeshNumericVectorInput automaton = {MESH_DOMAIN_Q, 14, NULL, data};
    const MeshNumericVectorInput tree = {MESH_DOMAIN_Q, 3, NULL, nodes};
    MeshValue *weight = NULL;
    assert(example_tree_weight(ctx, &automaton, &tree, 2, NULL, &weight) == MESH_OK);
    expect_integer(ctx, weight, 8);
    mesh_value_release(weight);
}
