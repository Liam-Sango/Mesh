static void test_mixed_fusions(MeshContext *ctx, const MeshValue *value, const MeshAttr *condition)
{
    MeshGraph *graph = NULL;
    MeshNodeId input, product, conditioned, roots[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    const MeshRequest slice = {"function.condition", condition, 2};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const MeshNodeId pair[] = {input, input};
    assert(mesh_graph_add(graph, &multiply, pair, 2, &product) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &product, 1, &roots[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &slice, &input, 1, &conditioned) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &conditioned, 1, &roots[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, roots, 2) == MESH_OK);
    const MeshValue *inputs[] = {value};
    MeshPlan *plan = NULL;
    MeshBlob explanation = {0};
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == MESH_OK);
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert(strstr(explanation.data, "fusion=F01") && !strstr(explanation.data, "fusion=F03"));
    assert(strstr(explanation.data, "operation=function.condition"));
    MeshValue *outputs[2] = {0};
    assert(mesh_plan_run(ctx, plan, inputs, 1, outputs, 2) == MESH_OK);
    assert_result(ctx, outputs[0], "161");
    assert_result(ctx, outputs[1], "11");
    mesh_value_release(outputs[0]);
    mesh_value_release(outputs[1]);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
}

static size_t dense_control_row(uint64_t assignment, size_t n, size_t k, const uint64_t *control)
{
    size_t row = 0;
    for (size_t r = 0; r < k; ++r) {
        unsigned parity = 0;
        for (size_t axis = 0; axis < n; ++axis)
            parity += (unsigned)(((control[r] & assignment) >> axis) & 1u);
        row |= (size_t)(parity % 2) << r;
    }
    return row;
}

static MeshValue *test_control_map(MeshContext *ctx, const uint64_t axes[5], const uint64_t control[2],
                                  const uint64_t masks[4])
{
    const MeshControlXorInput input = {5, 2, axes, control, masks};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "bool.control_xor@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static void check_composed_control(MeshContext *ctx, MeshValue *composed, const uint64_t expected[32])
{
    uint64_t point[5];
    const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 5}};
    const MeshRequest evaluate = {"map.evaluate", &attr, 1};
    const MeshValue *in[] = {composed};
    for (size_t x = 0; x < 32; ++x) {
        for (size_t j = 0; j < 5; ++j) point[j] = (x >> j) & 1u;
        MeshValue *observed = NULL;
        assert(mesh_call(ctx, &evaluate, in, 1, NULL, &observed) == MESH_OK);
        MeshBlob bits = {0};
        assert(mesh_value_export(ctx, observed, "array/row-major-u64", NULL, 0, &bits) == MESH_OK);
        assert(bits.size == sizeof point);
        const uint64_t *actual = bits.data;
        for (size_t j = 0; j < 5; ++j) assert(actual[j] == ((expected[x] >> j) & 1u));
        mesh_blob_release(ctx, &bits);
        mesh_value_release(observed);
    }
}

