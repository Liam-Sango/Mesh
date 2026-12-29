static void check_mixed_relation_endpoints(MeshContext *ctx, const MeshValue *matrix,
                                           const uint32_t *numerators, const uint32_t *denominators)
{
    const int64_t scale = 60;
    int64_t denominator = 1;
    size_t paths = 1;
    for (size_t i = 1; i < MIXED_RELATION_HOPS; ++i) {
        paths *= MIXED_RELATION_STATES;
        denominator *= scale;
    }
    denominator *= scale;
    for (size_t row = 0; row < MIXED_RELATION_STATES; ++row) {
        for (size_t col = 0; col < MIXED_RELATION_STATES; ++col) {
            int64_t expected = 0;
            for (size_t path = 0; path < paths; ++path) {
                size_t previous = row, choices = path;
                int64_t product = 1;
                for (size_t hop = 0; hop < MIXED_RELATION_HOPS; ++hop) {
                    const size_t next = hop + 1 == MIXED_RELATION_HOPS ? col : choices % MIXED_RELATION_STATES;
                    const size_t cell = previous * MIXED_RELATION_STATES + next;
                    assert(scale % denominators[cell] == 0);
                    product *= numerators[cell] * (scale / denominators[cell]);
                    previous = next;
                    choices /= MIXED_RELATION_STATES;
                }
                expected += product;
            }
            MeshValue *value = relation_cell(ctx, matrix, row, col);
            assert_relation_scalar(ctx, value, MESH_DOMAIN_Q, expected, denominator);
            mesh_value_release(value);
        }
    }
}

static void check_mixed_relation_replay(const MeshRelationInput *input, const MeshRequest *power,
                                        const uint32_t *numerators, const uint32_t *denominators)
{
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", input, sizeof *input, &matrix) == MESH_OK);
    const MeshValue *args[] = {matrix};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slot, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
    assert(mesh_graph_add(graph, power, &slot, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    check_mixed_relation_endpoints(ctx, result, numerators, denominators);
    mesh_value_release(result);

    uint32_t replacement[] = {2, 4, 6, 3, 6, 12, 12, 12, 3};
    MeshNumberInput entries[MIXED_RELATION_CELLS];
    memcpy(entries, input->entries, sizeof entries);
    for (size_t i = 0; i < MIXED_RELATION_CELLS; ++i)
        entries[i].denominator.limbs = &replacement[i];
    MeshRelationInput changed = *input;
    changed.entries = entries;
    MeshValue *other = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &changed, sizeof changed, &other) == MESH_OK);
    args[0] = other;
    result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_OK);
    check_mixed_relation_endpoints(ctx, result, numerators, replacement);
    mesh_value_release(result);
    mesh_value_release(other);

    replacement[2] = 7;
    assert(mesh_value_import(ctx, "relation.chain@1", &changed, sizeof changed, &other) == MESH_OK);
    args[0] = other;
    result = matrix;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, args, 1, &result, 1) == MESH_STALE_PLAN && result == matrix);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(other);
    mesh_value_release(matrix);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_mixed_relation_power(void)
{
    const uint64_t ids[] = {41, 7, 19};
    const uint32_t numerator[] = {1, 3, 1, 2, 2, 1, 3, 1, 2};
    const uint32_t denominator[] = {2, 4, 5, 3, 5, 10, 10, 12, 3};
    MeshNumberInput entries[MIXED_RELATION_CELLS] = {0};
    for (size_t i = 0; i < MIXED_RELATION_CELLS; ++i) {
        entries[i].numerator = (MeshIntegerInput){1, 1, &numerator[i]};
        entries[i].denominator = (MeshIntegerInput){1, 1, &denominator[i]};
    }
    const MeshRelationInput input = {MESH_DOMAIN_Q, MIXED_RELATION_STATES, MIXED_RELATION_STATES, ids, ids, entries};
    const MeshAttr attr = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = MIXED_RELATION_HOPS};
    const MeshRequest power = {"relation.power", &attr, 1};
    size_t width = 0;
    for (size_t trial = 0; trial < 4; ++trial) {
        const bool refuse = trial == 2;
        MeshConfig config = mesh_config_default();
        if (trial >= 2)
            config.budget.max_coefficient_bits = width - refuse;
        MeshContext *ctx = NULL;
        MeshValue *matrix = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
        MeshValue *result = matrix;
        const MeshValue *args[] = {matrix};
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = trial % 2 ? mesh_call(ctx, &power, args, 1, NULL, &result) :
            mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &result);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (refuse) {
            assert(status == MESH_BUDGET && result == matrix);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        } else {
            if (status != MESH_OK)
                fprintf(stderr, "Mixed rational relation power: %s\n", mesh_status_string(status));
            assert(status == MESH_OK && result != matrix);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK);
            if (!trial) {
                width = info.coefficient_bits_upper;
                printf("Six-hop mixed rational relation power: %zu work units, %zu coefficient bits.\n",
                       after.charged_work - before.charged_work, width);
            }
            assert(info.coefficient_bits_upper == width);
            check_mixed_relation_endpoints(ctx, result, numerator, denominator);
            mesh_value_release(result);
        }
        mesh_value_release(matrix);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    check_mixed_relation_replay(&input, &power, numerator, denominator);
}

