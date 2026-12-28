static void check_unary_affine(MeshContext *ctx, MeshValue *affine, const uint64_t labels[4])
{
    MeshValueInfo info;
    assert(mesh_value_describe(affine, &info) == MESH_OK);
    assert(!strcmp(info.format_id, "bool.affine@1") && info.domain == MESH_DOMAIN_GF2);
    assert(info.guarantee == MESH_PRECISION_EXACT && info.logical_axis_count_known && info.logical_axis_count == 4);
    assert(info.stored_bytes >= 4 * sizeof(uint64_t)); /* One word of matrix per row. */
    const char *spaces[] = {"input", "output"};
    for (size_t space = 0; space < 2; ++space) {
        for (size_t i = 0; i < 4; ++i) {
            MeshAxisGroup axis;
            assert(mesh_value_axis_group(affine, spaces[space], i, &axis) == MESH_OK);
            assert(axis.id_base == labels[i] && axis.count == 1 && axis.arity == 2);
        }
        MeshAxisGroup untouched = {100, 20, 30};
        assert(mesh_value_axis_group(affine, spaces[space], 4, &untouched) == MESH_RANGE);
        assert(untouched.id_base == 100 && untouched.count == 20 && untouched.arity == 30);
    }
    assert(mesh_value_axis_group(affine, "domain", 0, &(MeshAxisGroup){0}) == MESH_INVALID);

    for (unsigned point = 0; point < 16; ++point) {
        const uint64_t bits[] = {point & 1, (point >> 1) & 1, (point >> 2) & 1, (point >> 3) & 1};
        const uint64_t expected[] = {0, 1 - bits[1], bits[2], 1};
        const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 4}};
        MeshValue *result = call_id(ctx, "S10", "map.evaluate", &affine, 1, &attr);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof expected && !memcmp(blob.data, expected, sizeof expected));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(result);
    }
}

static size_t check_unary_affine_budget(const MeshUnaryInput *input, size_t work_limit)
{
    MeshConfig config = mesh_config_default();
    if (work_limit)
        config.budget.work_units = work_limit;
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *source = NULL, *result = NULL;
    const MeshRequest convert = {.operation_id = "convert.affine"};
    MeshNodeId slot, root;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.unary_product@1", input, sizeof *input, &source) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &convert, &slot, 1, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    const MeshValue *args[] = {source};
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    const size_t before = mesh_context_usage(ctx).charged_work;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    const size_t after = mesh_context_usage(ctx).charged_work;
    assert(after > before);
    mesh_value_release(result);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    result = source;
    if (work_limit) {
        assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_BUDGET);
        assert(result == source && mesh_context_usage(ctx).live_bytes == live);
    } else {
        assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
        assert(mesh_context_usage(ctx).charged_work - after == after - before);
        mesh_value_release(result);
    }
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return after + (after - before);
}