static void test_control_fusion(MeshContext *ctx)
{
    const uint64_t axes[] = {9, 11, 17, 29, 41}, control[] = {7, 26};
    const uint64_t outer[] = {1, 12, 0, 19}, inner[] = {2, 0, 9, 1}, ref[] = {2, 12, 8, 1};
    MeshValue *maps[] = {
        test_control_map(ctx, axes, control, outer),
        test_control_map(ctx, axes, control, inner),
        test_control_map(ctx, axes, control, ref),
    };
    const MeshValue *values[] = {maps[0], maps[1], maps[2]};
    uint64_t composed[32], reference[32];
    int64_t agree = 0;
    bool order_matters = false;
    for (uint64_t x = 0; x < 32; ++x) {
        const size_t row = dense_control_row(x, 5, 2, control);
        const uint64_t middle = x ^ inner[row], reverse_middle = x ^ outer[row];
        composed[x] = middle ^ outer[dense_control_row(middle, 5, 2, control)];
        reference[x] = x ^ ref[row];
        agree += composed[x] == reference[x];
        order_matters |= composed[x] != (reverse_middle ^ inner[dense_control_row(reverse_middle, 5, 2, control)]);
    }
    assert(order_matters && agree > 0 && agree < 32);
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId inputs[3], product, result;
    for (size_t i = 0; i < 3; ++i) assert(mesh_graph_input(graph, i, &inputs[i]) == MESH_OK);
    const MeshRequest compose = {.operation_id = "map.compose"};
    assert(mesh_graph_add(graph, &compose, inputs, 2, &product) == MESH_OK);
    const MeshRequest compare = {.operation_id = "map.compare"};
    MeshNodeId args[] = {product, inputs[2]};
    assert(mesh_graph_add(graph, &compare, args, 2, &result) == MESH_OK);
    const MeshNodeId roots[] = {result, product};
    uint64_t first_witness = UINT64_MAX;
    size_t fused_work = 0;
    for (size_t i = 0; i < 3; ++i) {
        const size_t outputs = i == 2 ? 2 : 1;
        assert(mesh_graph_set_outputs(graph, roots, outputs) == MESH_OK);
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = i == 1;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &plan) == MESH_OK);
        MeshBlob explanation = {0};
        assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
        assert((strstr(explanation.data, "fusion=F04") != NULL) == (i == 0));
        assert((strstr(explanation.data, "operation=map.compose ") != NULL) == (i != 0));
        if (i) assert_fusion_skip(&explanation, "F04", i == 1 ? "disabled_by_policy" : "intermediate_observed");
        else assert(!strstr(explanation.data, "fusion_candidate="));
        mesh_blob_release(ctx, &explanation);
        MeshValue *results[2] = {0};
        const size_t before = mesh_context_usage(ctx).charged_work;
        assert(mesh_plan_run(ctx, plan, values, 3, results, outputs) == MESH_OK);
        const size_t work = mesh_context_usage(ctx).charged_work - before;
        if (i == 0) fused_work = work;
        if (i == 1) assert(fused_work < work);
        for (size_t j = 0; j < 2; ++j) {
            MeshValue *count = NULL;
            int64_t actual;
            assert(mesh_tuple_get(ctx, results[0], j, &count) == MESH_OK);
            assert(mesh_value_get_i64(ctx, count, &actual) == MESH_OK && actual == (j ? 32 - agree : agree));
            mesh_value_release(count);
        }
        MeshValue *witness = NULL;
        MeshBlob bytes = {0};
        assert(mesh_tuple_get(ctx, results[0], 2, &witness) == MESH_OK);
        assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &bytes) == MESH_OK);
        assert(bytes.size == 5 * sizeof(uint64_t));
        const uint64_t *bits = bytes.data;
        uint64_t point = 0;
        for (size_t j = 0; j < 5; ++j) {
            assert(bits[j] <= 1);
            point |= bits[j] << j;
        }
        assert(composed[point] != reference[point]);
        if (!i) first_witness = point;
        else assert(first_witness == point);
        mesh_blob_release(ctx, &bytes);
        mesh_value_release(witness);
        if (outputs == 2) check_composed_control(ctx, results[1], composed);
        mesh_value_release(results[1]);
        mesh_value_release(results[0]);
        mesh_plan_release(plan);
    }

    /* Axis order and control rows must match, even at equal dimensions. */
    const uint64_t reversed[] = {11, 9, 17, 29, 41}, other_control[] = {7, 18};
    MeshValue *incompatible[] = {
        test_control_map(ctx, reversed, control, inner),
        test_control_map(ctx, axes, other_control, inner),
    };
    assert(mesh_graph_set_outputs(graph, roots, 1) == MESH_OK);
    uint64_t identical_masks[4] = {0};
    for (uint64_t x = 0; x < 32; ++x)
        identical_masks[dense_control_row(x, 5, 2, control)] = x ^ composed[x];
    MeshValue *identical = test_control_map(ctx, axes, control, identical_masks);
    const MeshValue *equivalent[] = {maps[0], maps[1], identical};
    for (size_t disabled = 0; disabled < 2; ++disabled) {
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = disabled != 0;
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, equivalent, 3, &policy, &plan) == MESH_OK);
        MeshValue *comparison = NULL, *entry = NULL;
        assert(mesh_plan_run(ctx, plan, equivalent, 3, &comparison, 1) == MESH_OK);
        int64_t count;
        assert(mesh_tuple_get(ctx, comparison, 0, &entry) == MESH_OK);
        assert(mesh_value_get_i64(ctx, entry, &count) == MESH_OK && count == 32);
        mesh_value_release(entry);
        entry = NULL;
        assert(mesh_tuple_get(ctx, comparison, 1, &entry) == MESH_OK);
        assert(mesh_value_get_i64(ctx, entry, &count) == MESH_OK && count == 0);
        mesh_value_release(entry);
        entry = comparison;
        assert(mesh_tuple_get(ctx, comparison, 2, &entry) == MESH_INVALID && entry == comparison);
        mesh_value_release(comparison);
        mesh_plan_release(plan);
    }
    mesh_value_release(identical);
    for (size_t i = 0; i < 2; ++i) {
        const MeshValue *invalid[] = {maps[0], incompatible[i], maps[2]};
        MeshPolicy policy = mesh_policy_default();
        for (size_t disabled = 0; disabled < 2; ++disabled) {
            policy.disable_fusion = disabled != 0;
            MeshPlan *plan = NULL;
            assert(mesh_plan_compile(ctx, graph, invalid, 3, &policy, &plan) == MESH_OK);
            MeshValue *untouched = maps[0];
            assert(mesh_plan_run(ctx, plan, invalid, 3, &untouched, 1) == MESH_INVALID);
            assert(untouched == maps[0]);
            mesh_plan_release(plan);
        }
        mesh_value_release(incompatible[i]);
    }

    /* Compiling a replacement operation must preserve validation of compose. */
    const MeshAttr unexpected = {.key = "unexpected", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest bad_compose = {"map.compose", &unexpected, 1};
    assert(mesh_graph_add(graph, &bad_compose, inputs, 2, &args[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &compare, args, 2, &result) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &result, 1) == MESH_OK);
    for (size_t disabled = 0; disabled < 2; ++disabled) {
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = disabled != 0;
        MeshPlan *untouched = NULL;
        assert(mesh_plan_compile(ctx, graph, values, 3, &policy, &untouched) == MESH_INVALID);
        assert(untouched == NULL);
    }
    mesh_graph_release(graph);
    for (size_t i = 0; i < 3; ++i) mesh_value_release(maps[i]);
}

