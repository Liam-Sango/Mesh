static void check_count_compare(MeshContext *ctx)
{
    const uint32_t four = 4, five = 5;
    const MeshDyadicTermInput terms_left[] = {{0, {-1, 1, &four}}, {1000000, {1, 1, &five}}};
    const MeshDyadicTermInput terms_right[] = {{1000000, {1, 1, &four}}};
    const MeshDyadicCountInput left = {2, terms_left}, right = {1, terms_right};
    MeshValue *result = NULL;
    assert(example_count_compare(ctx, &left, &right, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 1);
    mesh_value_release(result);
    assert(example_count_compare(ctx, &right, &left, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, -1);
    mesh_value_release(result);
    assert(example_count_compare(ctx, &left, &left, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, 0);
    mesh_value_release(result);
}

static const uint64_t boolean_ids[] = {0, 1, 2, 3, 4};

static void check_unary_image_count(MeshContext *ctx)
{
    const uint8_t tables[] = {2, 3, 1};
    const MeshUnaryInput unary = {3, boolean_ids, tables};
    int64_t expected = 0;
    bool seen[8] = {false};
    for (unsigned assignment = 0; assignment < 8; assignment++) {
        unsigned image = (assignment & 1) | 2 | ((~assignment) & 4);
        if (!seen[image]) {
            seen[image] = true;
            expected++;
        }
    }
    MeshValue *result = NULL;
    assert(example_unary_image_count(ctx, &unary, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, expected);
    mesh_value_release(result);
}

static const uint64_t boolean_matrix[] = {3, 4}, boolean_equations[] = {40, 41};

static void check_affine_preimages(MeshContext *ctx)
{
    const uint64_t affine_bias = 2, target[] = {1, 0};
    const MeshAffineGF2Input affine = {2, 3, boolean_ids, boolean_equations, boolean_matrix, &affine_bias};
    int64_t expected = 0;
    for (unsigned assignment = 0; assignment < 8; assignment++) {
        const unsigned x0 = assignment & 1, x1 = (assignment >> 1) & 1, x2 = (assignment >> 2) & 1;
        expected += (x0 ^ x1) == target[0] && (x2 ^ 1) == target[1];
    }
    MeshValue *result = NULL;
    assert(example_affine_preimages(ctx, &affine, target, 2, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, expected);
    mesh_value_release(result);
}

static void check_constraint_count(MeshContext *ctx)
{
    const uint64_t rhs = 1;
    const MeshConstraintsInput constraints = {2, 4, boolean_ids, boolean_equations, boolean_matrix, &rhs};
    int64_t expected = 0;
    for (unsigned assignment = 0; assignment < 16; assignment++) {
        const unsigned x0 = assignment & 1, x1 = (assignment >> 1) & 1, x2 = (assignment >> 2) & 1;
        expected += (x0 ^ x1) == 1 && x2 == 0;
    }
    MeshValue *result = NULL;
    assert(example_constraint_count(ctx, &constraints, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, expected);
    mesh_value_release(result);
}

static void check_control_compare(MeshContext *ctx)
{
    const uint64_t control[] = {1, 2}, toggle[] = {0, 0, 0, 4}, unchanged[] = {0, 0, 0, 0};
    const MeshControlXorInput controlled = {5, 2, boolean_ids, control, toggle};
    const MeshControlXorInput identity = {5, 2, boolean_ids, control, unchanged};
    int64_t expected = 0;
    for (unsigned assignment = 0; assignment < 32; assignment++)
        expected += (assignment & 3) == 3;
    MeshValue *result = NULL;
    assert(example_control_compare(ctx, &controlled, &identity, NULL, &result) == MESH_OK);
    MeshValue *child = NULL;
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    expect_integer(ctx, child, 32 - expected);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    expect_integer(ctx, child, expected);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 2, &child) == MESH_OK);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, child, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == 5 * sizeof(uint64_t));
    const uint64_t *bits = blob.data;
    assert(bits[0] == 1 && bits[1] == 1);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(child);
    mesh_value_release(result);
}

static void check_product_set_count(MeshContext *ctx)
{
    const uint64_t arities[] = {2, 2, 2}, values[] = {0, 1, 1, 0, 1};
    const size_t offsets[] = {0, 2, 3, 5};
    const MeshProductSetInput set = {3, boolean_ids, arities, offsets, values};
    int64_t expected = 0;
    for (unsigned assignment = 0; assignment < 8; assignment++)
        expected += (assignment & 2) != 0;
    MeshValue *result = NULL;
    assert(example_product_set_count(ctx, &set, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, expected);
    mesh_value_release(result);
}

static void check_bdd_count(MeshContext *ctx)
{
    const MeshBddNode nodes[] = {{2, 0, 1}, {0, 2, 1}};
    const MeshBddInput bdd = {4, 2, 3, boolean_ids, nodes};
    int64_t expected = 0;
    for (unsigned assignment = 0; assignment < 16; assignment++)
        expected += (assignment & 5) != 0;
    MeshValue *result = NULL;
    assert(example_bdd_count(ctx, &bdd, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, expected);
    mesh_value_release(result);
}

static void check_graph_reachability(MeshContext *ctx)
{
    const size_t edge_offsets[] = {0, 1, 3, 3}, destinations[] = {1, 0, 2};
    const MeshGraphCsrInput graph = {3, 3, edge_offsets, destinations};
    const uint8_t adjacency[] = {2, 5, 0};
    MeshValue *result = NULL;
    MeshBlob blob = {0};
    for (unsigned start = 0; start < 3; start++) {
        uint64_t reached = UINT64_C(1) << start;
        for (unsigned step = 0; step < 3; step++) {
            for (unsigned v = 0; v < 3; v++) {
                if ((reached & (UINT64_C(1) << v)) != 0)
                    reached |= adjacency[v];
            }
        }
        assert(example_graph_reachability(ctx, &graph, start, NULL, &result) == MESH_OK);
        assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof(uint64_t) && *(const uint64_t *)blob.data == reached);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(result);
    }
}
