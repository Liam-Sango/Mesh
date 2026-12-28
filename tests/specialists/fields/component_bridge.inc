static MeshValue *enclosed_component(MeshContext *ctx, bool tensor, const int64_t *coefficients)
{
    MeshNumberInput entries[20] = {0};
    const size_t count = tensor ? 20 : 14;
    for (size_t i = 0; i < count; ++i)
        entries[i].interval = (MeshInterval){(double)coefficients[i], (double)coefficients[i]};
    MeshValue *value = NULL;
    if (tensor) {
        const MeshTtInput input = {MESH_DOMAIN_INTERVAL, field_axes, field_arities, field_ranks, 3, entries, count};
        assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    } else {
        const MeshCpInput input = {MESH_DOMAIN_INTERVAL, field_axes, field_arities, 3, 2, entries, count};
        assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &value) == MESH_OK);
    }
    return value;
}

static void dense_field(bool tensor, int64_t dense[FIELD_VALUES])
{
    for (size_t x = 0; x < 2; ++x)
        for (size_t y = 0; y < 3; ++y)
            for (size_t z = 0; z < 2; ++z) {
                int64_t value = 0;
                if (tensor) {
                    for (size_t r = 0; r < 2; ++r)
                        for (size_t s = 0; s < 2; ++s)
                            value += field_tt[2 * x + r] * field_tt[4 + 6 * r + 2 * y + s] * field_tt[16 + 2 * s + z];
                } else {
                    for (size_t r = 0; r < 2; ++r)
                        value += field_cp[7 * r + x] * field_cp[7 * r + 2 + y] * field_cp[7 * r + 5 + z];
                }
                dense[6 * x + 2 * y + z] = value;
            }
}

static int64_t field_evaluate(MeshContext *ctx, const MeshValue *input, const char *specialist,
                              const uint64_t *indices, size_t count)
{
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, count}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *in[] = {input};
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, specialist, &evaluate, in, 1, NULL, &out) == MESH_OK);
    int64_t scalar;
    assert(mesh_value_get_i64(ctx, out, &scalar) == MESH_OK);
    mesh_value_release(out);
    return scalar;
}

static void check_enclosed_field_alias(MeshContext *ctx, MeshValue *component, const char *specialist, int64_t expected)
{
    const MeshStructuredFieldInput data = {11, component};
    MeshValue *field = NULL;
    assert(mesh_value_import(ctx, "field.cp_or_tt@1", &data, sizeof data, &field) == MESH_OK);
    const MeshValue *in[] = {field};
    const MeshAttr label = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = 11};
    const MeshRequest convert = {"convert.function", &label, 1};
    MeshValue *alias = field;
    assert(mesh_call_specialist(ctx, "S49", &convert, in, 1, NULL, &alias) == MESH_GUARANTEE && alias == field);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "S49", &convert, in, 1, &policy, &alias) == MESH_OK && alias == component);
    mesh_value_release(field);
    const uint64_t coordinate[] = {1, 2, 1};
    const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coordinate, 3}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    const MeshValue *values[] = {alias};
    MeshValue *point = NULL;
    MeshInterval interval;
    assert(mesh_call_specialist(ctx, specialist, &evaluate, values, 1, &policy, &point) == MESH_OK);
    assert(mesh_value_get_interval(ctx, point, &interval) == MESH_OK);
    assert(interval.lower <= (double)expected && interval.upper >= (double)expected);
    mesh_value_release(point);
    mesh_value_release(alias);
}