static int64_t dense_control_pullback(uint64_t assignment, size_t n, size_t k,
                                      const uint64_t *control, const uint64_t *masks,
                                      const int64_t *factors)
{
    const uint64_t image = assignment ^ masks[dense_control_row(assignment, n, k, control)];
    int64_t value = 0;
    for (size_t r = 0; r < 2; ++r) {
        int64_t product = n ? 1 : factors[r];
        for (size_t axis = 0; axis < n; ++axis)
            product *= factors[2 * (r * n + axis) + ((image >> axis) & 1u)];
        value += product;
    }
    return value;
}

static void check_control_pullback_guards(MeshContext *ctx, MeshValue *cp, MeshValue *map,
                                         MeshCpI64Input observable, MeshControlXorInput mapping)
{
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    assert(observable.axis_count == 8 && mapping.k == 3);
    uint64_t reordered[8], nonbinary[8];
    memcpy(reordered, observable.axis_ids, sizeof reordered);
    memcpy(nonbinary, observable.arities, sizeof nonbinary);
    reordered[0] = observable.axis_ids[1];
    reordered[1] = observable.axis_ids[0];
    nonbinary[0] = 1;
    nonbinary[1] = 3; /* Same factor count, with two incompatible local arities. */
    for (size_t i = 0; i < 2; ++i) {
        MeshCpI64Input invalid_pair = observable;
        if (i == 0) invalid_pair.axis_ids = reordered;
        else invalid_pair.arities = nonbinary;
        MeshValue *valid_import = NULL;
        assert(mesh_value_import(ctx, "function.cp@1", &invalid_pair, sizeof invalid_pair, &valid_import) == MESH_OK);
        const MeshValue *inputs[] = {valid_import, map};
        MeshValue *unchanged = cp;
        assert(mesh_call_specialist(ctx, "S15", &pullback, inputs, 2, NULL, &unchanged) == MESH_INVALID);
        assert(unchanged == cp);
        mesh_value_release(valid_import);
    }
    uint64_t dependent[] = {mapping.control[0], mapping.control[1], mapping.control[0] ^ mapping.control[1]};
    uint64_t padded[8];
    memcpy(padded, mapping.masks, sizeof padded);
    padded[0] |= UINT64_C(1) << mapping.n;
    const MeshControlXorInput invalid[] = {
        {mapping.n, mapping.k, mapping.axis_ids, dependent, mapping.masks},
        {mapping.n, mapping.k, mapping.axis_ids, mapping.control, padded},
    };
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *unchanged = map;
        assert(mesh_value_import(ctx, "bool.control_xor@1", &invalid[i], sizeof invalid[i], &unchanged) == MESH_INVALID);
        assert(unchanged == map);
    }
}

