#include <mesh/formats/discrete.h>
#include <mesh/formats/legacy.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *call_id(MeshContext *ctx, const char *id, const char *op, MeshValue *const *inputs,
                          size_t n, const MeshAttr *attr)
{
    MeshRequest req = {op, attr, attr ? 1 : 0};
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, id, &req, (const MeshValue *const *)inputs, n, NULL, &out) == MESH_OK);
    return out;
}
static MeshValue *call(MeshContext *ctx, const char *op, MeshValue *const *inputs, size_t n,
                       const MeshAttr *attr)
{
    return call_id(ctx, "S09", op, inputs, n, attr);
}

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

static MeshValue *discrete_import(MeshContext *ctx, const char *format, const void *input, size_t bytes)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, bytes, &value) == MESH_OK);
    return value;
}

static void count_i64(MeshContext *ctx, MeshValue *count, int64_t expected)
{
    int64_t got = -1;
    assert(mesh_value_get_i64(ctx, count, &got) == MESH_OK && got == expected);
    mesh_value_release(count);
}

static void discrete_reject(MeshContext *ctx, const char *pin, const MeshRequest *request, const MeshValue *const *args,
                            size_t count, MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *out = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = pin ? mesh_call_specialist(ctx, pin, request, args, count, NULL, &out)
                                     : mesh_call(ctx, request, args, count, NULL, &out);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", pin ? pin : request->operation_id,
                mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && out == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes);
}

static void discrete_bad_input(MeshContext *ctx, const char *format, const void *input, size_t bytes,
                               MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *out = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_import(ctx, format, input, bytes, &out) == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(out == sentinel && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void unpack_bits(uint64_t word, uint64_t *bits, size_t length)
{
    for (size_t i = 0; i < length; ++i)
        bits[i] = (word >> i) & 1u;
}

static void unary_registration_oracles(void)
{
    uint64_t labels[16], point[16], expected[16];
    uint8_t outer[16], inner[16];
    for (size_t i = 0; i < 16; ++i) {
        labels[i] = 100 - 3 * i;
        outer[i] = (uint8_t)(i / 4);
        inner[i] = (uint8_t)(i % 4);
    }
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const MeshUnaryInput first = {16, labels, outer}, second = {16, labels, inner};
    MeshValue *a = discrete_import(ctx, "bool.unary_product@1", &first, sizeof first);
    MeshValue *b = discrete_import(ctx, "bool.unary_product@1", &second, sizeof second);
    MeshValue *args[] = {a, b};
    MeshValue *composed = call_id(ctx, "S09.unary.compose.v1", "map.compose", args, 2, NULL);
    mesh_value_release(b);
    mesh_value_release(a);
    for (unsigned bit = 0; bit < 2; ++bit) {
        for (size_t i = 0; i < 16; ++i) {
            point[i] = bit;
            const unsigned intermediate = (inner[i] >> bit) & 1u;
            expected[i] = (outer[i] >> intermediate) & 1u;
        }
        check_map_bits(ctx, "S09.unary.evaluate.v1", composed, point, expected, 16);
    }
    mesh_value_release(composed);

    enum { axes = 5, states = 1 << axes };
    const uint8_t tables[] = {3, 1, 2, 0, 1};
    const MeshUnaryInput finite = {axes, labels, tables};
    MeshValue *f = discrete_import(ctx, "bool.unary_product@1", &finite, sizeof finite);
    int64_t multiplicities[states] = {0};
    for (uint64_t assignment = 0; assignment < states; ++assignment) {
        uint64_t image = 0;
        for (size_t i = 0; i < axes; ++i) {
            const uint64_t x = (assignment >> i) & 1u;
            image |= (uint64_t)((tables[i] >> x) & 1u) << i;
        }
        ++multiplicities[image];
    }
    int64_t image_count = 0;
    const MeshAttr target = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, axes}};
    for (uint64_t output = 0; output < states; ++output) {
        unpack_bits(output, point, axes);
        count_i64(ctx, call_id(ctx, "S09.unary.preimage_count.v1", "map.preimage_count", &f, 1, &target),
                  multiplicities[output]);
        image_count += multiplicities[output] != 0;
    }
    count_i64(ctx, call_id(ctx, "S09.unary.image_count.v1", "map.image_count", &f, 1, NULL), image_count);
    mesh_value_release(f);

    enum { wide = 129 };
    uint64_t all_ids[wide], target_bits[wide] = {0};
    uint8_t constants[wide] = {0};
    for (size_t i = 0; i < wide; ++i)
        all_ids[i] = 2 * i;
    const MeshUnaryInput many = {wide, all_ids, constants};
    f = discrete_import(ctx, "bool.unary_product@1", &many, sizeof many);
    const MeshAttr wide_target = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target_bits, wide}};
    MeshValue *count = call_id(ctx, "S09.unary.preimage_count.v1", "map.preimage_count", &f, 1, &wide_target);
    MeshBlob count_text = {0};
    assert(mesh_value_export(ctx, count, "text/canonical", NULL, 0, &count_text) == MESH_OK);
    assert(!strcmp(count_text.data, "1*2^129"));
    mesh_blob_release(ctx, &count_text);
    mesh_value_release(count);
    target_bits[128] = 1;
    count_i64(ctx, call_id(ctx, "S09.unary.preimage_count.v1", "map.preimage_count", &f, 1, &wide_target), 0);
    mesh_value_release(f);

    const MeshUnaryInput empty = {0, NULL, NULL};
    f = discrete_import(ctx, "bool.unary_product@1", &empty, sizeof empty);
    const MeshAttr no_target = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {NULL, 0}},
                   no_input = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {NULL, 0}};
    count_i64(ctx, call_id(ctx, "S09.unary.preimage_count.v1", "map.preimage_count", &f, 1, &no_target), 1);
    count_i64(ctx, call_id(ctx, "S09.unary.image_count.v1", "map.image_count", &f, 1, NULL), 1);
    MeshValue *result = call_id(ctx, "S09.unary.evaluate.v1", "map.evaluate", &f, 1, &no_input);
    MeshBlob no_bits = {0};
    assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &no_bits) == MESH_OK && no_bits.size == 0);
    mesh_blob_release(ctx, &no_bits);
    mesh_value_release(result);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S09.unary.compose.v1 inputs=2,2 domain=2 case=unary-table-composition checks=32");
    puts("registration_oracle S09.unary.evaluate.v1 inputs=2 domain=1 case=unary-table-observation checks=32");
    puts("registration_oracle S09.unary.preimage_count.v1 inputs=2 domain=3 case=finite-and-symbolic-fibres checks=35");
    puts("registration_oracle S09.unary.image_count.v1 inputs=2 domain=3 case=distinct-unary-images checks=2");
}

static uint64_t formula_image(const uint64_t *rows, size_t count, uint64_t bias, uint64_t point)
{
    uint64_t output = bias;
    for (size_t i = 0; i < count; ++i) {
        unsigned parity = 0;
        for (uint64_t overlap = rows[i] & point; overlap; overlap &= overlap - 1)
            parity ^= 1;
        output ^= (uint64_t)parity << i;
    }
    return output;
}

static void check_affine_evaluation(MeshContext *ctx, MeshValue *map, const uint64_t *input, size_t cols,
                                    const uint64_t *expected, size_t rows)
{
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {input, cols}};
    MeshValue *vector = call_id(ctx, "S10.affine.evaluate.v1", "map.evaluate", &map, 1, &query);
    MeshBlob output = {0};
    assert(mesh_value_export(ctx, vector, "array/row-major-u64", NULL, 0, &output) == MESH_OK);
    assert(output.size == rows * sizeof *expected && (!output.size || !memcmp(output.data, expected, output.size)));
    mesh_blob_release(ctx, &output);
    mesh_value_release(vector);
}

static void check_rectangular_map(MeshContext *ctx, MeshValue *map, size_t rows, size_t cols,
                                  const uint64_t *formula, uint64_t bias,
                                  const uint64_t *inner_formula, size_t inner_rows, uint64_t inner_bias)
{
    int64_t counts[64] = {0};
    uint64_t input[9], bits[6];
    for (uint64_t point = 0; point < (UINT64_C(1) << cols); ++point) {
        const uint64_t intermediate = inner_formula ? formula_image(inner_formula, inner_rows, inner_bias, point) : point;
        const uint64_t got = formula_image(formula, rows, bias, intermediate);
        ++counts[got];
        unpack_bits(point, input, cols);
        unpack_bits(got, bits, rows);
        check_affine_evaluation(ctx, map, input, cols, bits, rows);
    }
    int64_t image_count = 0;
    const MeshAttr query = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, rows}};
    for (uint64_t target = 0; target < (UINT64_C(1) << rows); ++target) {
        unpack_bits(target, bits, rows);
        count_i64(ctx, call_id(ctx, "S10.affine.preimage_count.v1", "map.preimage_count", &map, 1, &query),
                  counts[target]);
        image_count += counts[target] != 0;
    }
    count_i64(ctx, call_id(ctx, "S10.affine.image_count.v1", "map.image_count", &map, 1, NULL), image_count);
}

static void affine_rectangular_oracles(void)
{
    const uint64_t in_ids[] = {12, 4, 1, 6, 3, 55, 99, 2, 7}, middle_ids[] = {4, 22, 7, 6, 50, 91},
                   final_ids[] = {80, 51, 1, 91}, end_ids[] = {70, 1, 67};
    const uint64_t inner_rows[] = {0x127, 0x05a, 0x17d, 0x083, 0, 0x083}, outer_rows[] = {0x23, 0x15, 0x36, 0x36};
    const uint64_t inner_bias = 38, outer_bias = 3, end_rows[] = {3, 10, 12}, end_bias = 2;
    const MeshAffineGF2Input inner = {6, 9, in_ids, middle_ids, inner_rows, &inner_bias};
    const MeshAffineGF2Input outer = {4, 6, middle_ids, final_ids, outer_rows, &outer_bias};
    const MeshAffineGF2Input end = {3, 4, final_ids, end_ids, end_rows, &end_bias};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = discrete_import(ctx, "bool.affine@1", &outer, sizeof outer);
    MeshValue *right = discrete_import(ctx, "bool.affine@1", &inner, sizeof inner);
    MeshValue *operands[] = {left, right};
    MeshValue *composition = call_id(ctx, "S10.affine.compose.v1", "map.compose", operands, 2, NULL);
    check_rectangular_map(ctx, right, 6, 9, inner_rows, inner_bias, NULL, 0, 0);
    check_rectangular_map(ctx, left, 4, 6, outer_rows, outer_bias, NULL, 0, 0);

    const uint64_t identity_rows[] = {1, 2, 4, 8, 16, 32, 64, 128, 256}, zero = 0;
    const MeshAffineGF2Input identity = {9, 9, in_ids, in_ids, identity_rows, &zero};
    MeshValue *id = discrete_import(ctx, "bool.affine@1", &identity, sizeof identity);
    MeshValue *same_args[] = {composition, id};
    MeshValue *same = call_id(ctx, "S10.affine.compose.v1", "map.compose", same_args, 2, NULL);
    mesh_value_release(id);
    check_rectangular_map(ctx, same, 4, 9, outer_rows, outer_bias, inner_rows, 6, inner_bias);
    mesh_value_release(same);

    MeshValue *last = discrete_import(ctx, "bool.affine@1", &end, sizeof end);
    MeshValue *first_pair[] = {last, left};
    MeshValue *partial = call_id(ctx, "S10.affine.compose.v1", "map.compose", first_pair, 2, NULL);
    MeshValue *paths[][2] = {{last, composition}, {partial, right}};
    MeshValue *associated[] = {
        call_id(ctx, "S10.affine.compose.v1", "map.compose", paths[0], 2, NULL),
        call_id(ctx, "S10.affine.compose.v1", "map.compose", paths[1], 2, NULL),
    };
    mesh_value_release(partial);
    mesh_value_release(last);
    mesh_value_release(right);
    mesh_value_release(left);
    for (uint64_t point = 0; point < (UINT64_C(1) << 9); ++point) {
        const uint64_t middle = formula_image(inner_rows, 6, inner_bias, point);
        const uint64_t next = formula_image(outer_rows, 4, outer_bias, middle);
        const uint64_t want = formula_image(end_rows, 3, end_bias, next);
        uint64_t input[9], expected[3];
        unpack_bits(point, input, 9);
        unpack_bits(want, expected, 3);
        for (size_t order = 0; order < 2; ++order)
            check_affine_evaluation(ctx, associated[order], input, 9, expected, 3);
    }
    mesh_value_release(associated[1]);
    mesh_value_release(associated[0]);
    for (size_t i = 0; i < 9; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(composition, "input", i, &axis) == MESH_OK && axis.id_base == in_ids[i]);
    }
    for (size_t i = 0; i < 4; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(composition, "output", i, &axis) == MESH_OK && axis.id_base == final_ids[i]);
    }
    check_rectangular_map(ctx, composition, 4, 9, outer_rows, outer_bias, inner_rows, 6, inner_bias);
    mesh_value_release(composition);
    const uint64_t bias = 5;
    const MeshAffineGF2Input zero_width = {3, 0, NULL, final_ids, NULL, &bias},
                             no_output = {0, 3, in_ids, NULL, NULL, NULL};
    MeshValue *constant = discrete_import(ctx, "bool.affine@1", &zero_width, sizeof zero_width);
    MeshValue *empty = discrete_import(ctx, "bool.affine@1", &no_output, sizeof no_output);
    const uint64_t zero_rows[3] = {0, 0, 0};
    check_rectangular_map(ctx, constant, 3, 0, zero_rows, bias, NULL, 0, 0);
    check_rectangular_map(ctx, empty, 0, 3, NULL, 0, NULL, 0, 0);
    mesh_value_release(empty);
    mesh_value_release(constant);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S10.affine.compose.v1 inputs=2,2 domain=2 case=rectangular-and-associated-maps checks=2048");
    puts("registration_oracle S10.affine.evaluate.v1 inputs=2 domain=1 case=rectangular-boolean-formulas checks=2633");
    puts("registration_oracle S10.affine.preimage_count.v1 inputs=2 domain=3 case=enumerated-affine-fibres checks=121");
    puts("registration_oracle S10.affine.image_count.v1 inputs=2 domain=3 case=distinct-affine-images checks=6");
}

