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
