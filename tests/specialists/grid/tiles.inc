static void check_interval_tile_guards(MeshContext *ctx, const char *pin, MeshValue *source, const MeshPolicy *policy)
{
    const uint64_t at_end[] = {0, 3}, past_end[] = {2, 1}, overflow[] = {UINT64_MAX, 2};
    const uint64_t zero[] = {0, 0};
    MeshAttr attrs[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {at_end, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {past_end, 2}},
    };
    const MeshRequest tile = {"field.materialize_tile", attrs, 2};
    const MeshValue *in[] = {source};
    MeshValue *out = source;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshApiStatus status = mesh_call_specialist(ctx, pin, &tile, in, 1, policy, &out);
    assert((status == MESH_INVALID || status == MESH_RANGE) && out == source);
    attrs[0].as.u64_list.data = zero;
    attrs[1].as.u64_list.data = overflow;
    status = mesh_call_specialist(ctx, pin, &tile, in, 1, policy, &out);
    assert((status == MESH_BUDGET || status == MESH_RANGE) && out == source);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static size_t check_compact_extraction(MeshContext *ctx, BridgeAllocator *allocator, bool tensor,
                                      MeshValue *source, MeshValue *wrapper, uint64_t label,
                                      const MeshPolicy *policy, const MeshInterval *expected)
{
    uint64_t axis = grid_ids[0], index = 1;
    MeshAttr attrs[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&axis, 1}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&index, 1}},
        {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = label},
    };
    MeshAttr project_attrs[] = {attrs[0], attrs[2]};
    const char *pins[][4] = {
        {"S49.field.cp.project.v1", "S49.field.cp.slice.v1", "S49.field.component.project.cp.v1",
         "S49.field.component.slice.cp.v1"},
        {"S49.field.tt.project.v1", "S49.field.tt.slice.v1", "S49.field.component.project.tt.v1",
         "S49.field.component.slice.tt.v1"},
    };
    const MeshRequest requests[] = {
        {"field.project", project_attrs, 1}, {"field.slice", attrs, 2},
        {"field.project", project_attrs, 2}, {"field.slice", attrs, 3},
    };
    const MeshValue *raw[] = {source};
    const MeshValue *wrapped[] = {wrapper};
    size_t faults = 0;
    for (size_t operation = 0; operation < 4; ++operation) {
        const bool slice = operation % 2 != 0;
        MeshValue *input = operation < 2 ? source : wrapper;
        for (size_t routed = 0; routed < 2; ++routed) {
            MeshValue *result = NULL;
            if (routed) {
                const MeshValue *operands[] = {input};
                assert(mesh_call(ctx, &requests[operation], operands, 1, policy, &result) == MESH_OK);
            } else {
                faults += sweep_bridge_call(ctx, allocator, pins[tensor][operation], &requests[operation], input, policy, &result);
            }
            MeshAxisGroup group;
            assert(mesh_value_axis_group(result, "domain", 0, &group) == MESH_OK && group.id_base == grid_ids[1] &&
                   group.count == 1 && group.arity == grid_dims[1]);
            assert(mesh_value_axis_group(result, "domain", 1, &group) == MESH_INVALID);
            for (uint64_t i = 0; i < grid_dims[1]; ++i) {
                const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&i, 1}};
                const MeshRequest evaluate = {"function.evaluate", &at, 1};
                const MeshValue *operands[] = {result};
                MeshValue *cell = NULL;
                const MeshApiStatus status = routed ? mesh_call(ctx, &evaluate, operands, 1, policy, &cell)
                    : mesh_call_specialist(ctx, tensor ? "S18" : "S15", &evaluate, operands, 1, policy, &cell);
                assert(status == MESH_OK);
                check_filter_scalar(ctx, true, cell, expected[(slice ? 3 : 6) + i]);
            }
            if (!routed)
                printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-field-corners checks=%" PRIu64 "\n",
                       pins[tensor][operation], grid_dims[1]);
            mesh_value_release(result);
        }
    }
    MeshValue *marker = source;
    index = grid_dims[0];
    assert(mesh_call_specialist(ctx, pins[tensor][1], &requests[1], raw, 1, policy, &marker) == MESH_INVALID &&
           marker == source);
    index = 1;
    axis = 64;
    assert(mesh_call_specialist(ctx, pins[tensor][0], &requests[0], raw, 1, policy, &marker) == MESH_INVALID &&
           marker == source);
    axis = grid_ids[0];
    attrs[2].as.u64 = 3;
    assert(mesh_call_specialist(ctx, pins[tensor][3], &requests[3], wrapped, 1, policy, &marker) == MESH_INVALID &&
           marker == source);
    return faults;
}