static void check_projection(MeshContext *ctx, MeshValue *system, const uint64_t *variable_ids,
                             const size_t *columns, size_t retained, const bool *solutions)
{
    enum { variables = 7, assignments = 1 << variables };
    const uint64_t identity[] = {1, 2, 4, 8}, equation_ids[] = {0, 1, 2, 3};
    uint64_t ids[4], bits = 0;
    bool extends[16] = {false};
    for (size_t i = 0; i < retained; ++i)
        ids[i] = variable_ids[columns[i]];
    for (uint64_t point = 0; point < assignments; ++point) {
        uint64_t projected = 0;
        for (size_t i = 0; i < retained; ++i)
            projected |= ((point >> columns[i]) & 1u) << i;
        extends[projected] |= solutions[point];
    }
    const MeshAttr retain = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ids, retained}};
    MeshValue *projection = call_id(ctx, "S11.constraints.project.v1", "constraints.project", &system, 1, &retain);
    for (size_t i = 0; i < retained; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(projection, "domain", i, &axis) == MESH_OK && axis.id_base == ids[i]);
    }
    int64_t distinct = 0;
    const MeshConstraintsInput singleton = {retained, retained, ids, equation_ids, identity, &bits};
    for (bits = 0; bits < (UINT64_C(1) << retained); ++bits) {
        MeshValue *fixed = discrete_import(ctx, "bool.constraints@1", &singleton, sizeof singleton);
        MeshValue *pair[] = {projection, fixed};
        MeshValue *intersection = call_id(ctx, "S11.constraints.intersect.v1", "constraints.intersect", pair, 2, NULL);
        mesh_value_release(fixed);
        count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &intersection, 1, NULL),
                  extends[bits]);
        mesh_value_release(intersection);
        distinct += extends[bits];
    }
    count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &projection, 1, NULL), distinct);
    mesh_value_release(projection);
}

static void default_budget_packed_counts(void)
{
    enum { ROWS = 97, COLS = 129, RANK = 96, WORDS = 3 };
    uint64_t ids[COLS], equations[ROWS], coefficients[ROWS * WORDS] = {0}, bias[2] = {0};
    uint64_t target[ROWS] = {0};
    for (size_t i = 0; i < COLS; ++i)
        ids[i] = 3 + 5 * i;
    for (size_t i = 0; i < ROWS; ++i) {
        equations[i] = 23 + 7 * i;
        const size_t source = i < RANK ? i : 0;
        const size_t pivot = (source + 40) % COLS, free = 7 + source % 33;
        coefficients[i * WORDS + pivot / 64] |= UINT64_C(1) << (pivot % 64);
        coefficients[i * WORDS + free / 64] |= UINT64_C(1) << (free % 64);
        if ((pivot % 3 == 0) != (free % 3 == 0))
            bias[i / 64] |= UINT64_C(1) << (i % 64);
    }
    const MeshAffineGF2Input model = {ROWS, COLS, ids, equations, coefficients, bias};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *affine = NULL, *system = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &model, sizeof model, &affine) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.constraints@1", &model, sizeof model, &system) == MESH_OK);
    const MeshAttr destination = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target, ROWS}};
    const MeshRequest requests[] = {{.operation_id = "map.image_count"}, {"map.preimage_count", &destination, 1},
                                    {.operation_id = "constraints.count"}};
    const MeshValue *inputs[] = {affine, system};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId a, b, nodes[3];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &a) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &b) == MESH_OK);
    for (size_t i = 0; i < 3; ++i)
        assert(mesh_graph_add(graph, &requests[i], i == 2 ? &b : &a, 1, nodes + i) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, nodes, 3) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan) == MESH_OK);
    MeshValue *results[3] = {NULL, NULL, NULL};
    assert(mesh_plan_run(ctx, plan, inputs, 2, results, 3) == MESH_OK);
    const char *expected[] = {"1*2^96", "1*2^33", "1*2^33"};
    for (size_t i = 0; i < 3; ++i) {
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, results[i], "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, expected[i]));
        mesh_blob_release(ctx, &text);
        mesh_value_release(results[i]);
    }
    target[ROWS - 1] = 1;
    MeshValue *empty = NULL;
    assert(mesh_call_specialist(ctx, "S10.affine.preimage_count.v1", &requests[1], inputs, 1, NULL, &empty) == MESH_OK);
    int64_t count;
    assert(mesh_value_get_i64(ctx, empty, &count) == MESH_OK && count == 0);
    mesh_value_release(empty);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(system);
    mesh_value_release(affine);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void rectangular_constraint_oracles(void)
{
    enum { variables = 7, assignments = 1 << variables };
    const uint64_t ids[] = {12, 67, 4, 43, 9, 53, 2}, equation_ids[] = {31, 5, 21, 17, 42},
                   rows[] = {0x09, 0x32, 0x44, 0x4d, 0x76};
    const size_t first_order[] = {6, 0, 3, 1}, second_order[] = {1, 3, 0, 6}, other_columns[] = {5, 4, 2};
    const uint64_t feasible_bias = 21;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    for (uint64_t extra = 0; extra <= 1; ++extra) {
        const uint64_t bias = feasible_bias ^ (extra << 4), left_bias = bias & 7, right_bias = bias >> 3;
        const MeshConstraintsInput first = {3, variables, ids, equation_ids, rows, &left_bias},
                                   second = {2, variables, ids, equation_ids + 3, rows + 3, &right_bias};
        MeshValue *pair[] = {discrete_import(ctx, "bool.constraints@1", &first, sizeof first),
                             discrete_import(ctx, "bool.constraints@1", &second, sizeof second)};
        MeshValue *system = call_id(ctx, "S11.constraints.intersect.v1", "constraints.intersect", pair, 2, NULL);
        mesh_value_release(pair[1]);
        mesh_value_release(pair[0]);
        bool satisfies[assignments];
        int64_t satisfying = 0;
        for (uint64_t point = 0; point < assignments; ++point) {
            satisfies[point] = formula_image(rows, 5, 0, point) == bias;
            satisfying += satisfies[point];
        }
        count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &system, 1, NULL), satisfying);
        if (extra) {
            const MeshRequest witness = {"constraints.witness", NULL, 0};
            const MeshValue *args[] = {system};
            discrete_reject(ctx, "S11.constraints.witness.v1", &witness, args, 1, system, MESH_RANGE);
        } else {
            const uint64_t canonical[] = {1, 0, 1, 0, 0, 0, 0};
            MeshValue *witness = call_id(ctx, "S11.constraints.witness.v1", "constraints.witness", &system, 1, NULL);
            MeshBlob result = {0};
            assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &result) == MESH_OK);
            assert(result.size == sizeof canonical && !memcmp(result.data, canonical, sizeof canonical));
            mesh_blob_release(ctx, &result);
            mesh_value_release(witness);
        }
        check_projection(ctx, system, ids, first_order, 4, satisfies);
        check_projection(ctx, system, ids, second_order, 4, satisfies);
        check_projection(ctx, system, ids, other_columns, 3, satisfies);
        check_projection(ctx, system, ids, NULL, 0, satisfies);
        mesh_value_release(system);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S11.constraints.project.v1 inputs=2 domain=2 case=enumerated-projection checks=82");
    puts("registration_oracle S11.constraints.intersect.v1 inputs=2,2 domain=2 case=enumerated-intersection checks=84");
    puts("registration_oracle S11.constraints.count.v1 inputs=2 domain=3 case=enumerated-constraint-count checks=92");
    puts("registration_oracle S11.constraints.witness.v1 inputs=2 domain=1 case=rectangular-canonical-witness checks=1");
}

