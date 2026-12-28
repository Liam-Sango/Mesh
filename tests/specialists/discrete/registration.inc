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