static void test_unary_affine_bridge(void)
{
    const uint64_t labels[] = {91, 3, 77, 18};
    uint64_t caller_labels[] = {91, 3, 77, 18};
    uint8_t tables[] = {0, 1, 2, 3};
    MeshUnaryInput input = {4, caller_labels, tables};
    const MeshRequest convert = {.operation_id = "convert.affine"};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *pinned = NULL, *routed = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.unary_product@1", &input, sizeof input, &source) == MESH_OK);
    caller_labels[0] = caller_labels[1];
    MeshValue *untouched = source;
    /* Reject each malformed input independently. The imported source owns its arrays. */
    assert(mesh_value_import(ctx, "bool.unary_product@1", &input, sizeof input, &untouched) == MESH_INVALID);
    assert(untouched == source);
    caller_labels[0] = labels[0];
    tables[0] = 4;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &input, sizeof input, &untouched) == MESH_INVALID);
    assert(untouched == source);
    tables[0] = 0;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &input, sizeof input - 1, &untouched) == MESH_INVALID);
    assert(untouched == source);
    const MeshValue *args[] = {source};
    const MeshAttr extra = {.key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 4};
    const MeshRequest malformed = {"convert.affine", &extra, 1};
    assert(mesh_call_specialist(ctx, "B03.unary.affine.v1", &malformed, args, 1, NULL, &untouched) == MESH_INVALID);
    assert(untouched == source);
    caller_labels[0] = 89;
    tables[0] = 3;
    assert(mesh_call_specialist(ctx, "B03.unary.affine.v1", &convert, args, 1, NULL, &pinned) == MESH_OK);
    assert(mesh_call(ctx, &convert, args, 1, NULL, &routed) == MESH_OK);
    check_unary_affine(ctx, pinned, labels);
    check_unary_affine(ctx, routed, labels);
    mesh_value_release(routed);
    mesh_value_release(pinned);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    caller_labels[0] = labels[0];
    tables[0] = 0;
    /* Leave enough work for the first conversion, then reject the same plan
     * against the context's cumulative budget without replacing the result. */
    const size_t twice = check_unary_affine_budget(&input, 0);
    check_unary_affine_budget(&input, twice - 1);
}

static void check_map_bits(MeshContext *ctx, const char *pin, MeshValue *map,
                           const uint64_t *input, const uint64_t *expected, size_t n)
{
    const MeshAttr query = {"input", MESH_ATTR_U64_LIST, {.u64_list = {input, n}}};
    MeshValue *result = call_id(ctx, pin, "map.evaluate", &map, 1, &query);
    MeshBlob bits = {0};
    assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &bits) == MESH_OK);
    assert(bits.size == n * sizeof *expected && !memcmp(bits.data, expected, bits.size));
    mesh_blob_release(ctx, &bits);
    mesh_value_release(result);
}

static void test_packed_unary_affine(void)
{
    enum { MAX_AXES = 129 };
    uint64_t labels[MAX_AXES], input[MAX_AXES], expected[MAX_AXES];
    uint8_t tables[MAX_AXES];
    for (size_t i = 0; i < MAX_AXES; ++i) {
        labels[i] = 1000 - 3 * i;
        tables[i] = (uint8_t)((7 * i + 2) % 4);
    }
    const size_t counts[] = {64, 65, MAX_AXES};
    const MeshRequest convert = {.operation_id = "convert.affine"};
    size_t checks = 0;
    for (size_t c = 0; c < sizeof counts / sizeof *counts; ++c) {
        const size_t n = counts[c], words = (n + 63) / 64;
        const MeshUnaryInput typed = {n, labels, tables};
        for (size_t pattern = 0; pattern < 4; ++pattern) {
            MeshContext *ctx = NULL;
            MeshValue *source = NULL, *map = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "bool.unary_product@1", &typed, sizeof typed, &source) == MESH_OK);
            const MeshValue *args[] = {source};
            const MeshApiStatus status = pattern % 2 ?
                mesh_call_specialist(ctx, "B03.unary.affine.v1", &convert, args, 1, NULL, &map) :
                mesh_call(ctx, &convert, args, 1, NULL, &map);
            assert(status == MESH_OK);
            MeshValueInfo info;
            assert(mesh_value_describe(map, &info) == MESH_OK);
            assert(info.domain == MESH_DOMAIN_GF2 && info.logical_axis_count_known && info.logical_axis_count == n);
            assert(info.stored_bytes >= sizeof(uint64_t) * (2 * n + n * words + words));
            for (size_t i = 0; i < n; ++i) {
                MeshAxisGroup axis;
                assert(mesh_value_axis_group(map, "input", i, &axis) == MESH_OK && axis.id_base == labels[i]);
                assert(mesh_value_axis_group(map, "output", i, &axis) == MESH_OK && axis.id_base == labels[i]);
                input[i] = (pattern == 1 || (pattern == 2 && i % 64 == 0) || (pattern == 3 && i % 64 == 63));
                expected[i] = (tables[i] >> input[i]) & 1u;
            }
            check_map_bits(ctx, "S10.affine.evaluate.v1", map, input, expected, n);
            if (pattern % 2) checks += n;
            mesh_value_release(map);
            mesh_value_release(source);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
    printf("registration_oracle B03.unary.affine.v1 inputs=2 domain=2 case=multiword-unary-truth-tables checks=%zu\n",
           checks);
}