static void packed_constraint_oracle(void)
{
    enum { rows = 66, variables = 65, words = 2 };
    uint64_t ids[variables], equation_ids[rows], matrix[rows * words] = {0}, bias[] = {1, 3};
    for (size_t i = 0; i < variables; ++i)
        ids[i] = 100 - i;
    for (size_t i = 0; i < rows; ++i)
        equation_ids[i] = 300 + i;
    /* x0 xor x64 = 1, x63 = 1, and a repeat of the first equation. */
    matrix[0] = matrix[1] = 1;
    matrix[64 * words] = UINT64_C(1) << 63;
    matrix[65 * words] = matrix[65 * words + 1] = 1;
    const MeshConstraintsInput model = {rows, variables, ids, equation_ids, matrix, bias};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *system = discrete_import(ctx, "bool.constraints@1", &model, sizeof model);
    matrix[0] = matrix[64 * words] = bias[0] = bias[1] = 0;
    MeshValue *count = call_id(ctx, "S11.constraints.count.v1", "constraints.count", &system, 1, NULL);
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, count, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, "1*2^63"));
    mesh_blob_release(ctx, &text);
    mesh_value_release(count);
    MeshValue *witness = call_id(ctx, "S11.constraints.witness.v1", "constraints.witness", &system, 1, NULL);
    const uint64_t expected[variables] = {[0] = 1, [63] = 1};
    MeshBlob values = {0};
    assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &values) == MESH_OK);
    assert(values.size == sizeof expected && !memcmp(values.data, expected, sizeof expected));
    mesh_blob_release(ctx, &values);
    mesh_value_release(witness);
    const uint64_t projected_ids[] = {ids[64], ids[0]};
    const MeshAttr retain = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {projected_ids, 2}};
    MeshValue *projection = call_id(ctx, "S11.constraints.project.v1", "constraints.project", &system, 1, &retain);
    mesh_value_release(system);
    count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &projection, 1, NULL), 2);
    const uint64_t eq = 1, mask = 3;
    for (uint64_t parity = 0; parity <= 1; ++parity) {
        const MeshConstraintsInput check = {1, 2, projected_ids, &eq, &mask, &parity};
        MeshValue *other = discrete_import(ctx, "bool.constraints@1", &check, sizeof check);
        MeshValue *pair[] = {projection, other};
        MeshValue *intersection = call_id(ctx, "S11.constraints.intersect.v1", "constraints.intersect", pair, 2, NULL);
        mesh_value_release(other);
        count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &intersection, 1, NULL), 2 * parity);
        mesh_value_release(intersection);
    }
    mesh_value_release(projection);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_packed_projection_oracle(void)
{
    enum { variables = 129, equations = 97, kept = 67, hidden_pivots = 40, relations = 8, stride = 3 };
    uint64_t variables_ids[variables], retained[kept], point[variables];
    uint64_t rows[equations * stride] = {0}, rhs[2] = {0}, equation_ids[equations];
    size_t permutation[variables], position[equations];
    for (size_t i = 0; i < variables; ++i) {
        permutation[i] = 37 * i % variables;
        variables_ids[i] = 511 - 3 * i;
        point[i] = (i ^ (i >> 2)) & 1u;
    }
    for (size_t i = 0; i < kept; ++i)
        retained[i] = variables_ids[permutation[i]];
    for (size_t i = 0; i < equations; ++i) {
        const size_t row = 19 * i % equations;
        position[i] = row;
        equation_ids[row] = 800 + i;
        if (i < hidden_pivots) {
            const size_t terms[] = {permutation[kept + i], permutation[i], permutation[(i + 13) % kept]};
            for (size_t t = 0; t < 3; ++t)
                rows[row * stride + terms[t] / 64] ^= UINT64_C(1) << (terms[t] % 64);
        } else {
            const size_t first = position[(5 * i) % hidden_pivots], second = position[(7 * i + 3) % hidden_pivots];
            for (size_t w = 0; w < stride; ++w)
                rows[row * stride + w] = rows[first * stride + w] ^ rows[second * stride + w];
            if (i < hidden_pivots + relations) {
                const size_t a = permutation[i - hidden_pivots], b = permutation[kept - 1 - (i - hidden_pivots)];
                rows[row * stride + a / 64] ^= UINT64_C(1) << (a % 64);
                rows[row * stride + b / 64] ^= UINT64_C(1) << (b % 64);
            }
        }
        uint64_t parity = 0;
        for (size_t j = 0; j < variables; ++j)
            parity ^= ((rows[row * stride + j / 64] >> (j % 64)) & 1u) & point[j];
        rhs[row / 64] |= parity << (row % 64);
    }
    const MeshConstraintsInput input = {equations, variables, variables_ids, equation_ids, rows, rhs};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *system = discrete_import(ctx, "bool.constraints@1", &input, sizeof input);
    const MeshAttr keep = {"retain", MESH_ATTR_U64_LIST, {.u64_list = {retained, kept}}};
    const MeshRequest project = {"constraints.project", &keep, 1}, witness = {.operation_id = "constraints.witness"};
    const MeshRequest count = {.operation_id = "constraints.count"};
    const MeshValue *args[] = {system};
    MeshValue *projected = NULL, *example = NULL;
    const MeshApiStatus project_status = mesh_call(ctx, &project, args, 1, NULL, &projected);
    if (project_status != MESH_OK)
        fprintf(stderr, "Wide packed projection returned %s\n", mesh_status_string(project_status));
    assert(project_status == MESH_OK);
    assert(mesh_call_specialist(ctx, "S11.constraints.witness.v1", &witness, args, 1, NULL, &example) == MESH_OK);
    MeshBlob vector = {0};
    assert(mesh_value_export(ctx, example, "array/row-major-u64", NULL, 0, &vector) == MESH_OK);
    assert(vector.size == variables * sizeof(uint64_t));
    const uint64_t *w = vector.data;
    for (size_t row = 0; row < equations; ++row) {
        uint64_t parity = 0;
        for (size_t j = 0; j < variables; ++j) {
            assert(w[j] < 2);
            parity ^= ((rows[row * stride + j / 64] >> (j % 64)) & 1u) & w[j];
        }
        assert(parity == ((rhs[row / 64] >> (row % 64)) & 1u));
    }
    mesh_blob_release(ctx, &vector);
    mesh_value_release(example);

    /* Forty independent hidden pivots and eight disjoint retained relations. */
    MeshValue *total = NULL;
    assert(mesh_call(ctx, &count, args, 1, NULL, &total) == MESH_OK);
    MeshBlob canonical = {0};
    assert(mesh_value_export(ctx, total, "text/canonical", NULL, 0, &canonical) == MESH_OK);
    assert(!strcmp(canonical.data, "1*2^81"));
    mesh_blob_release(ctx, &canonical);
    mesh_value_release(total);
    count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &projected, 1, NULL),
              INT64_C(1) << (kept - relations));

    uint64_t diagonal[kept * 2] = {0}, assigned[2] = {0};
    for (size_t i = 0; i < kept; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(projected, "domain", i, &axis) == MESH_OK && axis.id_base == retained[i]);
        diagonal[i * 2 + i / 64] = UINT64_C(1) << (i % 64);
        assigned[i / 64] |= point[permutation[i]] << (i % 64);
    }
    for (unsigned mask = 0; mask < 4; ++mask) {
        const uint64_t bits[] = {assigned[0] ^ (mask & 1u), assigned[1] ^ ((uint64_t)(mask >> 1) << 2)};
        const MeshConstraintsInput singleton = {kept, kept, retained, equation_ids, diagonal, bits};
        MeshValue *fixed = discrete_import(ctx, "bool.constraints@1", &singleton, sizeof singleton);
        MeshValue *pair[] = {projected, fixed};
        MeshValue *intersection = call_id(ctx, "S11.constraints.intersect.v1", "constraints.intersect", pair, 2, NULL);
        count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", &intersection, 1, NULL),
                  mask == 0 || mask == 3);
        mesh_value_release(intersection);
        mesh_value_release(fixed);
    }
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, outputs[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, &project, &slot, 1, &outputs[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &witness, &slot, 1, &outputs[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);

    /* The last generated equation is a dependent row. Flip its RHS
     * without changing the plan input signature. */
    const size_t dependent = position[equations - 1];
    rhs[dependent / 64] ^= UINT64_C(1) << (dependent % 64);
    MeshValue *inconsistent = discrete_import(ctx, "bool.constraints@1", &input, sizeof input);
    const MeshValue *replacement[] = {inconsistent};
    MeshValue *result[] = {system, projected};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, replacement, 1, result, 2) == MESH_RANGE);
    const MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
    assert(diagnostic.node == outputs[1] && !strcmp(diagnostic.operation_id, "constraints.witness"));
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(result[0] == system && result[1] == projected);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
           after.charged_work > before.charged_work);
    assert(mesh_plan_run(ctx, plan, args, 1, result, 2) == MESH_OK);
    count_i64(ctx, call_id(ctx, "S11.constraints.count.v1", "constraints.count", result, 1, NULL),
              INT64_C(1) << (kept - relations));
    mesh_value_release(result[0]);
    mesh_value_release(result[1]);
    mesh_value_release(inconsistent);
    mesh_plan_release(plan);
    mesh_value_release(projected);
    mesh_value_release(system);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_packed_affine_compose(void)
{
    enum { input_axes = 129, intermediate_axes = 97, output_axes = 67 };
    uint64_t input_ids[input_axes], intermediate_ids[intermediate_axes], output_ids[output_axes];
    uint64_t inner_rows[intermediate_axes * 3] = {0}, outer_rows[output_axes * 2] = {0};
    const uint64_t inner_bias[] = {UINT64_C(0x510009337700d122), UINT64_C(0x153100003)};
    const uint64_t outer_bias[] = {UINT64_C(0x913410ca56200f11), 5};
    for (size_t i = 0; i < input_axes; ++i)
        input_ids[i] = 3 * i + 9;
    for (size_t i = 0; i < intermediate_axes; ++i)
        intermediate_ids[i] = 600 - 2 * i;
    for (size_t i = 0; i < output_axes; ++i)
        output_ids[i] = 1000 + i;
    /* Mix each row in both operand words, including the last partial word. */
    for (size_t i = 0; i < intermediate_axes; ++i)
        for (size_t j = 0; j < input_axes; ++j)
            if ((i * 31 + j * 7 + (i ^ j)) % 11 < 3)
                inner_rows[i * 3 + j / 64] |= UINT64_C(1) << (j % 64);
    for (size_t i = 0; i < output_axes; ++i)
        for (size_t j = 0; j < intermediate_axes; ++j)
            if ((i * 19 + j * 21 + (i & j)) % 13 < 5)
                outer_rows[i * 2 + j / 64] |= UINT64_C(1) << (j % 64);

    const MeshAffineGF2Input inputs[] = {
        {output_axes, intermediate_axes, intermediate_ids, output_ids, outer_rows, outer_bias},
        {intermediate_axes, input_axes, input_ids, intermediate_ids, inner_rows, inner_bias},
    };
    const MeshRequest compose = {.operation_id = "map.compose"};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *maps[] = {discrete_import(ctx, "bool.affine@1", inputs, sizeof inputs[0]),
                         discrete_import(ctx, "bool.affine@1", inputs + 1, sizeof inputs[1])};
    const MeshValue *args[] = {maps[0], maps[1]};
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *combined = NULL;
        const MeshApiStatus status = pinned
            ? mesh_call_specialist(ctx, "S10.affine.compose.v1", &compose, args, 2, NULL, &combined)
            : mesh_call(ctx, &compose, args, 2, NULL, &combined);
        assert(status == MESH_OK);
        for (size_t pattern = 0; pattern < 3; ++pattern) {
            uint64_t point[input_axes], middle[intermediate_axes], expected[output_axes];
            for (size_t i = 0; i < input_axes; ++i)
                point[i] = pattern && (i + (i >> pattern)) % 3 == 0;
            for (size_t i = 0; i < intermediate_axes; ++i) {
                uint64_t p = (inner_bias[i / 64] >> (i % 64)) & 1u;
                for (size_t j = 0; j < input_axes; ++j)
                    if ((i * 31 + j * 7 + (i ^ j)) % 11 < 3)
                        p ^= point[j];
                middle[i] = p;
            }
            for (size_t i = 0; i < output_axes; ++i) {
                uint64_t p = (outer_bias[i / 64] >> (i % 64)) & 1u;
                for (size_t j = 0; j < intermediate_axes; ++j)
                    if ((i * 19 + j * 21 + (i & j)) % 13 < 5)
                        p ^= middle[j];
                expected[i] = p;
            }
            const MeshAttr at = {"input", MESH_ATTR_U64_LIST, {.u64_list = {point, input_axes}}};
            MeshValue *values = call_id(ctx, "S10.affine.evaluate.v1", "map.evaluate", &combined, 1, &at);
            MeshBlob actual = {0};
            assert(mesh_value_export(ctx, values, "array/row-major-u64", NULL, 0, &actual) == MESH_OK);
            assert(actual.size == sizeof expected && !memcmp(actual.data, expected, sizeof expected));
            mesh_blob_release(ctx, &actual);
            mesh_value_release(values);
        }
        mesh_value_release(combined);
    }
    mesh_value_release(maps[1]);
    mesh_value_release(maps[0]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void discrete_malformed_and_foreign(void)
{
    const uint64_t ids[] = {10, 8, 15}, different[] = {8, 10, 15}, duplicate[] = {10, 10, 15};
    const uint64_t rows[] = {3, 4, 7}, excess_rows[] = {3, 4, 15}, bias = 5, excess_bias = 13;
    const uint8_t tables[] = {2, 1, 3}, invalid_tables[] = {2, 1, 4};
    const MeshUnaryInput unary = {3, ids, tables}, invalid_unary = {3, ids, invalid_tables},
                         repeated_unary = {3, duplicate, tables};
    const MeshAffineGF2Input linear = {3, 3, ids, ids, rows, &bias}, other_linear = {3, 3, different, ids, rows, &bias},
                             repeated_ids = {3, 3, duplicate, ids, rows, &bias},
                             repeated_rows = {3, 3, ids, duplicate, rows, &bias},
                             bad_rows = {3, 3, ids, ids, excess_rows, &bias},
                             bad_bias = {3, 3, ids, ids, rows, &excess_bias};
    MeshContext *ctx = NULL, *other = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *map = discrete_import(ctx, "bool.affine@1", &linear, sizeof linear);
    MeshValue *product = discrete_import(ctx, "bool.unary_product@1", &unary, sizeof unary);
    MeshValue *system = discrete_import(ctx, "bool.constraints@1", &linear, sizeof linear);
    MeshValue *misordered_map = discrete_import(ctx, "bool.affine@1", &other_linear, sizeof other_linear);
    MeshValue *misordered_system = discrete_import(ctx, "bool.constraints@1", &other_linear, sizeof other_linear);
    MeshValue *foreign = discrete_import(other, "bool.affine@1", &linear, sizeof linear);
    discrete_bad_input(ctx, "bool.unary_product@1", &invalid_unary, sizeof invalid_unary, product, MESH_INVALID);
    discrete_bad_input(ctx, "bool.unary_product@1", &repeated_unary, sizeof repeated_unary, product, MESH_INVALID);
    const MeshAffineGF2Input *invalid[] = {&repeated_ids, &repeated_rows, &bad_rows, &bad_bias};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        discrete_bad_input(ctx, "bool.affine@1", invalid[i], sizeof linear, map, MESH_INVALID);
        discrete_bad_input(ctx, "bool.constraints@1", invalid[i], sizeof linear, system, MESH_INVALID);
    }

    const uint64_t invalid_bits[] = {0, 1, 2};
    MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {invalid_bits, 3}};
    MeshRequest request = {"map.evaluate", &attr, 1};
    const MeshValue *args[] = {product, NULL};
    discrete_reject(ctx, "S09.unary.evaluate.v1", &request, args, 1, product, MESH_INVALID);
    args[0] = map;
    discrete_reject(ctx, "S10.affine.evaluate.v1", &request, args, 1, map, MESH_INVALID);
    attr.as.u64_list.length = 2;
    discrete_reject(ctx, "S10.affine.evaluate.v1", &request, args, 1, map, MESH_INVALID);
    attr.key = "target";
    attr.as.u64_list.length = 3;
    request.operation_id = "map.preimage_count";
    discrete_reject(ctx, "S10.affine.preimage_count.v1", &request, args, 1, map, MESH_INVALID);
    args[0] = product;
    discrete_reject(ctx, "S09.unary.preimage_count.v1", &request, args, 1, product, MESH_INVALID);
    request = (MeshRequest){"map.compose", NULL, 0};
    args[0] = misordered_map;
    args[1] = map;
    discrete_reject(ctx, "S10.affine.compose.v1", &request, args, 2, map, MESH_INVALID);
    args[0] = map;
    args[1] = foreign;
    const MeshAccounting other_before = mesh_context_usage(other);
    discrete_reject(ctx, "S10.affine.compose.v1", &request, args, 2, map, MESH_INVALID);
    assert(mesh_context_usage(other).live_bytes == other_before.live_bytes);
    assert(mesh_context_usage(other).charged_work == other_before.charged_work);
    assert(mesh_context_destroy(other) == MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other) == MESH_OK);
    args[0] = system;
    args[1] = misordered_system;
    request = (MeshRequest){"constraints.intersect", NULL, 0};
    discrete_reject(ctx, "S11.constraints.intersect.v1", &request, args, 2, system, MESH_INVALID);
    attr.key = "retain";
    attr.as.u64_list.data = duplicate;
    request = (MeshRequest){"constraints.project", &attr, 1};
    discrete_reject(ctx, "S11.constraints.project.v1", &request, args, 1, system, MESH_INVALID);
    const uint64_t unknown[] = {ids[2], UINT64_MAX};
    attr.as.u64_list.data = unknown;
    attr.as.u64_list.length = 2;
    discrete_reject(ctx, "S11.constraints.project.v1", &request, args, 1, system, MESH_INVALID);
    mesh_value_release(misordered_system);
    mesh_value_release(misordered_map);
    mesh_value_release(system);
    mesh_value_release(product);
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct { size_t calls, fail_at, live; } DiscreteFault;