static void test_control_pullback(size_t n, size_t k, bool rank_refusal)
{
    uint64_t ids[8], arities[8], control[3], masks[8];
    int64_t factors[32] = {2, -1};
    const int64_t pattern[2][4][2] = {
        {{2, -1}, {1, 0}, {-1, 2}, {1, -2}},
        {{-2, 1}, {-1, 1}, {2, 1}, {-1, -2}},
    };
    const uint64_t mask_pattern[] = {0x96, 0x3b, 0xe1, 0x5d, 0xcb, 0x12, 0x64, 0xf7};
    const size_t rows = (size_t)1 << k, points = (size_t)1 << n;
    const uint64_t high = (points - 1) & ~(uint64_t)(rows - 1);
    for (size_t axis = 0; axis < n; ++axis) {
        ids[axis] = 91 - 3 * axis;
        arities[axis] = 2;
        for (size_t term = 0; term < 2; ++term)
            for (size_t x = 0; x < 2; ++x)
                factors[2 * (term * n + axis) + x] = pattern[term][axis % 4][x];
    }
    for (size_t row = 0; row < k; ++row) {
        /* A triangular pivot block guarantees full rank. Free columns add
         * overlapping parities, and masks can also change pivot bits. */
        control[row] = (UINT64_C(1) << row) | (row ? UINT64_C(1) << (row - 1) : 0) |
                       (mask_pattern[row] & high) | (high ? UINT64_C(1) << (n - 1) : 0);
    }
    for (size_t row = 0; row < rows; ++row)
        masks[row] = mask_pattern[row] & (points - 1);

    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 2 * rows * rows - (rank_refusal ? 1 : 0);
    config.budget.max_context_bits = k;
    config.budget.output_bytes = points * sizeof(int64_t);
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *cp = NULL, *map = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const MeshCpI64Input observable = {ids, arities, n, 2, factors, n ? 4 * n : 2};
    const MeshControlXorInput mapping = {n, k, ids, control, masks};
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    assert(mesh_value_import(ctx, "function.cp@1", &observable, sizeof observable, &cp) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.control_xor@1", &mapping, sizeof mapping, &map) == MESH_OK);
    const MeshValue *inputs[] = {cp, map};
    MeshValue *pulled = cp;
    const MeshApiStatus status = !rank_refusal && (n + k) % 2
                                     ? mesh_call(ctx, &pullback, inputs, 2, NULL, &pulled)
                                     : mesh_call_specialist(ctx, "S15.cp.control_pullback.v1", &pullback, inputs, 2,
                                                            NULL, &pulled);
    if (rank_refusal) {
        assert(status == MESH_BUDGET && pulled == cp);
    } else {
        assert(status == MESH_OK && pulled != cp);
        MeshValueInfo info;
        assert(mesh_value_describe(pulled, &info) == MESH_OK);
        assert(info.domain == MESH_DOMAIN_Q && info.guarantee == MESH_PRECISION_EXACT);
        assert(info.logical_axis_count == n && info.rank_upper <= 2 * rows * rows);
        MeshAttr range[] = {
            {.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = 0},
            {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = points},
        };
        MeshBlob block = {0};
        const MeshApiStatus export_status = mesh_value_export(ctx, pulled, "array/row-major-i64", range, 2, &block);
        if (export_status != MESH_OK)
            fprintf(stderr, "CP pullback n=%zu k=%zu readout: %s\n", n, k, mesh_status_string(export_status));
        assert(export_status == MESH_OK && block.size == points * sizeof(int64_t));
        const int64_t *actual = block.data;
        for (size_t offset = 0; offset < points; ++offset) {
            uint64_t assignment = 0;
            for (size_t axis = 0; axis < n; ++axis)
                assignment |= (uint64_t)((offset >> (n - 1 - axis)) & 1u) << axis;
            assert(actual[offset] == dense_control_pullback(assignment, n, k, control, masks, factors));
        }
        assert(mesh_context_usage(ctx).emitted_bytes == points * sizeof(int64_t));
        range[1].as.u64 = 1;
        MeshBlob unchanged = block;
        assert(mesh_value_export(ctx, pulled, "array/row-major-i64", range, 2, &unchanged) == MESH_BUDGET);
        assert(unchanged.data == block.data && unchanged.size == block.size);
        mesh_blob_release(ctx, &block);
        mesh_value_release(pulled);
        if (n == 8 && k == 3) check_control_pullback_guards(ctx, cp, map, observable, mapping);
    }
    mesh_value_release(map);
    mesh_value_release(cp);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (rank_refusal) {
        config.budget.max_context_bits = k - 1;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "function.cp@1", &observable, sizeof observable, &cp) == MESH_OK);
        map = cp;
        assert(mesh_value_import(ctx, "bool.control_xor@1", &mapping, sizeof mapping, &map) == MESH_BUDGET);
        assert(map == cp);
        mesh_value_release(cp);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void test_routed_conversion(MeshContext *ctx)
{
    const uint64_t axis[] = {9};
    const uint32_t one = 1;
    const uint64_t mask[] = {1};
    const uint8_t invert[] = {1};
    const MeshNumberInput coefficient[] = {{.numerator = {1, 1, &one}}};
    const MeshSymbolicInput function = {1, 1, axis, mask, coefficient, MESH_DOMAIN_Z};
    const MeshUnaryInput unary = {1, axis, invert};
    MeshValue *poly = NULL, *map = NULL;
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &function, sizeof function, &poly) ==
           MESH_OK);
    assert(mesh_value_import(ctx, "bool.unary_product@1", &unary, sizeof unary, &map) == MESH_OK);
    const MeshValue *inputs[] = {poly, map};
    const MeshRequest pullback = {.operation_id = "function.pullback"};
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId slots[2], root;
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &pullback, slots, 2, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan) == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert(strstr(explanation.data, "conversion=B03.") != NULL);
    assert(strstr(explanation.data, "conversion=B07.") != NULL);
    MeshValue *pulled = NULL;
    assert(mesh_plan_run(ctx, plan, inputs, 2, &pulled, 1) == MESH_OK);
    const MeshValue *pulled_input[] = {pulled};
    for (uint64_t bit = 0; bit <= 1; ++bit) {
        const MeshAttr x = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
        const MeshRequest eval = {"function.evaluate", &x, 1};
        MeshValue *at = NULL;
        assert(mesh_call(ctx, &eval, pulled_input, 1, NULL, &at) == MESH_OK);
        int64_t result;
        assert(mesh_value_get_i64(ctx, at, &result) == MESH_OK && result == (int64_t)(1 - bit));
        mesh_value_release(at);
    }
    const uint64_t renamed_axis[] = {10};
    const MeshUnaryInput renamed = {1, renamed_axis, invert};
    MeshValue *different_axis = NULL;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &renamed, sizeof renamed, &different_axis) ==
           MESH_OK);
    const MeshValue *replacement[] = {poly, different_axis};
    MeshValue *untouched = pulled;
    assert(mesh_plan_run(ctx, plan, replacement, 2, &untouched, 1) == MESH_STALE_PLAN &&
           untouched == pulled);
    mesh_value_release(different_axis);
    mesh_value_release(pulled);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(map);
    mesh_value_release(poly);
}