static void test_legacy_control_bridge_limits(void)
{
    enum { MAX_AXES = 129 };
    MeshNonlinearMap legacy;
    for (size_t i = 0; i < 16; ++i) legacy.mask[i] = (uint8_t)((3 * i + 5) % 16);
    const MeshNonlinearMap oracle = legacy;
    const char *format = "legacy.nonlinear_map@1";
    const char *pin = "B02.legacy.control.v1";
    MeshConfig config = mesh_config_default();
    config.budget.max_context_bits = 4;
    config.budget.work_units = 250000000;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &legacy, sizeof legacy, &source) == MESH_OK);
    const MeshValue *args[] = {source};
    MeshValue *unchanged = source;
    assert(mesh_value_import(ctx, format, &legacy, sizeof legacy - 1, &unchanged) == MESH_INVALID);
    legacy.mask[1] = 16;
    assert(mesh_value_import(ctx, format, &legacy, sizeof legacy, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 3}};
    const MeshRequest convert = {"convert.control_xor", &width, 1};
    const MeshRequest missing = {.operation_id = "convert.control_xor"};
    const size_t source_live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, pin, &missing, args, 1, NULL, &unchanged) == MESH_INVALID);
    assert(mesh_call_specialist(ctx, pin, &convert, args, 1, NULL, &unchanged) == MESH_INVALID);
    width.as.u64 = SIZE_MAX;
    assert(mesh_call_specialist(ctx, pin, &convert, args, 1, NULL, &unchanged) == MESH_RANGE);
    assert(unchanged == source && mesh_context_usage(ctx).live_bytes == source_live);

    const size_t counts[] = {4, 9, 64, 65, MAX_AXES};
    uint64_t input[MAX_AXES], expected[MAX_AXES];
    size_t packed_bytes = 0;
    for (size_t i = 0; i < sizeof counts / sizeof *counts; ++i) {
        const size_t n = counts[i];
        width.as.u64 = n;
        MeshValue *map = NULL;
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &convert, args, 1, NULL, &map) :
            mesh_call_specialist(ctx, pin, &convert, args, 1, NULL, &map);
        assert(status == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(map, &info) == MESH_OK);
        assert(!strcmp(info.format_id, "bool.control_xor@1") && info.domain == MESH_DOMAIN_GF2);
        assert(info.context_bits_upper == 4 && info.logical_axis_count_known && info.logical_axis_count == n);
        packed_bytes = info.stored_bytes;
        for (size_t j = 0; j < n; ++j) {
            MeshAxisGroup axis;
            assert(mesh_value_axis_group(map, "input", j, &axis) == MESH_OK);
            assert(axis.id_base == j && axis.count == 1 && axis.arity == 2);
        }
        for (unsigned syndrome = 0; syndrome < 16; ++syndrome) {
            unsigned tail = 0;
            for (size_t j = 4; j < n; ++j) {
                input[j] = ((unsigned)j + syndrome + (unsigned)(j / 64)) % 3 != 0;
                if (input[j]) tail ^= 1u << (j % 4);
            }
            for (size_t j = 0; j < 4; ++j) input[j] = ((syndrome ^ tail) >> j) & 1u;
            for (size_t j = 0; j < n; ++j) expected[j] = input[j];
            for (size_t j = 0; j < 4; ++j) expected[j] ^= (oracle.mask[syndrome] >> j) & 1u;
            check_map_bits(ctx, "S12.control.evaluate.v1", map, input, expected, n);
        }
        mesh_value_release(map);
    }
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.max_context_bits = 3;
    source = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &oracle, sizeof oracle, &source) == MESH_BUDGET && !source);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.max_context_bits = 4;
    config.budget.live_bytes = source_live + packed_bytes - 1;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, &oracle, sizeof oracle, &source) == MESH_OK);
    const MeshValue *packed_args[] = {source};
    unchanged = source;
    width.as.u64 = MAX_AXES;
    assert(mesh_call_specialist(ctx, pin, &convert, packed_args, 1, NULL, &unchanged) == MESH_BUDGET);
    assert(unchanged == source && mesh_context_usage(ctx).live_bytes == source_live);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_general_product_indicator(void)
{
    const uint64_t labels[] = {5, 8}, arities[] = {3, 2}, members[] = {0, 2, 1};
    const size_t offsets[] = {0, 2, 3}, empty_offsets[] = {0, 2, 2};
    MeshProductSetInput source = {2, labels, arities, offsets, members};
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = 64 * 1024;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    for (size_t variant = 0; variant < 3; ++variant) {
        if (variant == 1)
            source.offsets = empty_offsets;
        if (variant == 2)
            source.n = 0;
        MeshValue *set = NULL;
        assert(mesh_value_import(ctx, "set.product@1", &source, sizeof source, &set) == MESH_OK);
        MeshValue *indicator = call_id(ctx, "S13", "convert.indicator", &set, 1, NULL);
        MeshValueInfo info;
        assert(mesh_value_describe(indicator, &info) == MESH_OK && info.domain == MESH_DOMAIN_BOOL);
        assert(info.logical_axis_count_known && info.logical_axis_count == source.n && info.rank_upper == 1);
        assert(!strcmp(info.format_id, "function.cp@1"));
        const size_t points = source.n ? 6 : 1;
        for (uint64_t i = 0; i < points; ++i) {
            const uint64_t point[] = {i / 2, i % 2};
            const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST,
                                      .as.u64_list = {point, source.n}};
            MeshValue *answer = call_id(ctx, "S15", "function.evaluate", &indicator, 1, &indices);
            int64_t found;
            assert(mesh_value_get_i64(ctx, answer, &found) == MESH_OK);
            assert(found == (variant == 2 || (variant == 0 && point[0] != 1 && point[1] == 1)));
            mesh_value_release(answer);
        }
        MeshValue *count = call_id(ctx, "S13", "set.count", &set, 1, NULL);
        int64_t found;
        assert(mesh_value_get_i64(ctx, count, &found) == MESH_OK);
        assert(found == (variant == 2 ? 1 : variant == 1 ? 0 : 2));
        MeshProductSetInput invalid = source;
        invalid.n = SIZE_MAX;
        MeshValue *unchanged = set;
        assert(mesh_value_import(ctx, "set.product@1", &invalid, sizeof invalid, &unchanged) == MESH_RANGE);
        assert(unchanged == set);
        mesh_value_release(count);
        mesh_value_release(indicator);
        mesh_value_release(set);
    }
    const uint64_t wide = UINT64_C(1) << 20;
    const size_t one_offset[] = {0, 1};
    const MeshProductSetInput compact = {1, labels, &wide, one_offset, members};
    MeshValue *set = NULL;
    assert(mesh_value_import(ctx, "set.product@1", &compact, sizeof compact, &set) == MESH_OK);
    const MeshRequest convert = {.operation_id = "convert.indicator"};
    const MeshValue *args[] = {set};
    MeshValue *unchanged = set;
    const size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, "S13", &convert, args, 1, NULL, &unchanged) == MESH_BUDGET);
    assert(unchanged == set && mesh_context_usage(ctx).live_bytes == before);
    mesh_value_release(set);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_product_count_bounds(void)
{
    enum { AXES = 256, ARITY = 65536 };
    uint64_t ids[AXES], arities[AXES], values[AXES + 2], other_values[AXES + 1], images[AXES + 2];
    size_t offsets[AXES + 1], other_offsets[AXES + 1], used = 0, other_used = 0;
    for (size_t i = 0; i < AXES; ++i) {
        ids[i] = 7 + 3 * i;
        arities[i] = ARITY;
        offsets[i] = used;
        other_offsets[i] = other_used;
        values[used++] = other_values[other_used++] = i;
        if (i == 0 || i + 1 == AXES)
            values[used++] = ARITY - 1;
        if (i + 1 == AXES)
            other_values[other_used++] = ARITY - 1;
    }
    offsets[AXES] = used;
    other_offsets[AXES] = other_used;
    for (size_t i = 0; i < used; ++i)
        images[i] = 9;
    const MeshProductSetInput model = {AXES, ids, arities, offsets, values};
    const MeshProductSetInput other = {AXES, ids, arities, other_offsets, other_values};
    const MeshRequest count = {.operation_id = "set.count"};
    const MeshRequest intersection = {.operation_id = "set.intersect"};
    const MeshRequest convert = {.operation_id = "convert.indicator"};
    const MeshAttr image = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, used}};
    const MeshRequest map = {"set.map_coordinatewise", &image, 1};
    for (size_t width = 2; width <= 3; ++width) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = width;
        config.budget.live_bytes = 4 * 1024 * 1024;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *a = NULL, *b = NULL;
        assert(mesh_value_import(ctx, "set.product@1", &model, sizeof model, &a) == MESH_OK);
        assert(mesh_value_import(ctx, "set.product@1", &other, sizeof other, &b) == MESH_OK);
        const MeshValue *args[] = {a, b};
        MeshValue *out = a;
        if (width == 2) {
            assert(mesh_call_specialist(ctx, "S13.product.count.v1", &count, args, 1, NULL, &out) == MESH_BUDGET);
            assert(out == a);
        } else {
            assert(mesh_call(ctx, &count, args, 1, NULL, &out) == MESH_OK);
            int64_t value;
            assert(mesh_value_get_i64(ctx, out, &value) == MESH_OK && value == 4);
            mesh_value_release(out);
        }
        out = a;
        assert(mesh_call_specialist(ctx, "B04.product.indicator.v1", &convert, args, 1, NULL, &out) == MESH_BUDGET);
        assert(out == a);
        const MeshRequest operations[] = {intersection, map};
        for (size_t i = 0; i < 2; ++i) {
            MeshValue *set = NULL;
            assert(mesh_call(ctx, operations + i, args, i ? 1 : 2, NULL, &set) == MESH_OK);
            const MeshValue *input[] = {set};
            assert(mesh_call_specialist(ctx, "S13.product.count.v1", &count, input, 1, NULL, &out) == MESH_OK);
            int64_t value;
            assert(mesh_value_get_i64(ctx, out, &value) == MESH_OK && value == (i ? 1 : 2));
            mesh_value_release(out);
            mesh_value_release(set);
        }
        if (width == 3) {
            MeshGraph *graph = NULL;
            MeshPlan *plan = NULL;
            MeshNodeId inputs[2], set, result;
            assert(mesh_graph_create(ctx, &graph) == MESH_OK);
            for (size_t i = 0; i < 2; ++i)
                assert(mesh_graph_input(graph, i, inputs + i) == MESH_OK);
            assert(mesh_graph_add(graph, &intersection, inputs, 2, &set) == MESH_OK);
            assert(mesh_graph_add(graph, &count, &set, 1, &result) == MESH_OK);
            assert(mesh_graph_set_outputs(graph, &result, 1) == MESH_OK);
            assert(mesh_plan_compile(ctx, graph, args, 2, NULL, &plan) == MESH_OK);
            out = NULL;
            assert(mesh_plan_run(ctx, plan, args, 2, &out, 1) == MESH_OK);
            int64_t value;
            assert(mesh_value_get_i64(ctx, out, &value) == MESH_OK && value == 2);
            mesh_value_release(out);
            mesh_plan_release(plan);
            mesh_graph_release(graph);
        }
        mesh_value_release(b);
        mesh_value_release(a);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }

    const uint64_t large_arities[] = {UINT64_MAX, 2, UINT64_MAX};
    const uint64_t far_members[] = {UINT64_MAX - 1, 0, UINT64_MAX - 2};
    const size_t near_offsets[] = {0, 1, 2, 3};
    const MeshProductSetInput compact = {3, ids, large_arities, near_offsets, far_members};
    const MeshAttr point = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {far_members, 3}};
    const MeshRequest contains = {"set.contains", &point, 1};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *set = NULL;
    assert(mesh_value_import(ctx, "set.product@1", &compact, sizeof compact, &set) == MESH_OK);
    const MeshValue *args[] = {set};
    const MeshRequest scalar_ops[] = {count, contains};
    for (size_t i = 0; i < sizeof scalar_ops / sizeof *scalar_ops; ++i) {
        MeshValue *out = NULL;
        int64_t value;
        assert(mesh_call(ctx, scalar_ops + i, args, 1, NULL, &out) == MESH_OK);
        assert(mesh_value_get_i64(ctx, out, &value) == MESH_OK && value == 1);
        mesh_value_release(out);
    }
    MeshValue *out = set;
    assert(mesh_call_specialist(ctx, "B04.product.indicator.v1", &convert, args, 1, NULL, &out) == MESH_RANGE);
    assert(out == set);
    mesh_value_release(set);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_mixed_product_indicator(void)
{
    const uint64_t labels[] = {21, 5, 91, 4, 50}, arities[] = {3, 4, 2, 1, 5};
    const size_t offsets[] = {0, 2, 6, 7, 8, 10};
    const uint64_t members[] = {0, 2, 0, 1, 2, 3, 1, 0, 1, 4};
    uint64_t caller_members[sizeof members / sizeof *members];
    memcpy(caller_members, members, sizeof members);
    const MeshProductSetInput source = {5, labels, arities, offsets, caller_members};
    const MeshRequest convert = {.operation_id = "convert.indicator"};
    MeshContext *ctx = NULL;
    MeshValue *set = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "set.product@1", &source, sizeof source, &set) == MESH_OK);
    caller_members[0] = 1;
    const MeshValue *args[] = {set};
    const size_t descending[] = {0, 2, 6, 5, 8, 10};
    const uint64_t duplicate_axes[] = {21, 5, 91, 4, 5};
    const uint64_t duplicate_members[] = {0, 0, 0, 1, 2, 3, 1, 0, 1, 4};
    const uint64_t invalid_coordinate[] = {0, 3, 0, 1, 2, 3, 1, 0, 1, 4};
    const MeshProductSetInput malformed[] = {
        {5, duplicate_axes, arities, offsets, members}, {5, labels, arities, descending, members},
        {5, labels, arities, offsets, duplicate_members}, {5, labels, arities, offsets, invalid_coordinate},
    };
    MeshValue *unchanged = set;
    for (size_t i = 0; i < sizeof malformed / sizeof *malformed; ++i) {
        assert(mesh_value_import(ctx, "set.product@1", &malformed[i], sizeof malformed[i], &unchanged) == MESH_INVALID);
        assert(unchanged == set);
    }
    const MeshAttr unknown = {"unknown", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest bad = {"convert.indicator", &unknown, 1};
    assert(mesh_call_specialist(ctx, "B04.product.indicator.v1", &bad, args, 1, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == set);
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *indicator = NULL;
        const MeshApiStatus status = pinned ?
            mesh_call_specialist(ctx, "B04.product.indicator.v1", &convert, args, 1, NULL, &indicator) :
            mesh_call(ctx, &convert, args, 1, NULL, &indicator);
        assert(status == MESH_OK);
        MeshValueInfo info;
        assert(mesh_value_describe(indicator, &info) == MESH_OK && info.domain == MESH_DOMAIN_BOOL);
        assert(info.logical_axis_count_known && info.logical_axis_count == 5 && info.rank_upper == 1);
        for (size_t i = 0; i < 5; ++i) {
            MeshAxisGroup axis;
            assert(mesh_value_axis_group(indicator, "domain", i, &axis) == MESH_OK);
            assert(axis.id_base == labels[i] && axis.count == 1 && axis.arity == arities[i]);
        }
        for (uint64_t i = 0; i < 120; ++i) {
            const uint64_t point[] = {i / 40, i / 10 % 4, i / 5 % 2, 0, i % 5};
            const int64_t expected = point[0] != 1 && point[2] == 1 && (point[4] == 1 || point[4] == 4);
            const MeshAttr attr = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 5}}};
            MeshValue *value = call_id(ctx, "S15", "function.evaluate", &indicator, 1, &attr);
            int64_t actual;
            assert(mesh_value_get_i64(ctx, value, &actual) == MESH_OK && actual == expected);
            mesh_value_release(value);
        }
        MeshValue *any = call_id(ctx, "S15", "function.sum", &indicator, 1, NULL);
        int64_t any_member;
        assert(mesh_value_get_i64(ctx, any, &any_member) == MESH_OK && any_member == 1);
        mesh_value_release(any);
        mesh_value_release(indicator);
    }
    puts("registration_oracle B04.product.indicator.v1 inputs=0 domain=0 case=exhaustive-mixed-arity-indicator checks=121");
    MeshValue *count = call_id(ctx, "S13", "set.count", &set, 1, NULL);
    int64_t members_found;
    assert(mesh_value_get_i64(ctx, count, &members_found) == MESH_OK && members_found == 16);
    mesh_value_release(count);
    mesh_value_release(set);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    MeshConfig config = mesh_config_default();
    config.budget.max_rank = 0;
    set = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "set.product@1", &source, sizeof source, &set) == MESH_OK);
    const MeshValue *capped[] = {set};
    unchanged = set;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, "B04.product.indicator.v1", &convert, capped, 1, NULL, &unchanged) == MESH_BUDGET);
    assert(unchanged == set && mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(set);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void default_budget_rectangular_eval(void)
{
    enum { rows = 65, cols = 129, words = 3 };
    uint64_t input_ids[cols], output_ids[rows], matrix[rows * words] = {0}, bias[] = {0, 0};
    uint64_t point[cols], expected[rows];
    for (size_t col = 0; col < cols; ++col) {
        input_ids[col] = 301 - col;
        point[col] = col % 3 == 1;
    }
    for (size_t row = 0; row < rows; ++row) {
        const size_t left = row % 64, right = 64 + row;
        output_ids[row] = 101 + row;
        matrix[row * words + left / 64] |= UINT64_C(1) << (left % 64);
        matrix[row * words + right / 64] |= UINT64_C(1) << (right % 64);
        if (row % 2 == 0)
            bias[row / 64] |= UINT64_C(1) << (row % 64);
        expected[row] = point[left] ^ point[right] ^ (row % 2 == 0);
    }
    const MeshAffineGF2Input model = {rows, cols, input_ids, output_ids, matrix, bias};
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, cols}};
    const MeshRequest evaluate = {"map.evaluate", &query, 1};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *map = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &model, sizeof model, &map) == MESH_OK);
    matrix[0] = 0;
    output_ids[0] = 42;
    const MeshValue *args[] = {map};
    MeshValue *result = NULL;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S10.affine.evaluate.v1", &evaluate, args, 1, NULL, &result);
    if (status != MESH_OK)
        fprintf(stderr, "65x129 affine evaluation: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    MeshBlob bits = {0};
    assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &bits) == MESH_OK);
    assert(bits.size == sizeof expected && !memcmp(bits.data, expected, sizeof expected));
    mesh_blob_release(ctx, &bits);
    mesh_value_release(result);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