static void *discrete_alloc(void *state, size_t bytes)
{
    DiscreteFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *memory = malloc(bytes);
    assert(memory != NULL);
    ++fault->live;
    return memory;
}

static void *discrete_realloc(void *state, void *memory, size_t bytes)
{
    if (!memory)
        return discrete_alloc(state, bytes);
    DiscreteFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *updated = realloc(memory, bytes);
    assert(updated != NULL);
    return updated;
}

static void discrete_free(void *state, void *memory)
{
    DiscreteFault *fault = state;
    assert(memory != NULL && fault->live);
    --fault->live;
    free(memory);
}

typedef struct { const char *format; const void *input; size_t bytes; } DiscreteFixture;
typedef struct { const char *pin; MeshRequest request; size_t fixture, operands; } DiscreteCase;

static size_t sweep_discrete_import(MeshContext *ctx, DiscreteFault *fault, const DiscreteFixture *fixture,
                                    MeshValue **value)
{
    const size_t prior = fault->calls;
    *value = discrete_import(ctx, fixture->format, fixture->input, fixture->bytes);
    const size_t count = fault->calls - prior, live = fault->live;
    assert(count > 0);
    for (size_t i = 1; i <= count; ++i) {
        fault->fail_at = fault->calls + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        discrete_bad_input(ctx, fixture->format, fixture->input, fixture->bytes, *value, MESH_NOMEM);
        assert(fault->live == live && fault->calls >= fault->fail_at && mesh_context_usage(ctx).charged_work > work);
        fault->fail_at = 0;
    }
    return count;
}

static size_t sweep_discrete_call(MeshContext *ctx, DiscreteFault *fault, const DiscreteCase *test, MeshValue *input)
{
    const MeshValue *args[] = {input, input};
    const size_t prior = fault->calls, live = fault->live;
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, test->pin, &test->request, args, test->operands, NULL, &result) == MESH_OK);
    const size_t count = fault->calls - prior;
    mesh_value_release(result);
    assert(count > 0 && fault->live == live);
    for (size_t i = 1; i <= count; ++i) {
        fault->fail_at = fault->calls + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        discrete_reject(ctx, test->pin, &test->request, args, test->operands, input, MESH_NOMEM);
        assert(fault->live == live && fault->calls >= fault->fail_at && mesh_context_usage(ctx).charged_work > work);
        fault->fail_at = 0;
    }
    return count;
}

static MeshApiStatus discrete_cap_trial(const DiscreteCase *test, const DiscreteFixture *fixture,
                                       const MeshConfig *config, MeshAccounting *usage, bool *reached_call)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(config, &ctx) == MESH_OK);
    MeshValue *input = NULL;
    const MeshAccounting before_import = mesh_context_usage(ctx);
    MeshApiStatus status = mesh_value_import(ctx, fixture->format, fixture->input, fixture->bytes, &input);
    if (reached_call)
        *reached_call = status == MESH_OK;
    if (status == MESH_OK) {
        const MeshValue *args[] = {input, input};
        MeshValue *result = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = mesh_call_specialist(ctx, test->pin, &test->request, args, test->operands, NULL, &result);
        if (status == MESH_OK)
            mesh_value_release(result);
        else
            assert(result == input);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    } else {
        assert(input == NULL && mesh_context_usage(ctx).live_bytes == before_import.live_bytes);
    }
    assert(status == MESH_OK || status == MESH_BUDGET);
    if (usage)
        *usage = mesh_context_usage(ctx);
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void discrete_registration_resources(void)
{
    enum { unary_fixture, affine_fixture, constraints_fixture, fixture_count };
    const uint64_t ids[] = {10, 15, 8}, rows[] = {3, 4, 2}, bias = 1, query_bits[] = {1, 0, 1}, keep[] = {8, 10};
    const uint8_t tables[] = {2, 1, 3};
    const MeshUnaryInput unary = {3, ids, tables};
    const MeshAffineGF2Input linear = {3, 3, ids, ids, rows, &bias};
    const DiscreteFixture fixtures[fixture_count] = {{"bool.unary_product@1", &unary, sizeof unary},
                                                     {"bool.affine@1", &linear, sizeof linear},
                                                     {"bool.constraints@1", &linear, sizeof linear}};
    const MeshAttr input = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {query_bits, 3}},
                   target = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {query_bits, 3}},
                   retain = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {keep, 2}};
    const DiscreteCase cases[] = {
        {"S09.unary.compose.v1", {"map.compose", NULL, 0}, unary_fixture, 2},
        {"S09.unary.evaluate.v1", {"map.evaluate", &input, 1}, unary_fixture, 1},
        {"S09.unary.preimage_count.v1", {"map.preimage_count", &target, 1}, unary_fixture, 1},
        {"S09.unary.image_count.v1", {"map.image_count", NULL, 0}, unary_fixture, 1},
        {"B03.unary.affine.v1", {"convert.affine", NULL, 0}, unary_fixture, 1},
        {"S10.affine.compose.v1", {"map.compose", NULL, 0}, affine_fixture, 2},
        {"S10.affine.evaluate.v1", {"map.evaluate", &input, 1}, affine_fixture, 1},
        {"S10.affine.preimage_count.v1", {"map.preimage_count", &target, 1}, affine_fixture, 1},
        {"S10.affine.image_count.v1", {"map.image_count", NULL, 0}, affine_fixture, 1},
        {"S11.constraints.intersect.v1", {"constraints.intersect", NULL, 0}, constraints_fixture, 2},
        {"S11.constraints.count.v1", {"constraints.count", NULL, 0}, constraints_fixture, 1},
        {"S11.constraints.witness.v1", {"constraints.witness", NULL, 0}, constraints_fixture, 1},
        {"S11.constraints.project.v1", {"constraints.project", &retain, 1}, constraints_fixture, 1},
    };
    DiscreteFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, discrete_alloc, discrete_realloc, discrete_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *values[fixture_count];
    size_t import_faults = 0, call_faults = 0;
    for (size_t i = 0; i < fixture_count; ++i)
        import_faults += sweep_discrete_import(ctx, &fault, &fixtures[i], &values[i]);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const DiscreteCase *test = &cases[i];
        const DiscreteFixture *fixture = &fixtures[test->fixture];
        call_faults += sweep_discrete_call(ctx, &fault, test, values[test->fixture]);
        MeshConfig limits = mesh_config_default();
        limits.budget.work_units = SIZE_MAX;
        MeshAccounting usage;
        bool reached_call = false;
        assert(discrete_cap_trial(test, fixture, &limits, &usage, &reached_call) == MESH_OK && reached_call);
        const size_t work = usage.charged_work;
        assert(work > 1);
        limits.budget.work_units = work;
        assert(discrete_cap_trial(test, fixture, &limits, &usage, &reached_call) == MESH_OK && usage.charged_work == work);
        limits.budget.work_units = work - 1;
        assert(discrete_cap_trial(test, fixture, &limits, &usage, &reached_call) == MESH_BUDGET && reached_call);
        assert(usage.charged_work < work);
        limits.budget.work_units = SIZE_MAX;
        size_t low = 0, high = limits.budget.live_bytes;
        while (high - low > 1) {
            limits.budget.live_bytes = low + (high - low) / 2;
            if (discrete_cap_trial(test, fixture, &limits, NULL, NULL) == MESH_OK)
                high = limits.budget.live_bytes;
            else
                low = limits.budget.live_bytes;
        }
        limits.budget.live_bytes = high;
        assert(discrete_cap_trial(test, fixture, &limits, NULL, &reached_call) == MESH_OK && reached_call);
        limits.budget.live_bytes = low;
        assert(discrete_cap_trial(test, fixture, &limits, NULL, &reached_call) == MESH_BUDGET && reached_call);
    }
    for (size_t i = 0; i < fixture_count; ++i)
        mesh_value_release(values[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.live == 0);
    printf("S09-S11 and B03 exercised %zu import and %zu call allocation failures and adjacent work/live caps across %zu registrations\n",
           import_faults, call_faults, sizeof cases / sizeof cases[0]);
}