static size_t check_labelled_extraction(MeshContext *ctx, BridgeAllocator *allocator, MeshValue *wrapper,
                                       const uint64_t labels[2], const MeshRequest *raw, const size_t order[5][4],
                                       const size_t lengths[5], const MeshPolicy *policy)
{
    const char *pins[] = {"S49.field.component.tile.v1", "S49.field.component.sample.v1",
                          "S49.field.component.projected_tile.v1", "S49.field.component.projected_tile.v1",
                          "S49.field.component.tile.v1"};
    const MeshValue *in[] = {wrapper};
    size_t faults = 0;
    for (size_t component = 0; component < 2; ++component) {
        MeshInterval expected[FIELD_OBSERVATIONS];
        interval_field_oracle(component == 0, expected);
        for (size_t i = 0; i < 5; ++i) {
            MeshAttr attrs[4] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = labels[component]}};
            assert(raw[i].attr_count <= 3);
            for (size_t j = 0; j < raw[i].attr_count; ++j) attrs[j + 1] = raw[i].attrs[j];
            const MeshRequest request = {raw[i].operation_id, attrs, raw[i].attr_count + 1};
            MeshValue *out = NULL;
            faults += sweep_bridge_call(ctx, allocator, pins[i], &request, wrapper, policy, &out);
            check_interval_entries(ctx, out, order[i], lengths[i], expected);
            mesh_value_release(out);
            assert(mesh_call(ctx, &request, in, 1, policy, &out) == MESH_OK);
            check_interval_entries(ctx, out, order[i], lengths[i], expected);
            mesh_value_release(out);

            attrs[0].as.u64 = 3;
            const MeshAccounting before = mesh_context_usage(ctx);
            out = wrapper;
            assert(mesh_call_specialist(ctx, pins[i], &request, in, 1, policy, &out) == MESH_INVALID);
            assert(out == wrapper);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            assert(after.charged_work > before.charged_work);
        }
    }
    return faults;
}