static int64_t relation_path_product(MeshDomain domain, int64_t left, int64_t right)
{
    if (domain == MESH_DOMAIN_BOOL) return left && right;
    if (domain == MESH_DOMAIN_MINPLUS)
        return left == INT64_MAX || right == INT64_MAX ? INT64_MAX : left + right;
    return left * right;
}

static int64_t relation_path_sum(MeshDomain domain, int64_t left, int64_t right)
{
    if (domain == MESH_DOMAIN_BOOL) return left || right;
    if (domain == MESH_DOMAIN_MINPLUS) return left < right ? left : right;
    return left + right;
}

static void relation_entries(MeshDomain domain, const int64_t *units, size_t count,
                             const uint32_t *denominator, uint32_t *magnitudes, MeshNumberInput *entries)
{
    for (size_t i = 0; i < count; ++i) {
        entries[i] = (MeshNumberInput){0};
        const int64_t number = units[i];
        if (domain == MESH_DOMAIN_MINPLUS && number == INT64_MAX) {
            entries[i].positive_infinity = true;
        } else if (number) {
            magnitudes[i] = (uint32_t)(number < 0 ? -number : number);
            entries[i].numerator = (MeshIntegerInput){number < 0 ? -1 : 1, 1, &magnitudes[i]};
            if (domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS)
                entries[i].denominator = (MeshIntegerInput){1, 1, denominator};
        }
    }
}