static void discrete_export_limits(void)
{
    const uint64_t ids[] = {11, 7, 6}, identity[] = {1, 2, 4}, bias = 3;
    const uint64_t zeros[] = {0, 0, 0}, expected[] = {1, 1, 0};
    const MeshAffineGF2Input linear = {3, 3, ids, ids, identity, &bias};
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {zeros, 3}};
    const MeshRequest requests[] = {{"map.evaluate", &query, 1}, {"constraints.witness", NULL, 0}};
    const char *formats[] = {"bool.affine@1", "bool.constraints@1"};
    const char *pins[] = {"S10.affine.evaluate.v1", "S11.constraints.witness.v1"};
    for (size_t op = 0; op < sizeof requests / sizeof requests[0]; ++op)
        for (size_t limit = sizeof expected - 1; limit <= sizeof expected; ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = limit;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *source = discrete_import(ctx, formats[op], &linear, sizeof linear);
            const MeshValue *args[] = {source};
            MeshValue *vector = NULL;
            if (limit == sizeof expected)
                assert(mesh_call(ctx, &requests[op], args, 1, NULL, &vector) == MESH_OK);
            else
                assert(mesh_call_specialist(ctx, pins[op], &requests[op], args, 1, NULL, &vector) == MESH_OK);
            MeshBlob result = {.size = 1};
            const MeshAccounting before = mesh_context_usage(ctx);
            const MeshApiStatus status = mesh_value_export(ctx, vector, "array/row-major-u64", NULL, 0, &result);
            const MeshAccounting after = mesh_context_usage(ctx);
            if (limit == sizeof expected) {
                assert(status == MESH_OK && result.size == limit && !memcmp(result.data, expected, limit));
                assert(after.emitted_bytes - before.emitted_bytes == limit);
                mesh_blob_release(ctx, &result);
            } else {
                assert(status == MESH_BUDGET && result.size == 1 && result.data == NULL);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            }
            mesh_value_release(vector);
            mesh_value_release(source);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
}

enum { CONTROL_AXES = 67, CONTROL_BITS = 3, ACTIVE_BITS = 7, CONTROL_CONTEXTS = 1 << CONTROL_BITS };
static const size_t active_columns[] = {0, 3, 10, 62, 63, 64, 66};
static const uint64_t control_rows[] = {0x21, 0x52, 0x54};
static const uint64_t inner_masks[] = {0x12, 0x24, 0x68, 0x42, 0x53, 0x01, 0x37, 0x14};
static const uint64_t outer_masks[] = {0x41, 0, 0x25, 0, 0x4c, 0x39, 0, 0x17};

static MeshValue *test_discrete_call(MeshContext *ctx, bool routed, const char *pin, const char *op,
                                    MeshValue *const *inputs, size_t n, const MeshAttr *attr)
{
    if (!routed) return call_id(ctx, pin, op, inputs, n, attr);
    const MeshRequest request = {op, attr, attr ? 1 : 0};
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &request, (const MeshValue *const *)inputs, n, NULL, &out) == MESH_OK);
    return out;
}

static void pack_control_rows(const uint64_t *rows, size_t row_count, uint64_t *packed)
{
    for (size_t i = 0; i < row_count; ++i) {
        packed[2 * i] = packed[2 * i + 1] = 0;
        for (size_t j = 0; j < ACTIVE_BITS; ++j) {
            const size_t axis = active_columns[j];
            packed[2 * i + axis / 64] |= ((rows[i] >> j) & 1) << (axis % 64);
        }
    }
}

static void control_coordinates(uint64_t point, bool free_bit, uint64_t coordinates[CONTROL_AXES])
{
    for (size_t i = 0; i < CONTROL_AXES; ++i) coordinates[i] = free_bit;
    for (size_t i = 0; i < ACTIVE_BITS; ++i) coordinates[active_columns[i]] = (point >> i) & 1;
}

static uint64_t control_apply(uint64_t point, const uint64_t masks[CONTROL_CONTEXTS])
{
    return point ^ masks[formula_image(control_rows, CONTROL_BITS, 0, point)];
}

static void check_control_axes(const MeshValue *map, const uint64_t ids[CONTROL_AXES])
{
    MeshValueInfo info;
    assert(mesh_value_describe(map, &info) == MESH_OK && info.domain == MESH_DOMAIN_GF2);
    assert(info.logical_axis_count == CONTROL_AXES && info.logical_axis_count_known);
    assert(info.context_bits_upper == CONTROL_BITS);
    const char *spaces[] = {"input", "output"};
    for (size_t s = 0; s < sizeof spaces / sizeof *spaces; ++s)
        for (size_t i = 0; i < CONTROL_AXES; ++i) {
            MeshAxisGroup group;
            assert(mesh_value_axis_group(map, spaces[s], i, &group) == MESH_OK);
            assert(group.id_base == ids[i] && group.count == 1 && group.arity == 2);
        }
}

static void check_control_comparison(MeshContext *ctx, MeshValue *comparison, size_t agreements)
{
    const size_t contexts = 1u << (ACTIVE_BITS - CONTROL_BITS);
    const size_t counts[] = {agreements / contexts, CONTROL_CONTEXTS - agreements / contexts};
    assert(agreements % contexts == 0 && counts[0] && counts[1]);
    size_t tuple_length = 0;
    assert(mesh_tuple_size(comparison, &tuple_length) == MESH_OK && tuple_length == 3);
    for (size_t i = 0; i < 2; ++i) {
        char expected[32];
        const int length = snprintf(expected, sizeof expected, "%zu*2^%d", counts[i], CONTROL_AXES - CONTROL_BITS);
        assert(length > 0 && (size_t)length < sizeof expected);
        MeshValue *count = NULL;
        MeshBlob text = {0};
        assert(mesh_tuple_get(ctx, comparison, i, &count) == MESH_OK);
        const size_t emitted = mesh_context_usage(ctx).emitted_bytes;
        int64_t unchanged = -17;
        assert(mesh_value_get_i64(ctx, count, &unchanged) == MESH_RANGE && unchanged == -17);
        assert(mesh_context_usage(ctx).emitted_bytes == emitted);
        assert(mesh_value_export(ctx, count, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(text.size == (size_t)length && !memcmp(text.data, expected, text.size));
        mesh_blob_release(ctx, &text);
        mesh_value_release(count);
    }
    MeshValue *witness = NULL;
    assert(mesh_tuple_get(ctx, comparison, 2, &witness) == MESH_OK);
    mesh_value_release(comparison);
    MeshBlob assignment = {0};
    assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &assignment) == MESH_OK);
    assert(assignment.size == CONTROL_AXES * sizeof(uint64_t));
    const uint64_t *bits = assignment.data;
    for (size_t i = 0; i < CONTROL_AXES; ++i) assert(bits[i] <= 1);
    uint64_t point = 0;
    for (size_t i = 0; i < ACTIVE_BITS; ++i) point |= bits[active_columns[i]] << i;
    const uint64_t inner = control_apply(point, inner_masks);
    assert(control_apply(inner, outer_masks) != inner);
    mesh_blob_release(ctx, &assignment);
    mesh_value_release(witness);
}

static void wide_control_oracles(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    uint64_t ids[CONTROL_AXES], reordered[CONTROL_AXES], control[2 * CONTROL_BITS], other_control[2 * CONTROL_BITS];
    uint64_t outer_packed[2 * CONTROL_CONTEXTS], inner_packed[2 * CONTROL_CONTEXTS];
    for (size_t i = 0; i < CONTROL_AXES; ++i) ids[i] = reordered[i] = 1000 - 3 * i;
    reordered[63] = ids[64];
    reordered[64] = ids[63];
    const uint64_t other_rows[] = {0x21, 0x52, 0x14};
    pack_control_rows(control_rows, CONTROL_BITS, control);
    pack_control_rows(other_rows, CONTROL_BITS, other_control);
    pack_control_rows(outer_masks, CONTROL_CONTEXTS, outer_packed);
    pack_control_rows(inner_masks, CONTROL_CONTEXTS, inner_packed);
    const MeshControlXorInput outer_input = {CONTROL_AXES, CONTROL_BITS, ids, control, outer_packed},
                              inner_input = {CONTROL_AXES, CONTROL_BITS, ids, control, inner_packed},
                              reordered_input = {CONTROL_AXES, CONTROL_BITS, reordered, control, inner_packed},
                              other_input = {CONTROL_AXES, CONTROL_BITS, ids, other_control, inner_packed};
    MeshValue *outer = discrete_import(ctx, "bool.control_xor@1", &outer_input, sizeof outer_input);
    MeshValue *inner = discrete_import(ctx, "bool.control_xor@1", &inner_input, sizeof inner_input);
    MeshValue *wrong_order = discrete_import(ctx, "bool.control_xor@1", &reordered_input, sizeof reordered_input);
    MeshValue *wrong_control = discrete_import(ctx, "bool.control_xor@1", &other_input, sizeof other_input);
    other_control[4] = other_control[2];
    other_control[5] = other_control[3];
    discrete_bad_input(ctx, "bool.control_xor@1", &other_input, sizeof other_input, outer, MESH_INVALID);
    inner_packed[2 * CONTROL_CONTEXTS - 1] |= UINT64_C(1) << 3;
    discrete_bad_input(ctx, "bool.control_xor@1", &inner_input, sizeof inner_input, inner, MESH_INVALID);

    const uint64_t input_rows[] = {0x21, 0x12, 0x04}, output_rows[] = {0x04, 0x18, 0x21};
    const uint64_t equations[] = {87, 111, 81}, input_rhs = 5;
    uint64_t input_matrix[6], output_matrix[6], output_rhs = 0;
    pack_control_rows(input_rows, 3, input_matrix);
    pack_control_rows(output_rows, 3, output_matrix);
    const MeshConstraintsInput input_system = {3, CONTROL_AXES, ids, equations, input_matrix, &input_rhs},
                               output_system = {3, CONTROL_AXES, ids, equations, output_matrix, &output_rhs},
                               reordered_system = {3, CONTROL_AXES, reordered, equations, output_matrix, &output_rhs};
    MeshValue *input_constraint = discrete_import(ctx, "bool.constraints@1", &input_system, sizeof input_system);
    MeshValue *wrong_constraint = discrete_import(ctx, "bool.constraints@1", &reordered_system, sizeof reordered_system);
    const MeshRequest compose_req = {.operation_id = "map.compose"}, compare_req = {.operation_id = "map.compare"},
                      count_req = {.operation_id = "map.count_constraints"};
    /* Only seven input bits affect the controls, masks and constraints.
     * Every enumerated point therefore represents 2^60 assignments. */
    for (unsigned routed = 0; routed < 2; ++routed) {
        MeshValue *pair[] = {outer, inner};
        MeshValue *composed = test_discrete_call(ctx, routed, "S12.control.compose.v1", "map.compose", pair, 2, NULL);
        check_control_axes(composed, ids);
        uint64_t counts[8] = {0};
        size_t agrees = 0;
        for (uint64_t point = 0; point < (1u << ACTIVE_BITS); ++point) {
            const uint64_t intermediate = control_apply(point, inner_masks);
            const uint64_t expected = control_apply(intermediate, outer_masks);
            agrees += expected == intermediate;
            if (formula_image(input_rows, 3, 0, point) == input_rhs)
                ++counts[formula_image(output_rows, 3, 0, expected)];
            uint64_t coordinates[CONTROL_AXES], answer[CONTROL_AXES];
            control_coordinates(point, point % 2, coordinates);
            control_coordinates(expected, point % 2, answer);
            const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinates, CONTROL_AXES}};
            MeshValue *evaluated = test_discrete_call(ctx, routed, "S12.control.evaluate.v1", "map.evaluate", &composed, 1, &attr);
            MeshBlob blob = {0};
            assert(mesh_value_export(ctx, evaluated, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
            assert(blob.size == sizeof answer && !memcmp(blob.data, answer, sizeof answer));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(evaluated);
        }
        MeshValue *comparison[] = {composed, inner}, *fusion[] = {outer, inner, inner};
        check_control_comparison(ctx, test_discrete_call(ctx, routed, "S12.control.compare.v1", "map.compare",
                                                       comparison, 2, NULL), agrees);
        check_control_comparison(ctx, test_discrete_call(ctx, routed, "F04.control.compare_composed.v1", "map.compare_composed",
                                                       fusion, 3, NULL), agrees);
        for (output_rhs = 0; output_rhs < 8; ++output_rhs) {
            MeshValue *target = discrete_import(ctx, "bool.constraints@1", &output_system, sizeof output_system);
            MeshValue *args[] = {composed, input_constraint, target};
            assert(counts[output_rhs] <= INT64_MAX >> (CONTROL_AXES - ACTIVE_BITS));
            count_i64(ctx, test_discrete_call(ctx, routed, "S12.control.count_constraints.v1", "map.count_constraints", args, 3, NULL),
                      (int64_t)(counts[output_rhs] << (CONTROL_AXES - ACTIVE_BITS)));
            mesh_value_release(target);
        }
        const MeshValue *order_args[] = {outer, wrong_order}, *control_args[] = {outer, wrong_control},
                        *constraint_args[] = {composed, input_constraint, wrong_constraint};
        discrete_reject(ctx, routed ? NULL : "S12.control.compose.v1", &compose_req, order_args, 2, outer, MESH_INVALID);
        discrete_reject(ctx, routed ? NULL : "S12.control.compose.v1", &compose_req, control_args, 2, outer, MESH_INVALID);
        discrete_reject(ctx, routed ? NULL : "S12.control.compare.v1", &compare_req, control_args, 2, outer, MESH_INVALID);
        discrete_reject(ctx, routed ? NULL : "S12.control.count_constraints.v1", &count_req, constraint_args, 3,
                        outer, MESH_INVALID);
        uint64_t invalid_point[CONTROL_AXES] = {0};
        invalid_point[CONTROL_AXES - 1] = 2;
        const MeshAttr bad_query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {invalid_point, CONTROL_AXES}};
        const MeshRequest evaluate = {"map.evaluate", &bad_query, 1};
        const MeshValue *query_args[] = {composed};
        discrete_reject(ctx, routed ? NULL : "S12.control.evaluate.v1", &evaluate, query_args, 1, outer, MESH_INVALID);
        mesh_value_release(composed);
    }
    mesh_value_release(wrong_constraint);
    mesh_value_release(input_constraint);
    mesh_value_release(wrong_control);
    mesh_value_release(wrong_order);
    mesh_value_release(inner);
    mesh_value_release(outer);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S12.control.compose.v1 inputs=2,2 domain=2 case=packed-control-composition checks=256");
    puts("registration_oracle S12.control.evaluate.v1 inputs=2 domain=1 case=packed-control-values checks=256");
    puts("registration_oracle S12.control.compare.v1 inputs=2,2 domain=3 case=packed-control-comparison checks=2");
    puts("registration_oracle S12.control.count_constraints.v1 inputs=2,2,2 domain=1 case=packed-control-counts checks=16");
    puts("registration_oracle F04.control.compare_composed.v1 inputs=2,2,2 domain=3 case=packed-fused-comparison checks=2");
}