static size_t labelled_field_output_trial(bool tensor, const MeshRequest *request, size_t cap,
                                          MeshApiStatus expected)
{
    const uint64_t labels[] = {11, UINT64_MAX};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = cap;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *small = interval_component(ctx, tensor, 1);
    MeshValue *large = interval_component(ctx, tensor, 2);
    const MeshValue *components[] = {small, large};
    const MeshStructuredVectorFieldInput field = {2, labels, components};
    MeshValue *wrapper = import(ctx, "field.cp_or_tt@1/vector-input", &field, sizeof field);
    mesh_value_release(large);
    mesh_value_release(small);

    const MeshValue *in[] = {wrapper};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    policy.compact_only = false;
    policy.allow_dense = true;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = wrapper;
    const MeshApiStatus status = mesh_call(ctx, request, in, 1, &policy, &out);
    assert(status == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    if (expected == MESH_OK) {
        assert(out != wrapper && after.emitted_bytes > before.emitted_bytes);
        mesh_value_release(out);
    } else {
        assert(out == wrapper && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    }
    mesh_value_release(wrapper);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return after.emitted_bytes - before.emitted_bytes;
}

static void check_labelled_field_output_caps(const MeshRequest *raw)
{
    for (size_t format = 0; format < 2; ++format)
        for (size_t i = 0; i < 3; ++i) {
            MeshAttr attrs[4] = {{.key = "component", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX}};
            assert(raw[i].attr_count <= 3);
            for (size_t j = 0; j < raw[i].attr_count; ++j) attrs[j + 1] = raw[i].attrs[j];
            const MeshRequest request = {raw[i].operation_id, attrs, raw[i].attr_count + 1};
            const size_t bytes = labelled_field_output_trial(format != 0, &request, SIZE_MAX, MESH_OK);
            assert(bytes > 1 && labelled_field_output_trial(format != 0, &request, bytes, MESH_OK) == bytes);
            assert(labelled_field_output_trial(format != 0, &request, bytes - 1, MESH_BUDGET) == 0);
        }
}

static void check_field_allocation_failures(size_t *b10, size_t *b15, size_t *s49)
{
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2}, points[] = {1, 2, 0, 0, 1, 2};
    const uint64_t all_axes[] = {17, 91};
    const MeshAttr tile[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 2}},
    };
    const MeshAttr samples[] = {
        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {points, 6}},
        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 3},
    };
    const MeshAttr projected[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {grid_ids, 1}},
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {starts + 1, 1}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sizes, 1}},
    };
    const MeshAttr everything[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {all_axes, 2}},
        {.key = "starts", .kind = MESH_ATTR_U64_LIST}, {.key = "sizes", .kind = MESH_ATTR_U64_LIST},
    };
    const uint64_t empty_start[] = {0, 3}, empty_sizes[] = {2, 0};
    const MeshAttr empty[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {empty_start, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {empty_sizes, 2}},
    };
    const MeshRequest requests[] = {
        {"field.materialize_tile", tile, 2}, {"field.sample_points", samples, 2},
        {"field.materialize_projected_tile", projected, 3}, {"field.materialize_projected_tile", everything, 3},
        {"field.materialize_tile", empty, 2},
    };
    const char *pins[2][5] = {
        {"S49.field.cp.tile.v1", "S49.field.cp.sample_points.v1", "S49.field.cp.projected_tile.v1",
         "S49.field.cp.projected_tile.v1", "S49.field.cp.tile.v1"},
        {"S49.field.tt.tile.v1", "S49.field.tt.sample.v1", "S49.field.tt.projected_tile.v1",
         "S49.field.tt.projected_tile.v1", "S49.field.tt.tile.v1"},
    };
    const size_t order[5][4] = {{1, 2, 4, 5}, {5, 0, 5}, {7, 8}, {9}, {0}};
    const size_t lengths[] = {4, 3, 2, 1, 0};
    MeshInterval expected[FIELD_OBSERVATIONS];
    interval_field_oracle(true, expected);
    check_labelled_field_output_caps(requests);
    for (size_t tensor = 0; tensor < 2; ++tensor) {
        BridgeAllocator allocator = {0};
        MeshContext *ctx = bridge_context(&allocator);
        MeshValue *source = interval_component(ctx, tensor != 0, 2);
        MeshValue *small = interval_component(ctx, tensor != 0, 1);
        const uint64_t labels[] = {UINT64_MAX, 11};
        const MeshValue *components[] = {source, small};
        const MeshStructuredVectorFieldInput data = {2, labels, components};
        const MeshStructuredFieldInput scalar = {labels[0], source};
        const char *field_format = "field.cp_or_tt@1";
        const char *field_vector = "field.cp_or_tt@1/vector-input";
        *b10 += sweep_bridge_import(ctx, &allocator, field_format, &scalar, sizeof scalar, source);
        *b10 += sweep_bridge_import(ctx, &allocator, field_vector, &data, sizeof data, source);
        MeshValue *wrapper = import(ctx, field_vector, &data, sizeof data);
        MeshPolicy policy = mesh_policy_default();
        policy.precision = MESH_PRECISION_ENCLOSED;
        MeshAttr label = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = labels[0]};
        const MeshRequest wrap = {"convert.field", &label, 1}, unwrap = {"convert.function", &label, 1};
        const char *from = tensor ? "S49.field.from_tt.v1" : "S49.field.from_cp.v1";
        const char *to = tensor ? "S49.field.to_tt.v1" : "S49.field.to_cp.v1";
        MeshValue *single = NULL, *selected = NULL;
        *b10 += sweep_bridge_call(ctx, &allocator, from, &wrap, source, &policy, &single);
        const MeshValue *wrapped[] = {single};
        assert(mesh_call_specialist(ctx, to, &unwrap, wrapped, 1, &policy, &selected) == MESH_OK);
        assert(selected == source);
        mesh_value_release(selected);
        mesh_value_release(single);
        printf("registration_oracle %s inputs=7 domain=7 case=single-labelled-component checks=1\n", from);
        for (size_t component = 0; component < 2; ++component) {
            MeshValue *alias = NULL;
            label.as.u64 = labels[component];
            *b10 += sweep_bridge_call(ctx, &allocator, to, &unwrap, wrapper, &policy, &alias);
            assert(alias == components[component]);
            mesh_value_release(alias);
        }
        printf("registration_oracle %s inputs=7 domain=7 case=labelled-component-selection checks=2\n", to);
        if (!tensor) {
            const MeshSeparableFieldInput input = {source};
            *b10 += sweep_bridge_import(ctx, &allocator, "field.separable_discrete@1", &input, sizeof input, source);
            MeshValue *separable = import(ctx, "field.separable_discrete@1", &input, sizeof input);
            const MeshRequest convert = {.operation_id = "convert.cp"};
            MeshValue *alias = NULL;
            *b10 += sweep_bridge_call(ctx, &allocator, "B10.separable.cp.v1", &convert, separable, &policy, &alias);
            assert(alias == source);
            puts("registration_oracle B10.separable.cp.v1 inputs=7 domain=7 case=retained-interval-field checks=1");
            mesh_value_release(alias);
            mesh_value_release(separable);
        }
        *s49 += check_compact_extraction(ctx, &allocator, tensor != 0, source, wrapper, labels[0], &policy, expected);
        policy.compact_only = false;
        policy.allow_dense = true;
        *s49 += check_labelled_extraction(ctx, &allocator, wrapper, labels, requests, order, lengths, &policy);
        for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
            MeshValue *result = NULL;
            *b15 += sweep_bridge_call(ctx, &allocator, pins[tensor][i], &requests[i], source, &policy, &result);
            check_interval_entries(ctx, result, order[i], lengths[i], expected);
            mesh_value_release(result);
        }
        printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-tile-corners checks=%zu\n",
               pins[tensor][0], lengths[0]);
        printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-sample-corners checks=%zu\n",
               pins[tensor][1], lengths[1]);
        printf("registration_oracle %s inputs=7 domain=7 case=exact-interval-projected-tile-corners checks=%zu\n",
               pins[tensor][2], lengths[2] + lengths[3]);
        check_interval_tile_guards(ctx, pins[tensor][0], source, &policy);
        *b15 += sweep_field_plan(ctx, &allocator, requests, source, &policy, expected);
        mesh_value_release(wrapper);
        mesh_value_release(small);
        mesh_value_release(source);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    puts("Routed S49 compact slice and projection oracles passed for CP and TT.");
    puts("registration_oracle S49.field.component.tile.v1 inputs=7 domain=7 case=labelled-interval-tile-corners checks=16");
    puts("registration_oracle S49.field.component.sample.v1 inputs=7 domain=7 case=labelled-interval-sample-corners checks=12");
    puts("registration_oracle S49.field.component.projected_tile.v1 inputs=7 domain=7 case=labelled-interval-projected-tile-corners checks=12");
}

