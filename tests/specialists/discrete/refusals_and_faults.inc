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