enum { PRODUCT_AXES = 4, PRODUCT_POINTS = 5 * 3 * 4 * 2 };
static const uint64_t product_ids[] = {7, 3, UINT64_MAX, 44};
static const uint64_t product_arities[] = {5, 3, 4, 2};
static const size_t product_offsets[] = {0, 4, 6, 9, 11};
static const uint64_t product_values[] = {0, 1, 3, 4, 0, 2, 0, 2, 3, 0, 1};
static const MeshProductSetInput mixed_product = {PRODUCT_AXES, product_ids, product_arities,
                                                   product_offsets, product_values};

static void product_point(size_t flat, uint64_t point[PRODUCT_AXES])
{
    for (size_t i = PRODUCT_AXES; i > 0; --i) {
        point[i - 1] = flat % product_arities[i - 1];
        flat /= product_arities[i - 1];
    }
}

static size_t product_flat(const uint64_t point[PRODUCT_AXES])
{
    size_t flat = 0;
    for (size_t i = 0; i < PRODUCT_AXES; ++i)
        flat = flat * (size_t)product_arities[i] + (size_t)point[i];
    return flat;
}

static bool product_has(const MeshProductSetInput *set, const uint64_t point[PRODUCT_AXES])
{
    for (size_t i = 0; i < PRODUCT_AXES; ++i) {
        bool exists = false;
        for (size_t j = set->offsets[i]; j < set->offsets[i + 1]; ++j)
            exists |= set->values[j] == point[i];
        if (!exists) return false;
    }
    return true;
}

static void check_product_truth_table(MeshContext *ctx, bool routed, MeshValue *value,
                                      const bool expected[PRODUCT_POINTS])
{
    for (size_t i = 0; i < PRODUCT_AXES; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(value, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == product_ids[i] && axis.arity == product_arities[i] && axis.count == 1);
    }
    int64_t total = 0;
    for (size_t i = 0; i < PRODUCT_POINTS; ++i) {
        uint64_t point[PRODUCT_AXES];
        product_point(i, point);
        const MeshAttr attr = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PRODUCT_AXES}};
        count_i64(ctx, test_discrete_call(ctx, routed, "S13.product.contains.v1", "set.contains", &value, 1, &attr),
                  expected[i]);
        total += expected[i];
    }
    count_i64(ctx, test_discrete_call(ctx, routed, "S13.product.count.v1", "set.count", &value, 1, NULL), total);
}

static void mixed_product_oracles(void)
{
    const size_t right_offsets[] = {0, 3, 5, 7, 8};
    const uint64_t right_values[] = {1, 2, 4, 1, 2, 1, 3, 1}, different_arities[] = {6, 3, 4, 2},
                   reordered_ids[] = {3, 7, UINT64_MAX, 44}, duplicates[] = {7, 7, UINT64_MAX, 44};
    const MeshProductSetInput right = {PRODUCT_AXES, product_ids, product_arities, right_offsets, right_values},
                              wrong_domain = {PRODUCT_AXES, product_ids, different_arities, right_offsets, right_values},
                              wrong_order = {PRODUCT_AXES, reordered_ids, product_arities, right_offsets, right_values},
                              duplicate_labels = {PRODUCT_AXES, duplicates, product_arities, right_offsets, right_values};
    const uint64_t images[] = {4, 1, 4, 2, 1, 1, 3, 2, 3, 1, 0};
    const uint64_t reduced_images[] = {4, 0, 1, 2, 0, UINT64_MAX, UINT64_MAX, UINT64_MAX,
                                      UINT64_MAX, UINT64_MAX, UINT64_MAX};
    /* Images indexed by ambient coordinates for the dense oracle. */
    const uint64_t image_by_coordinate[PRODUCT_AXES][5] = {{4, 1, 0, 4, 2}, {1, 0, 1}, {3, 0, 2, 3}, {1, 0}},
                   reduced_image_by_coordinate[PRODUCT_AXES][5] = {{0, 4, 0, 0, 0}, {0, 0, 1}, {0, 0, 0, 2}, {0, 0}};
    bool intersection[PRODUCT_POINTS] = {0}, mapped[PRODUCT_POINTS] = {0}, reduced[PRODUCT_POINTS] = {0};
    for (size_t i = 0; i < PRODUCT_POINTS; ++i) {
        uint64_t x[PRODUCT_AXES], y[PRODUCT_AXES], z[PRODUCT_AXES];
        product_point(i, x);
        if (!product_has(&mixed_product, x)) continue;
        intersection[i] = product_has(&right, x);
        for (size_t j = 0; j < PRODUCT_AXES; ++j) {
            y[j] = image_by_coordinate[j][x[j]];
            z[j] = reduced_image_by_coordinate[j][x[j]];
        }
        mapped[product_flat(y)] = true;
        if (intersection[i]) reduced[product_flat(z)] = true;
    }
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *left = discrete_import(ctx, "set.product@1", &mixed_product, sizeof mixed_product);
    MeshValue *rhs = discrete_import(ctx, "set.product@1", &right, sizeof right);
    MeshValue *reversed = discrete_import(ctx, "set.product@1", &wrong_order, sizeof wrong_order);
    MeshValue *different = discrete_import(ctx, "set.product@1", &wrong_domain, sizeof wrong_domain);
    discrete_bad_input(ctx, "set.product@1", &duplicate_labels, sizeof duplicate_labels, left, MESH_INVALID);
    uint64_t invalid_values[sizeof product_values / sizeof *product_values];
    memcpy(invalid_values, product_values, sizeof product_values);
    invalid_values[3] = invalid_values[2];
    MeshProductSetInput invalid = mixed_product;
    invalid.values = invalid_values;
    discrete_bad_input(ctx, "set.product@1", &invalid, sizeof invalid, left, MESH_INVALID);
    invalid_values[3] = product_arities[0];
    discrete_bad_input(ctx, "set.product@1", &invalid, sizeof invalid, left, MESH_INVALID);
    const size_t invalid_offsets[] = {0, 4, 3, 9, 11};
    invalid.values = product_values;
    invalid.offsets = invalid_offsets;
    discrete_bad_input(ctx, "set.product@1", &invalid, sizeof invalid, left, MESH_INVALID);

    const MeshAttr mapping = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, 11}},
                   padded = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {reduced_images, 11}};
    const MeshRequest intersect_req = {.operation_id = "set.intersect"};
    for (unsigned routed = 0; routed < 2; ++routed) {
        MeshValue *pair[] = {left, rhs};
        MeshValue *common = test_discrete_call(ctx, routed, "S13.product.intersect.v1", "set.intersect", pair, 2, NULL);
        MeshValue *image = test_discrete_call(ctx, routed, "S13.product.map.v1", "set.map_coordinatewise", &left, 1, &mapping);
        MeshValue *small_image = test_discrete_call(ctx, routed, "S13.product.map.v1", "set.map_coordinatewise", &common, 1, &padded);
        check_product_truth_table(ctx, routed, common, intersection);
        check_product_truth_table(ctx, routed, image, mapped);
        check_product_truth_table(ctx, routed, small_image, reduced);
        const MeshValue *domain_args[] = {left, different}, *order_args[] = {left, reversed}, *unary_args[] = {left};
        discrete_reject(ctx, routed ? NULL : "S13.product.intersect.v1", &intersect_req, domain_args, 2, left, MESH_INVALID);
        discrete_reject(ctx, routed ? NULL : "S13.product.intersect.v1", &intersect_req, order_args, 2, left, MESH_INVALID);
        uint64_t illegal_map[sizeof images / sizeof *images];
        memcpy(illegal_map, images, sizeof images);
        illegal_map[10] = product_arities[3];
        const MeshAttr bad_mapping = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {illegal_map, 11}};
        const MeshRequest map_req = {"set.map_coordinatewise", &bad_mapping, 1};
        discrete_reject(ctx, routed ? NULL : "S13.product.map.v1", &map_req, unary_args, 1, left, MESH_INVALID);
        const uint64_t point[] = {0, 0, 0, 2};
        const MeshAttr point_attr = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PRODUCT_AXES}};
        const MeshRequest contains_req = {"set.contains", &point_attr, 1};
        discrete_reject(ctx, routed ? NULL : "S13.product.contains.v1", &contains_req, unary_args, 1, left, MESH_INVALID);
        mesh_value_release(small_image);
        mesh_value_release(image);
        mesh_value_release(common);
    }
    mesh_value_release(different);
    mesh_value_release(reversed);
    mesh_value_release(rhs);
    mesh_value_release(left);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S13.product.contains.v1 inputs=0 domain=0 case=mixed-product-membership checks=720");
    puts("registration_oracle S13.product.count.v1 inputs=0 domain=1 case=mixed-product-cardinality checks=6");
    puts("registration_oracle S13.product.intersect.v1 inputs=0,0 domain=0 case=mixed-product-intersection checks=240");
    puts("registration_oracle S13.product.map.v1 inputs=0 domain=0 case=mixed-product-images checks=480");
}