static void check_exact_field_vector(MeshContext *ctx, const MeshValue *value, const int64_t *expected, size_t length)
{
    MeshBlob entries = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &entries) == MESH_OK);
    assert(entries.size == length * sizeof *expected && !memcmp(entries.data, expected, entries.size));
    mesh_blob_release(ctx, &entries);
}

static size_t check_multi_output_projected_tiles(size_t *planning_faults, size_t *execution_faults)
{
    const uint64_t axes[] = {23, 91, 8}, shape[] = {2, 3, 2}, bonds[] = {1, 2, 1, 1};
    const int64_t factors[] = {1, -2, 2, -1, 3, -2, 3, 2, 1, 0, 4, -2, -2, 3};
    const int64_t cores[] = {1, 2, -2, 1, 2, -1, 3, 0, 4, -2, -2, 3};
    const int64_t dense[2][3][2] = {{{-4, 6}, {-14, 21}, {2, -3}}, {{8, -12}, {-12, 18}, {16, -24}}};
    int64_t first_full[4] = {0}, second_tile[4] = {0};
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 3; ++y)
            for (size_t z = 0; z < 2; ++z) {
                first_full[2 * x + z] += dense[x][y][z];
                if (y > 0) second_tile[2 * (y - 1) + z] += dense[x][y][z];
            }
    const int64_t first_tile[] = {first_full[1], first_full[3]};
    const MeshCpI64Input cp = {axes, shape, 3, 2, factors, sizeof factors / sizeof *factors};
    const MeshTtI64Input tt = {axes, shape, bonds, 3, cores, sizeof cores / sizeof *cores};
    const uint64_t start[][2] = {{0, 1}, {1, 0}, {0, 0}}, extent[][2] = {{2, 1}, {2, 2}, {2, 2}};
    const uint64_t tile_start[] = {0, 1, 0}, tile_extent[] = {2, 1, 2}, points[] = {0, 0, 1, 1, 2, 0};
    const MeshAttr raw_tile[] = {{"starts", MESH_ATTR_U64_LIST, {.u64_list = {tile_start, 3}}},
                                 {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {tile_extent, 3}}}};
    const MeshAttr raw_projected[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes + 1, 1}}},
                                      {"starts", MESH_ATTR_U64_LIST, {.u64_list = {start[0], 2}}},
                                      {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {extent[0], 2}}}};
    const MeshAttr raw_samples[] = {{"points", MESH_ATTR_U64_LIST, {.u64_list = {points, 6}}},
                                    {"count", MESH_ATTR_U64, {.u64 = 2}}};
    const MeshRequest raw_requests[] = {{"field.materialize_tile", raw_tile, 2},
                                        {"field.materialize_projected_tile", raw_projected, 3},
                                        {"field.sample_points", raw_samples, 2}};
    const char *raw_pins[2][3] = {
        {"S49.field.cp.tile.v1", "S49.field.cp.projected_tile.v1", "S49.field.cp.sample_points.v1"},
        {"S49.field.tt.tile.v1", "S49.field.tt.projected_tile.v1", "S49.field.tt.sample.v1"},
    };
    const int64_t tile_expected[] = {dense[0][1][0], dense[0][1][1], dense[1][1][0], dense[1][1][1]};
    const int64_t sample_expected[] = {dense[0][0][1], dense[1][2][0]};
    const int64_t *raw_expected[] = {tile_expected, first_tile, sample_expected};
    const size_t raw_lengths[] = {4, 2, 2};
    const uint64_t component_id = UINT64_MAX - 8;
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    size_t fusions = 0;
    for (size_t tensor = 0; tensor < 2; ++tensor) {
        BridgeAllocator allocator = {0};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        config.budget.max_conversion_depth = 0;
        config.allocator = (MeshAllocator){&allocator, bridge_alloc, bridge_realloc, bridge_free};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *component = tensor ? import(ctx, "function.tt@1", &tt, sizeof tt)
                                      : import(ctx, "function.cp@1", &cp, sizeof cp);
        const MeshValue *raw[] = {component};
        for (size_t i = 0; i < sizeof raw_requests / sizeof *raw_requests; ++i) {
            MeshValue *value = NULL;
            const char *pin = raw_pins[tensor][i];
            assert(mesh_call_specialist(ctx, pin, &raw_requests[i], raw, 1, &policy, &value) == MESH_OK);
            check_exact_field_vector(ctx, value, raw_expected[i], raw_lengths[i]);
            mesh_value_release(value);
            printf("registration_oracle %s inputs=3 domain=3 case=signed-dense-field-layout checks=%zu\n",
                   pin, raw_lengths[i]);
        }
        const MeshStructuredFieldInput field = {component_id, component};
        MeshValue *wrapper = import(ctx, "field.cp_or_tt@1", &field, sizeof field);
        for (size_t labelled = 0; labelled < 2; ++labelled) {
            const MeshValue *input[] = {labelled ? wrapper : component};
            MeshGraph *graph = NULL;
            MeshNodeId source, projected[2], outputs[3];
            assert(mesh_graph_create(ctx, &graph) == MESH_OK);
            assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
            for (size_t i = 0; i < 2; ++i) {
                const MeshAttr select[] = {
                    {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {axes + 1 - i, 1}},
                    {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = component_id},
                };
                const MeshAttr range[] = {
                    {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start[i], 2}},
                    {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {extent[i], 2}},
                };
                const MeshRequest project = {"field.project", select, labelled + 1},
                                  tile = {"field.materialize_tile", range, 2};
                assert(mesh_graph_add(graph, &project, &source, 1, &projected[i]) == MESH_OK);
                assert(mesh_graph_add(graph, &tile, &projected[i], 1, &outputs[i]) == MESH_OK);
            }
            outputs[2] = projected[0];
            for (size_t observed = 0; observed < 2; ++observed) {
                const size_t n = 2 + observed;
                assert(mesh_graph_set_outputs(graph, outputs, n) == MESH_OK);
                const size_t before_plan = allocator.calls;
                MeshPlan *plan = NULL;
                assert(mesh_plan_compile(ctx, graph, input, 1, &policy, &plan) == MESH_OK);
                const size_t plan_calls = allocator.calls - before_plan;
                assert(plan_calls > 0);
                MeshBlob explain = {0};
                assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
                size_t selected = 0;
                for (const char *at = explain.data; (at = strstr(at, "fusion=F06")); at += strlen("fusion=F06"))
                    ++selected;
                assert(selected <= 2 - observed);
                if (!labelled && !observed) assert(selected > 0);
                fusions += selected;
                if (observed) assert(strstr(explain.data, "reason=intermediate_observed\n"));
                mesh_blob_release(ctx, &explain);
                for (size_t fault = 1; fault <= plan_calls; ++fault) {
                    const MeshAccounting before = mesh_context_usage(ctx);
                    const size_t live = allocator.live;
                    allocator.fail_at = allocator.calls + fault;
                    MeshPlan *untouched = plan;
                    const MeshApiStatus status = mesh_plan_compile(ctx, graph, input, 1, &policy, &untouched);
                    allocator.fail_at = 0;
                    const MeshAccounting after = mesh_context_usage(ctx);
                    assert(status == MESH_NOMEM && untouched == plan && allocator.live == live);
                    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
                           after.charged_work >= before.charged_work);
                }
                *planning_faults += plan_calls;

                MeshValue *values[3] = {0};
                const size_t before_run = allocator.calls;
                assert(mesh_plan_run(ctx, plan, input, 1, values, n) == MESH_OK);
                const size_t run_calls = allocator.calls - before_run;
                assert(run_calls > 0);
                check_exact_field_vector(ctx, values[0], first_tile, 2);
                check_exact_field_vector(ctx, values[1], second_tile, 4);
                if (observed) {
                    const MeshAttr range[] = {
                        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start[2], 2}},
                        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {extent[2], 2}},
                    };
                    const MeshRequest tile = {"field.materialize_tile", range, 2};
                    const MeshValue *input_projection[] = {values[2]};
                    MeshValue *full = NULL;
                    assert(mesh_call(ctx, &tile, input_projection, 1, &policy, &full) == MESH_OK);
                    check_exact_field_vector(ctx, full, first_full, 4);
                    mesh_value_release(full);
                }
                for (size_t i = 0; i < n; ++i) mesh_value_release(values[i]);
                for (size_t fault = 1; fault <= run_calls; ++fault) {
                    const MeshAccounting before = mesh_context_usage(ctx);
                    const size_t live = allocator.live;
                    allocator.fail_at = allocator.calls + fault;
                    MeshValue *unchanged[] = {component, wrapper, component};
                    const MeshApiStatus status = mesh_plan_run(ctx, plan, input, 1, unchanged, n);
                    check_bridge_fault(ctx, &allocator, live, before, status, unchanged[0], component, "F06 multi-output");
                    assert(unchanged[1] == wrapper && unchanged[2] == component);
                    if (fault == run_calls) assert(mesh_context_usage(ctx).charged_work > before.charged_work);
                }
                *execution_faults += run_calls;
                mesh_plan_release(plan);
            }
            mesh_graph_release(graph);
        }
        mesh_value_release(wrapper);
        mesh_value_release(component);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    return fusions;
}