static void check_wide_relation_denominator(void)
{
    const uint64_t ids[] = {5, 2};
    const uint32_t one = 1, two = 2, three = 3, five = 5, wide[] = {13, 0, 1};
    const MeshNumberInput entries[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 3, wide}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &five}},
    };
    /* Independently summed the four paths per cell using Python Fraction. */
    const char *expected[] = {
        ("18831305206160042334723228868582184141009292672503377829992/"
         "94156526030800211656602025996863997507896965695106061467835"),
        "8847341539944400062932790528712095306356/25521177519070384795724246501116241523075",
        "35389366159777600251731162114848381225424/76563532557211154387172739503348724569225",
        "4261197881026906426424/6917529027641081860875",
    };
    const MeshRelationInput input = {MESH_DOMAIN_Q, 2, 2, ids, ids, entries};
    const MeshAttr attr = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = 3};
    const MeshRequest power = {"relation.power", &attr, 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *result = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
    const MeshValue *args[] = {matrix};
    assert(mesh_call(ctx, &power, args, 1, NULL, &result) == MESH_OK);
    for (size_t cell = 0; cell < 4; ++cell) {
        MeshValue *value = relation_cell(ctx, result, cell / 2, cell % 2);
        assert_result(ctx, value, expected[cell]);
        mesh_value_release(value);
    }
    mesh_value_release(result);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_minplus_power_width(void)
{
    enum { states = 8, hops = 4, paths = 1 << hops };
    const uint32_t three = 3, five = 5;
    uint64_t labels[states];
    uint32_t magnitudes[states];
    MeshNumberInput entries[states * states] = {0};
    for (size_t i = 0; i < states * states; ++i)
        entries[i].positive_infinity = true;
    for (size_t row = 0; row < states; ++row) {
        labels[row] = 91 - row;
        magnitudes[row] = (uint32_t)(row % 5 + 1);
        entries[row * states + (row + 1) % states] = (MeshNumberInput){.numerator = {-1, 1, &magnitudes[row]},
                                                                       .denominator = {1, 1, &three}};
        entries[row * states + (row + 2) % states] = (MeshNumberInput){.numerator = {1, 1, &magnitudes[row]},
                                                                       .denominator = {1, 1, &five}};
    }
    const MeshRelationInput input = {MESH_DOMAIN_MINPLUS, states, states, labels, labels, entries};
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = hops};
    const MeshRequest power = {"relation.power", &exponent, 1};
    int64_t expected[states];
    for (size_t i = 0; i < states; ++i)
        expected[i] = INT64_MAX;
    for (unsigned route = 0; route < paths; ++route) {
        size_t point = 0;
        int64_t cost = 0;
        for (size_t hop = 0; hop < hops; ++hop) {
            const bool longer = (route >> hop) & 1u;
            cost += (int64_t)(point % 5 + 1) * (longer ? 3 : -5);
            point = (point + 1 + longer) % states;
        }
        if (cost < expected[point])
            expected[point] = cost;
    }
    for (size_t cap = 16; cap <= 17; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *matrix = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
        const MeshValue *args[] = {matrix};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *powered = matrix;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &powered);
        if (cap == 16) {
            assert(status == MESH_BUDGET && powered == matrix);
            assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        } else {
            assert(status == MESH_OK);
            for (size_t col = 0; col < states; ++col) {
                MeshValue *value = relation_cell(ctx, powered, 0, col);
                char text[32] = "+inf";
                if (expected[col] != INT64_MAX) {
                    int64_t numerator = expected[col], denominator = 15;
                    if (numerator % 3 == 0) {
                        numerator /= 3;
                        denominator /= 3;
                    }
                    if (numerator % 5 == 0) {
                        numerator /= 5;
                        denominator /= 5;
                    }
                    if (denominator == 1)
                        snprintf(text, sizeof text, "%" PRId64, numerator);
                    else
                        snprintf(text, sizeof text, "%" PRId64 "/%" PRId64, numerator, denominator);
                }
                assert_result(ctx, value, text);
                mesh_value_release(value);
            }
            mesh_value_release(powered);
        }
        mesh_value_release(matrix);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_infinity_sentinel_import(void)
{
    const uint32_t unused[] = {7, 0, 1};
    const uint64_t label = 21;
    const MeshNumberInput infinity = {.numerator = {1, 3, unused}, .denominator = {1, 3, unused}, .positive_infinity = true};
    const MeshRelationInput input = {MESH_DOMAIN_MINPLUS, 1, 1, &label, &label, &infinity};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    MeshValue *scalar = NULL, *matrix = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.minplus@1", &infinity, sizeof infinity, &scalar) == MESH_OK);
    assert_result(ctx, scalar, "+inf");
    const MeshApiStatus status = mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix);
    if (status != MESH_OK)
        fprintf(stderr, "min-plus relation infinity import: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    MeshValue *cell = relation_cell(ctx, matrix, 0, 0);
    assert_result(ctx, cell, "+inf");
    mesh_value_release(cell);
    mesh_value_release(matrix);
    mesh_value_release(scalar);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus relation_live_trial(const MeshRelationInput *model, const char *pin, const MeshRequest *request,
                                         size_t operands, size_t cap)
{
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = cap;
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(&config, &ctx);
    if (status != MESH_OK)
        return status;
    MeshValue *matrix = NULL;
    status = mesh_value_import(ctx, "relation.chain@1", model, sizeof *model, &matrix);
    if (status == MESH_OK) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshValue *args[] = {matrix, matrix};
        MeshValue *out = matrix;
        status = mesh_call_specialist(ctx, pin, request, args, operands, NULL, &out);
        if (status == MESH_OK)
            mesh_value_release(out);
        else
            assert(out == matrix);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_relation_live_caps(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const uint64_t labels[] = {13, 5};
    const uint32_t one = 1, zero = 0, three = 3, wide[] = {7, 1};
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshAttr at[] = {{"row", MESH_ATTR_U64, {.u64 = 0}}, {"col", MESH_ATTR_U64, {.u64 = 1}}};
    const struct { const char *pin; MeshRequest request; size_t operands; } cases[] = {
        {"S14.relation.compose.v1", {"relation.compose", NULL, 0}, 2},
        {"S14.relation.power.v1", {"relation.power", &exponent, 1}, 1},
        {"S14.relation.endpoint.v1", {"relation.endpoint", at, 2}, 1},
        {"S14.relation.endpoint.v1", {"relation.endpoint", NULL, 0}, 1},
    };
    for (size_t d = 0; d < sizeof domains / sizeof domains[0]; ++d) {
        const MeshDomain domain = domains[d];
        const MeshNumberInput unit = {.numerator = {1, 1, &one}};
        MeshNumberInput entries[] = {unit, unit, unit, unit};
        if (domain != MESH_DOMAIN_BOOL)
            entries[0].numerator = (MeshIntegerInput){domain == MESH_DOMAIN_MINPLUS ? -1 : 1, 2, wide};
        if (domain == MESH_DOMAIN_MINPLUS || domain == MESH_DOMAIN_Q)
            entries[0].denominator = (MeshIntegerInput){1, 1, &three};
        if (domain == MESH_DOMAIN_MINPLUS)
            entries[3] = (MeshNumberInput){.positive_infinity = true};
        const MeshRelationInput model = {domain, 2, 2, labels, labels, entries};
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            const char *pin = cases[i].pin;
            const MeshRequest *request = &cases[i].request;
            const size_t operands = cases[i].operands;
            size_t refused = 0, admitted = mesh_config_default().budget.live_bytes;
            assert(relation_live_trial(&model, pin, request, operands, admitted) == MESH_OK);
            while (admitted - refused > 1) {
                const size_t cap = refused + (admitted - refused) / 2;
                const MeshApiStatus status = relation_live_trial(&model, pin, request, operands, cap);
                if (status == MESH_OK)
                    admitted = cap;
                else {
                    assert(status == MESH_BUDGET);
                    refused = cap;
                }
            }
            assert(refused && relation_live_trial(&model, pin, request, operands, refused) == MESH_BUDGET);
            assert(relation_live_trial(&model, pin, request, operands, admitted) == MESH_OK);
        }
        if (domain == MESH_DOMAIN_Q) {
            MeshContext *ctx = NULL;
            MeshValue *matrix = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "relation.chain@1", &model, sizeof model, &matrix) == MESH_OK);
            entries[3].denominator = (MeshIntegerInput){1, 1, &zero};
            const MeshAccounting before = mesh_context_usage(ctx);
            MeshValue *unchanged = matrix;
            assert(mesh_value_import(ctx, "relation.chain@1", &model, sizeof model, &unchanged) == MESH_INVALID);
            assert(unchanged == matrix && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(matrix);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}