static void control_output_caps(void)
{
    uint64_t ids[CONTROL_AXES], point[CONTROL_AXES] = {0};
    for (size_t i = 0; i < CONTROL_AXES; ++i) ids[i] = 11 + i * 2;
    const uint64_t flip[] = {0, 4}, zero[] = {0, 0};
    const MeshControlXorInput action = {CONTROL_AXES, 0, ids, NULL, flip},
                              identity = {CONTROL_AXES, 0, ids, NULL, zero};
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, CONTROL_AXES}};
    for (unsigned mode = 0; mode < 4; ++mode)
        for (size_t limit = sizeof point - 1; limit <= sizeof point; ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = limit;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *map = discrete_import(ctx, "bool.control_xor@1", &action, sizeof action);
            MeshValue *ref = discrete_import(ctx, "bool.control_xor@1", &identity, sizeof identity);
            MeshValue *args[] = {map, ref};
            const bool routed = (mode & 1) != 0, witness = mode >= 2;
            MeshValue *value = NULL;
            if (witness) {
                MeshValue *comparison = test_discrete_call(ctx, routed, "S12.control.compare.v1", "map.compare", args, 2, NULL);
                assert(mesh_tuple_get(ctx, comparison, 2, &value) == MESH_OK);
                mesh_value_release(comparison);
            } else {
                value = test_discrete_call(ctx, routed, "S12.control.evaluate.v1", "map.evaluate", args, 1, &query);
            }
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(before.emitted_bytes == 0);
            MeshBlob blob = {0};
            const MeshApiStatus status = mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob);
            if (limit == sizeof point) {
                assert(status == MESH_OK && blob.size == sizeof point);
                const uint64_t *bits = blob.data;
                for (size_t j = 0; j < CONTROL_AXES; ++j) {
                    assert(bits[j] <= 1);
                    if (!witness) assert(bits[j] == (j == CONTROL_AXES - 1));
                }
                mesh_blob_release(ctx, &blob);
            } else {
                assert(status == MESH_BUDGET && !blob.data && !blob.size && !blob._owned);
            }
            assert(mesh_context_usage(ctx).emitted_bytes == (limit == sizeof point ? limit : 0));
            assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(value);
            mesh_value_release(ref);
            mesh_value_release(map);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
}

static void product_output_caps(void)
{
    const uint64_t point[] = {1, 2, 3, 1};
    const MeshAttr query = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PRODUCT_AXES}};
    for (unsigned routed = 0; routed < 2; ++routed)
        for (size_t limit = 2 * sizeof(int64_t) - 1; limit <= 2 * sizeof(int64_t); ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = limit;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *set = discrete_import(ctx, "set.product@1", &mixed_product, sizeof mixed_product);
            MeshValue *cardinality = test_discrete_call(ctx, routed, "S13.product.count.v1", "set.count", &set, 1, NULL);
            MeshValue *contains = test_discrete_call(ctx, routed, "S13.product.contains.v1", "set.contains", &set, 1, &query);
            assert(mesh_context_usage(ctx).emitted_bytes == 0);
            count_i64(ctx, cardinality, 4 * 2 * 3 * 2);
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(before.emitted_bytes == sizeof(int64_t));
            int64_t output = -17;
            const MeshApiStatus status = mesh_value_get_i64(ctx, contains, &output);
            if (limit == 2 * sizeof output) {
                assert(status == MESH_OK && output == 1 && mesh_context_usage(ctx).emitted_bytes == limit);
            } else {
                assert(status == MESH_BUDGET && output == -17);
                const MeshAccounting after = mesh_context_usage(ctx);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            }
            mesh_value_release(contains);
            mesh_value_release(set);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
}