static void check_field_bridge(bool tensor)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_context_create(&config, &foreign) == MESH_OK);
    const int64_t *coefficients = tensor ? field_tt : field_cp;
    const char *function_specialist = tensor ? "S18" : "S15";
    const int64_t zeros[20] = {0};
    MeshValue *selected = field_component(ctx, tensor, field_axes, field_arities, coefficients);
    MeshValue *zero = field_component(ctx, tensor, field_axes, field_arities, zeros);
    MeshValue *enclosed = enclosed_component(ctx, tensor, coefficients);
    const uint64_t reordered[] = {71, 5, 103}, wrong_arities[] = {2, 2, 3};
    MeshValue *other_context = field_component(foreign, tensor, field_axes, field_arities, coefficients);
    MeshValue *invalid[] = {
        field_component(ctx, tensor, reordered, field_arities, coefficients),
        field_component(ctx, tensor, field_axes, wrong_arities, coefficients),
        field_component(ctx, !tensor, field_axes, field_arities, zeros),
        enclosed,
        other_context,
    };
    uint64_t labels[] = {1, UINT64_MAX};
    const MeshValue *components[] = {zero, selected};
    MeshStructuredVectorFieldInput data = {2, labels, components};
    MeshValue *field = NULL;
    assert(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &data, sizeof data, &field) == MESH_OK);
    MeshValue *unchanged = field;
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        components[1] = invalid[i];
        assert(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &data, sizeof data, &unchanged) == MESH_INVALID);
        assert(unchanged == field);
        if (invalid[i] != enclosed) mesh_value_release(invalid[i]);
    }
    components[1] = selected;
    labels[1] = labels[0];
    assert(mesh_value_import(ctx, "field.cp_or_tt@1/vector-input", &data, sizeof data, &unchanged) == MESH_INVALID);
    assert(unchanged == field);
    const MeshStructuredFieldInput scalar_field = {8, selected};
    other_context = field_component(foreign, tensor, field_axes, field_arities, coefficients);
    MeshValue *foreign_out = other_context;
    assert(mesh_value_import(foreign, "field.cp_or_tt@1", &scalar_field, sizeof scalar_field, &foreign_out) == MESH_INVALID);
    assert(foreign_out == other_context);
    mesh_value_release(other_context);

    MeshAttr component = {.key = "component", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX};
    const MeshRequest unwrap = {"convert.function", &component, 1};
    const MeshValue *wrapped[] = {field};
    assert(mesh_call_specialist(foreign, "S49", &unwrap, wrapped, 1, NULL, &unchanged) == MESH_INVALID && unchanged == field);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    component.as.u64 = 0;
    assert(mesh_call_specialist(ctx, "S49", &unwrap, wrapped, 1, NULL, &unchanged) == MESH_INVALID && unchanged == field);
    component.kind = MESH_ATTR_I64;
    component.as.i64 = 1;
    assert(mesh_call_specialist(ctx, "S49", &unwrap, wrapped, 1, NULL, &unchanged) == MESH_INVALID && unchanged == field);
    component.kind = MESH_ATTR_U64;
    component.as.u64 = UINT64_MAX;
    mesh_value_release(zero);
    mesh_value_release(selected);
    MeshValue *alias = NULL;
    assert(mesh_call_specialist(ctx, "S49", &unwrap, wrapped, 1, NULL, &alias) == MESH_OK && alias == selected);
    for (size_t i = 0; i < 3; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(alias, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == field_axes[i] && axis.arity == field_arities[i]);
    }
    const MeshAttr axes[] = {
        component, {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {field_axes + 1, 1}},
    };
    const MeshRequest project = {"field.project", axes, 2};
    MeshValue *projection = NULL;
    assert(mesh_call_specialist(ctx, "S49", &project, wrapped, 1, NULL, &projection) == MESH_OK);
    mesh_value_release(field);
    int64_t dense[FIELD_VALUES];
    dense_field(tensor, dense);
    check_enclosed_field_alias(ctx, enclosed, function_specialist, dense[FIELD_VALUES - 1]);
    mesh_value_release(enclosed);
    for (uint64_t x = 0; x < 2; ++x)
        for (uint64_t y = 0; y < 3; ++y)
            for (uint64_t z = 0; z < 2; ++z) {
                const uint64_t point[] = {x, y, z};
                assert(field_evaluate(ctx, alias, function_specialist, point, 3) == dense[6 * x + 2 * y + z]);
            }
    const uint64_t fixed = 1;
    const MeshAttr select[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {field_axes + 2, 1}},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&fixed, 1}},
    };
    const MeshRequest slice = {"field.slice", select, 2};
    const MeshValue *projected[] = {projection};
    MeshValue *line = NULL;
    assert(mesh_call_specialist(ctx, "S49", &slice, projected, 1, NULL, &line) == MESH_OK);
    MeshAxisGroup last;
    assert(mesh_value_axis_group(line, "domain", 0, &last) == MESH_OK && last.id_base == field_axes[0]);
    for (uint64_t x = 0; x < 2; ++x)
        assert(field_evaluate(ctx, line, function_specialist, &x, 1) == dense[6 * x + 1] + dense[6 * x + 3] + dense[6 * x + 5]);
    mesh_value_release(line);
    mesh_value_release(projection);
    mesh_value_release(alias);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}