int main(void)
{
    check_product_count_bounds();
    default_budget_rectangular_eval();
    default_budget_packed_counts();
    unary_registration_oracles();
    affine_rectangular_oracles();
    rectangular_constraint_oracles();
    packed_constraint_oracle();
    wide_packed_projection_oracle();
    wide_packed_affine_compose();
    wide_control_oracles();
    mixed_product_oracles();
    control_output_caps();
    product_output_caps();
    discrete_malformed_and_foreign();
    discrete_registration_resources();
    discrete_export_limits();
    check_general_product_indicator();
    check_mixed_product_indicator();
    test_unary_affine_bridge();
    test_packed_unary_affine();
    test_legacy_control_bridge_limits();
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    uint64_t ids[] = {0, 1, 2};
    uint8_t tables[] = {2, 3, 1};
    MeshUnaryInput input = {3, ids, tables};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &input, sizeof input, &v) == MESH_OK);
    MeshValue *count = call(ctx, "map.image_count", &v, 1, NULL);
    int64_t x = -1;
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    uint64_t target[] = {0, 1, 1};
    MeshAttr a = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {target, 3}};
    count = call(ctx, "map.preimage_count", &v, 1, &a);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 2);
    mesh_value_release(count);
    target[1] = 0;
    count = call(ctx, "map.preimage_count", &v, 1, &a);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 0);
    mesh_value_release(count);
    MeshValue *args[] = {v, v};
    MeshValue *composed = call(ctx, "map.compose", args, 2, NULL);
    count = call(ctx, "map.image_count", &composed, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    mesh_value_release(composed);
    mesh_value_release(v);
    uint8_t bad[] = {2, 4, 1};
    input.tables = bad;
    v = NULL;
    assert(mesh_value_import(ctx, "bool.unary_product@1", &input, sizeof input, &v) == MESH_INVALID &&
           v == NULL);
    uint64_t inids[] = {10, 11, 12}, outids[] = {20, 21}, matrix[] = {3, 4}, bias[] = {2};
    MeshAffineGF2Input affine = {2, 3, inids, outids, matrix, bias};
    MeshValue *av = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &av) == MESH_OK);
    count = call_id(ctx, "S10", "map.image_count", &av, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    uint64_t y[] = {1, 0};
    MeshAttr at = {.key = "target", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {y, 2}};
    count = call_id(ctx, "S10", "map.preimage_count", &av, 1, &at);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 2);
    mesh_value_release(count);
    for (unsigned input = 0; input < 8; input++) {
        uint64_t coords[] = {input & 1, (input >> 1) & 1, (input >> 2) & 1};
        MeshAttr ia = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, 3}};
        MeshValue *ev = call_id(ctx, "S10", "map.evaluate", &av, 1, &ia);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, ev, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        const uint64_t *answer = blob.data;
        assert(answer[0] == (coords[0] ^ coords[1]) && answer[1] == (coords[2] ^ 1));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(ev);
    }
    uint64_t innerrows[] = {1, 2, 3}, innerbias[] = {0};
    MeshAffineGF2Input ai = {3, 2, outids, inids, innerrows, innerbias};
    MeshValue *iv = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &ai, sizeof ai, &iv) == MESH_OK);
    MeshValue *maps[] = {av, iv};
    MeshValue *composed_affine = call_id(ctx, "S10", "map.compose", maps, 2, NULL);
    for (unsigned input = 0; input < 4; input++) {
        uint64_t coords[] = {input & 1, (input >> 1) & 1};
        MeshAttr ia = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, 2}};
        MeshValue *ev = call_id(ctx, "S10", "map.evaluate", &composed_affine, 1, &ia);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, ev, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        const uint64_t *answer = blob.data;
        assert(answer[0] == (coords[0] ^ coords[1]) && answer[1] == (coords[0] ^ coords[1] ^ 1));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(ev);
    }
    mesh_value_release(composed_affine);
    mesh_value_release(iv);
    mesh_value_release(av);
    /* Enumerate all 2x3 binary matrices and count distinct outputs directly. */
    for (unsigned packed = 0; packed < 64; packed++) {
        uint64_t rows[] = {packed & 7, (packed >> 3) & 7};
        affine.matrix = rows;
        affine.bias = bias;
        assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &av) == MESH_OK);
        unsigned seen = 0;
        for (unsigned point = 0; point < 8; point++) {
            unsigned result = 2;
            for (unsigned i = 0; i < 2; i++) {
                unsigned parity = 0;
                for (unsigned j = 0; j < 3; j++)
                    parity ^= ((rows[i] >> j) & 1) & ((point >> j) & 1);
                result ^= parity << i;
            }
            seen |= 1u << result;
        }
        unsigned expected = 0;
        for (unsigned i = 0; i < 4; i++)
            expected += (seen >> i) & 1;
        count = call_id(ctx, "S10", "map.image_count", &av, 1, NULL);
        assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == (int64_t)expected);
        mesh_value_release(count);
        mesh_value_release(av);
    }
    uint64_t badpadding[] = {UINT64_C(8), 0};
    affine.matrix = badpadding;
    av = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &av) == MESH_INVALID &&
           av == NULL);
    uint64_t vars[] = {0, 1, 2, 3}, equations[] = {4, 5}, cmatrix[] = {3, 4}, rhs[] = {1};
    MeshConstraintsInput c = {2, 4, vars, equations, cmatrix, rhs};
    MeshValue *cv = NULL;
    assert(mesh_value_import(ctx, "bool.constraints@1", &c, sizeof c, &cv) == MESH_OK);
    count = call_id(ctx, "S11", "constraints.count", &cv, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    MeshValue *witness_value = call_id(ctx, "S11", "constraints.witness", &cv, 1, NULL);
    MeshBlob witness_bits = {0};
    assert(mesh_value_export(ctx, witness_value, "array/row-major-u64", NULL, 0, &witness_bits) == MESH_OK);
    const uint64_t *wvals = witness_bits.data;
    assert((wvals[0] ^ wvals[1]) == 1 && wvals[2] == 0);
    mesh_blob_release(ctx, &witness_bits);
    mesh_value_release(witness_value);
    uint64_t retained[] = {0, 2};
    MeshAttr keep = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {retained, 2}};
    MeshValue *projected = call_id(ctx, "S11", "constraints.project", &cv, 1, &keep);
    count = call_id(ctx, "S11", "constraints.count", &projected, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 2);
    mesh_value_release(count);
    mesh_value_release(projected);
    /* Check projections by enumerating assignments and distinct retained pairs. */
    for (unsigned mat = 0; mat < 64; mat++)
        for (unsigned bits = 0; bits < 4; bits++) {
            uint64_t smallrows[] = {mat & 7, (mat >> 3) & 7}, smallrhs[] = {bits}, smallvars[] = {0, 1, 2},
                     eqids[] = {0, 1};
            MeshConstraintsInput small = {2, 3, smallvars, eqids, smallrows, smallrhs};
            MeshValue *set = NULL;
            assert(mesh_value_import(ctx, "bool.constraints@1", &small, sizeof small, &set) == MESH_OK);
            uint64_t selected[] = {0, 2};
            MeshAttr attr = {.key = "retain", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {selected, 2}};
            MeshValue *p = call_id(ctx, "S11", "constraints.project", &set, 1, &attr);
            unsigned solutions = 0, projected_solutions = 0, solution_count = 0;
            for (unsigned point = 0; point < 8; point++) {
                bool good = true;
                for (unsigned i = 0; i < 2; i++) {
                    unsigned parity = 0;
                    for (unsigned j = 0; j < 3; j++)
                        parity ^= ((smallrows[i] >> j) & 1) & ((point >> j) & 1);
                    if (parity != ((bits >> i) & 1))
                        good = false;
                }
                if (good) {
                    solutions |= 1u << point;
                    projected_solutions |= 1u << ((point & 1) | ((point >> 1) & 2));
                    ++solution_count;
                }
            }
            count = call_id(ctx, "S11", "constraints.count", &set, 1, NULL);
            assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == (int64_t)solution_count);
            mesh_value_release(count);

            const MeshRequest witness_request = {.operation_id = "constraints.witness"};
            const MeshValue *witness_input[] = {set};
            MeshValue *chosen = NULL;
            const MeshApiStatus status = mesh_call(ctx, &witness_request, witness_input, 1, NULL, &chosen);
            if (solution_count) {
                assert(status == MESH_OK);
                MeshBlob blob = {0};
                assert(mesh_value_export(ctx, chosen, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
                assert(blob.size == 3 * sizeof(uint64_t));
                const uint64_t *assignment = blob.data;
                assert(assignment[0] < 2 && assignment[1] < 2 && assignment[2] < 2);
                const unsigned point = (unsigned)(assignment[0] | (assignment[1] << 1) | (assignment[2] << 2));
                assert(solutions & (1u << point));
                mesh_blob_release(ctx, &blob);
                mesh_value_release(chosen);
            } else {
                assert(status == MESH_RANGE && !chosen);
            }

            const uint64_t point_rows[] = {1, 2}, point_equations[] = {2, 3};
            for (uint64_t point = 0; point < 4; ++point) {
                MeshConstraintsInput singleton = {2, 2, selected, point_equations, point_rows, &point};
                MeshValue *fixed = NULL;
                assert(mesh_value_import(ctx, "bool.constraints@1", &singleton, sizeof singleton, &fixed) == MESH_OK);
                MeshValue *intersection_inputs[] = {p, fixed};
                MeshValue *fixed_projection = call_id(ctx, "S11", "constraints.intersect", intersection_inputs, 2, NULL);
                count = call_id(ctx, "S11", "constraints.count", &fixed_projection, 1, NULL);
                assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == ((projected_solutions >> point) & 1u));
                mesh_value_release(count);
                mesh_value_release(fixed_projection);
                mesh_value_release(fixed);
            }
            mesh_value_release(p);
            mesh_value_release(set);
        }
    uint64_t one[] = {1};
    uint64_t eq[] = {8};
    uint64_t row[] = {4};
    MeshConstraintsInput contradiction = {1, 4, vars, eq, row, one};
    MeshValue *cv2 = NULL;
    assert(mesh_value_import(ctx, "bool.constraints@1", &contradiction, sizeof contradiction, &cv2) ==
           MESH_OK);
    MeshValue *both[] = {cv, cv2};
    MeshValue *intersection = call_id(ctx, "S11", "constraints.intersect", both, 2, NULL);
    count = call_id(ctx, "S11", "constraints.count", &intersection, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 0);
    mesh_value_release(count);
    mesh_value_release(intersection);
    mesh_value_release(cv2);
    mesh_value_release(cv);
    uint64_t cids[] = {0, 1, 2, 3, 4}, control[] = {1, 2}, masks[] = {0, 0, 0, 4};
    MeshControlXorInput cx = {5, 2, cids, control, masks};
    MeshValue *controlmap = NULL;
    assert(mesh_value_import(ctx, "bool.control_xor@1", &cx, sizeof cx, &controlmap) == MESH_OK);
    MeshValue *cc[] = {controlmap, controlmap};
    MeshValue *twice = call_id(ctx, "S12", "map.compose", cc, 2, NULL);
    for (unsigned v = 0; v < 32; v++) {
        uint64_t bits[5];
        for (unsigned j = 0; j < 5; j++)
            bits[j] = (v >> j) & 1;
        MeshAttr inputbits = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 5}};
        MeshValue *z = call_id(ctx, "S12", "map.evaluate", &controlmap, 1, &inputbits);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, z, "array/row-major-u64", NULL, 0, &blob) == MESH_OK &&
               blob.size == sizeof bits);
        const uint64_t *got = blob.data;
        for (unsigned j = 0; j < 5; j++)
            assert(got[j] == (bits[j] ^ ((j == 2 && (v & 3) == 3) ? 1u : 0u)));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(z);
        z = call_id(ctx, "S12", "map.evaluate", &twice, 1, &inputbits);
        assert(mesh_value_export(ctx, z, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        got = blob.data;
        for (unsigned j = 0; j < 5; j++)
            assert(got[j] == bits[j]);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(z);
    }
    MeshValue *comparison_inputs[] = {controlmap, twice};
    MeshValue *cmp = call_id(ctx, "S12", "map.compare", comparison_inputs, 2, NULL), *child = NULL;
    assert(mesh_tuple_get(ctx, cmp, 0, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &x) == MESH_OK && x == 24);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, cmp, 1, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &x) == MESH_OK && x == 8);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, cmp, 2, &child) == MESH_OK);
    MeshBlob witness = {0};
    assert(mesh_value_export(ctx, child, "array/row-major-u64", NULL, 0, &witness) == MESH_OK);
    const uint64_t *wb = witness.data;
    assert(wb[0] == 1 && wb[1] == 1);
    mesh_blob_release(ctx, &witness);
    mesh_value_release(child);
    mesh_value_release(cmp);
    MeshValue *fused_inputs[] = {controlmap, controlmap, controlmap};
    MeshValue *fused = call_id(ctx, "S12", "map.compare_composed", fused_inputs, 3, NULL);
    assert(mesh_tuple_get(ctx, fused, 1, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &x) == MESH_OK && x == 8);
    mesh_value_release(child);
    mesh_value_release(fused);
    uint64_t rid[] = {0}, row2[] = {4}, onebit[] = {1};
    MeshConstraintsInput all = {0, 5, cids, NULL, NULL, NULL}, output = {1, 5, cids, rid, row2, onebit};
    MeshValue *inset = NULL, *outset = NULL;
    assert(mesh_value_import(ctx, "bool.constraints@1", &all, sizeof all, &inset) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.constraints@1", &output, sizeof output, &outset) == MESH_OK);
    MeshValue *triple[] = {controlmap, inset, outset};
    count = call_id(ctx, "S12", "map.count_constraints", triple, 3, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 16);
    mesh_value_release(count);
    mesh_value_release(inset);
    mesh_value_release(outset);
    mesh_value_release(twice);
    mesh_value_release(controlmap);
    MeshNonlinearMap legacy = {{0}};
    legacy.mask[3] = 4;
    MeshValue *oldmap = NULL;
    assert(mesh_value_import(ctx, "legacy.nonlinear_map@1", &legacy, sizeof legacy, &oldmap) == MESH_OK);
    MeshAttr width = {.key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 5};
    MeshValue *bridged = call_id(ctx, "S12", "convert.control_xor", &oldmap, 1, &width);
    for (unsigned v = 0; v < 32; v++) {
        uint64_t bits[5];
        for (unsigned j = 0; j < 5; j++)
            bits[j] = (v >> j) & 1;
        MeshAttr inputbits = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 5}};
        MeshValue *z = call_id(ctx, "S12", "map.evaluate", &bridged, 1, &inputbits);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, z, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        const uint64_t *got = blob.data;
        unsigned context = ((v & 1) ^ ((v >> 4) & 1)) | (v & 14);
        for (unsigned j = 0; j < 5; j++)
            assert(got[j] == (bits[j] ^ ((context == 3 && j == 2) ? 1u : 0u)));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(z);
    }
    mesh_value_release(bridged);
    mesh_value_release(oldmap);
    uint64_t aids[] = {0, 1, 2}, arity[] = {2, 2, 2}, vals[] = {0, 1, 1, 0, 1};
    size_t offsets[] = {0, 2, 3, 5};
    MeshProductSetInput product = {3, aids, arity, offsets, vals};
    MeshValue *sv = NULL;
    assert(mesh_value_import(ctx, "set.product@1", &product, sizeof product, &sv) == MESH_OK);
    count = call_id(ctx, "S13", "set.count", &sv, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 4);
    mesh_value_release(count);
    uint64_t point[] = {1, 1, 0};
    MeshAttr pa = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
    count = call_id(ctx, "S13", "set.contains", &sv, 1, &pa);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 1);
    mesh_value_release(count);
    MeshValue *indicator = call_id(ctx, "S13", "convert.indicator", &sv, 1, NULL);
    for (unsigned v = 0; v < 8; v++) {
        uint64_t coordinates[] = {v & 1, (v >> 1) & 1, (v >> 2) & 1};
        MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinates, 3}};
        MeshValue *answer = call_id(ctx, "S15", "function.evaluate", &indicator, 1, &indices);
        assert(mesh_value_get_i64(ctx, answer, &x) == MESH_OK && x == (int64_t)coordinates[1]);
        mesh_value_release(answer);
    }
    mesh_value_release(indicator);
    uint64_t images[] = {1, 1, 1, 0, 0};
    MeshAttr mapping = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, 5}};
    MeshValue *mapped = call_id(ctx, "S13", "set.map_coordinatewise", &sv, 1, &mapping);
    count = call_id(ctx, "S13", "set.count", &mapped, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 1);
    mesh_value_release(count);
    mesh_value_release(mapped);
    uint64_t vals2[] = {0, 1, 1};
    size_t off2[] = {0, 1, 2, 3};
    MeshProductSetInput product2 = {3, aids, arity, off2, vals2};
    MeshValue *sv2 = NULL;
    assert(mesh_value_import(ctx, "set.product@1", &product2, sizeof product2, &sv2) == MESH_OK);
    MeshValue *sets[] = {sv, sv2};
    MeshValue *si = call_id(ctx, "S13", "set.intersect", sets, 2, NULL);
    count = call_id(ctx, "S13", "set.count", &si, 1, NULL);
    assert(mesh_value_get_i64(ctx, count, &x) == MESH_OK && x == 1);
    mesh_value_release(count);
    mesh_value_release(si);
    mesh_value_release(sv2);
    mesh_value_release(sv);
    uint32_t one_limb = 1;
    MeshNumberInput entries[4] = {0};
    for (unsigned i = 0; i < 4; i++)
        entries[i].numerator = (MeshIntegerInput){1, 1, &one_limb};
    uint64_t stateids[] = {0, 1};
    MeshRelationInput rel = {MESH_DOMAIN_NAT, 2, 2, stateids, stateids, entries};
    MeshValue *rv = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    MeshValue *relation_pair[] = {rv, rv};
    MeshValue *composed_relation = call_id(ctx, "S14", "relation.compose", relation_pair, 2, NULL);
    mesh_value_release(composed_relation);
    MeshAttr power = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = 2};
    MeshValue *square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    MeshValue *full = call_id(ctx, "S14", "relation.endpoint", &square, 1, NULL);
    MeshValueInfo full_info;
    assert(mesh_value_describe(full, &full_info) == MESH_OK &&
           strcmp(full_info.format_id, "relation.chain@1") == 0);
    mesh_value_release(full);
    MeshAttr pos[] = {{.key = "row", .kind = MESH_ATTR_U64, .as.u64 = 0},
                      {.key = "col", .kind = MESH_ATTR_U64, .as.u64 = 1}};
    MeshRequest endpoint = {"relation.endpoint", pos, 2};
    MeshValue *entry = NULL;
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 2);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    rel.domain = MESH_DOMAIN_BOOL;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 1);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    rel.domain = MESH_DOMAIN_NAT;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    power.as.u64 = 0;
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 0);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    uint32_t two_limb = 2;
    for (unsigned i = 0; i < 4; i++)
        entries[i].denominator = (MeshIntegerInput){1, 1, &two_limb};
    rel.domain = MESH_DOMAIN_Q;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    power.as.u64 = 2;
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    MeshBlob fraction = {0};
    assert(mesh_value_export(ctx, entry, "text/canonical", NULL, 0, &fraction) == MESH_OK &&
           fraction.size == 3 && memcmp(fraction.data, "1/2", 3) == 0);
    mesh_blob_release(ctx, &fraction);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    MeshNumberInput costs[4] = {0};
    uint32_t three_limb = 3;
    costs[1].numerator = (MeshIntegerInput){1, 1, &three_limb};
    costs[2].positive_infinity = true;
    rel.entries = costs;
    rel.domain = MESH_DOMAIN_MINPLUS;
    assert(mesh_value_import(ctx, "relation.chain@1", &rel, sizeof rel, &rv) == MESH_OK);
    square = call_id(ctx, "S14", "relation.power", &rv, 1, &power);
    assert(mesh_call_specialist(ctx, "S14", &endpoint, (const MeshValue *const *)&square, 1, NULL,
                                &entry) == MESH_OK);
    assert(mesh_value_get_i64(ctx, entry, &x) == MESH_OK && x == 3);
    mesh_value_release(entry);
    mesh_value_release(square);
    mesh_value_release(rv);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    config = mesh_config_default();
    config.budget.max_context_bits = 1;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    controlmap = NULL;
    assert(mesh_value_import(ctx, "bool.control_xor@1", &cx, sizeof cx, &controlmap) == MESH_BUDGET &&
           controlmap == NULL);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g2 discrete: ok");
    return 0;
}
