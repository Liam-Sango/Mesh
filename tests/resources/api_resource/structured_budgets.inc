static void check_grid_status(MeshContext *ctx, const MeshRequest *request, MeshApiStatus status)
{
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", request->operation_id, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
}

static MeshValue *run_budgeted_grid(MeshContext *ctx, const MeshRequest *request, const char *pin,
                                    const MeshValue *const *operands, size_t inputs, bool planned)
{
    MeshValue *result = NULL;
    if (!planned) {
        check_grid_status(ctx, request, mesh_call_specialist(ctx, pin, request, operands, inputs, NULL, &result));
        return result;
    }
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slots[2], root;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t slot = 0; slot < inputs; ++slot)
        assert(mesh_graph_input(graph, slot, &slots[slot]) == MESH_OK);
    assert(mesh_graph_add(graph, request, slots, inputs, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    check_grid_status(ctx, request, mesh_plan_compile(ctx, graph, operands, inputs, NULL, &plan));
    mesh_graph_release(graph);
    check_grid_status(ctx, request, mesh_plan_run(ctx, plan, operands, inputs, &result, 1));
    mesh_plan_release(plan);
    return result;
}

enum {
    TT_BUDGET_AXES = 11, TT_BUDGET_RANK = 4,
    TT_BUDGET_CELLS = 3 * TT_BUDGET_AXES * TT_BUDGET_RANK * TT_BUDGET_RANK,
};

static const uint64_t tt_budget_ids[TT_BUDGET_AXES] = {5, 8, 11, 14, 17, 20, 23, 26, 29, 32, 35};
static const uint64_t tt_budget_dims[TT_BUDGET_AXES] = {2, 2, 2, 2, 2, 3, 2, 2, 2, 2, 2};
static const uint64_t tt_budget_ranks[TT_BUDGET_AXES + 1] = {1, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 1};

static int64_t tt_budget_coefficient(size_t axis, size_t left, size_t x, size_t right, size_t side)
{
    if (right == (left + x + side) % tt_budget_ranks[axis + 1])
        return 2;
    return (axis + x + left + 2 * right + side) % 4 != 0;
}

static MeshValue *tt_budget_import(MeshContext *ctx, size_t side)
{
    int64_t cores[TT_BUDGET_CELLS];
    size_t count = 0;
    for (size_t axis = 0; axis < TT_BUDGET_AXES; ++axis)
        for (size_t left = 0; left < tt_budget_ranks[axis]; ++left)
            for (size_t x = 0; x < tt_budget_dims[axis]; ++x)
                for (size_t right = 0; right < tt_budget_ranks[axis + 1]; ++right)
                    cores[count++] = tt_budget_coefficient(axis, left, x, right, side);
    const MeshTtI64Input input = {tt_budget_ids, tt_budget_dims, tt_budget_ranks, TT_BUDGET_AXES, cores, count};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static int64_t tt_budget_reference(const uint64_t *point, size_t side)
{
    int64_t partial[TT_BUDGET_RANK] = {1};
    for (size_t axis = 0; axis < TT_BUDGET_AXES; ++axis) {
        int64_t next[TT_BUDGET_RANK] = {0};
        for (size_t right = 0; right < tt_budget_ranks[axis + 1]; ++right)
            for (size_t left = 0; left < tt_budget_ranks[axis]; ++left)
                next[right] += partial[left] * tt_budget_coefficient(axis, left, point[axis], right, side);
        memcpy(partial, next, sizeof partial);
    }
    return partial[0];
}

static void verify_tt_budget_result(MeshContext *ctx, MeshValue *value, bool multiply)
{
    const size_t axes = multiply ? TT_BUDGET_AXES : TT_BUDGET_AXES - 3;
    MeshValueInfo info;
    assert(mesh_value_describe(value, &info) == MESH_OK && !strcmp(info.format_id, "function.tt@1") &&
           info.domain == MESH_DOMAIN_Z && info.logical_axis_count == axes);
    /* Work is cumulative across both plans, including point evaluations. */
    const size_t samples = SIZE_MAX == UINT32_MAX ? 2 : 6;
    for (size_t sample = 0; sample < samples; ++sample) {
        uint64_t original[TT_BUDGET_AXES], query[TT_BUDGET_AXES];
        size_t kept = 0;
        for (size_t axis = 0; axis < TT_BUDGET_AXES; ++axis) {
            original[axis] = (sample + (sample >> (axis % 3)) + axis) % tt_budget_dims[axis];
            if (!multiply && (axis == 0 || axis == 3 || axis == 10)) {
                original[axis] = axis == 0 ? 0 : 1;
            } else {
                if (!sample) {
                    MeshAxisGroup group;
                    assert(mesh_value_axis_group(value, "domain", kept, &group) == MESH_OK &&
                           group.id_base == tt_budget_ids[axis] && group.count == 1 &&
                           group.arity == tt_budget_dims[axis]);
                }
                query[kept++] = original[axis];
            }
        }
        assert(kept == axes);
        int64_t expected = tt_budget_reference(original, 0);
        if (multiply)
            expected *= tt_budget_reference(original, 1);
        const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {query, axes}}};
        const MeshRequest evaluate = {"function.evaluate", &indices, 1};
        const MeshValue *operands[] = {value};
        MeshValue *entry = NULL;
        check_grid_status(ctx, &evaluate, mesh_call(ctx, &evaluate, operands, 1, NULL, &entry));
        int64_t actual;
        assert(mesh_value_get_i64(ctx, entry, &actual) == MESH_OK && actual == expected);
        mesh_value_release(entry);
    }
}

static void check_tt_operation_budget(bool multiply)
{
    const uint64_t fixed_axes[] = {35, 5, 14}, fixed_values[] = {1, 0, 1};
    const MeshAttr fixing[] = {
        {"axes", MESH_ATTR_U64_LIST, {.u64_list = {fixed_axes, 3}}},
        {"indices", MESH_ATTR_U64_LIST, {.u64_list = {fixed_values, 3}}},
    };
    const MeshRequest request = multiply ? (MeshRequest){.operation_id = "function.multiply"}
                                         : (MeshRequest){"function.condition", fixing, 2};
    const char *pin = multiply ? "S18.tt.multiply.v1" : "S18.tt.condition.v1";
    const size_t inputs = multiply ? 2 : 1;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = 1024 * 1024;
    for (size_t limited = 0; limited < 2; ++limited) {
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *left = tt_budget_import(ctx, 0), *right = multiply ? tt_budget_import(ctx, 1) : NULL;
        const MeshValue *operands[] = {left, right};
        const MeshAccounting imported = mesh_context_usage(ctx);
        if (limited) {
            MeshValue *untouched = left;
            assert(mesh_call_specialist(ctx, pin, &request, operands, inputs, NULL, &untouched) == MESH_BUDGET);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(untouched == left && after.live_bytes == imported.live_bytes &&
                   after.emitted_bytes == imported.emitted_bytes);
        } else {
            for (size_t planned = 0; planned < 2; ++planned) {
                MeshValue *result = run_budgeted_grid(ctx, &request, pin, operands, inputs, planned != 0);
                verify_tt_budget_result(ctx, result, multiply);
                mesh_value_release(result);
            }
            assert(mesh_context_usage(ctx).live_bytes == imported.live_bytes);
            config.budget.work_units = imported.charged_work;
        }
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

/* The middle core grows when an interior rank valley disappears. The
 * last surviving core then collapses to two unit boundary ranks. */
static size_t check_ragged_train_budgets(void)
{
    const uint64_t axes[] = {11, 13, 15, 17}, dims[] = {1, 1, 1, 1};
    const uint64_t ranks[] = {1, 4, 1, 3, 1};
    int64_t ones[14];
    for (size_t i = 0; i < 14; ++i)
        ones[i] = 1;
    const MeshTtI64Input input = {axes, dims, ranks, 4, ones, 14};
    const FaultInput train = {"function.tt@1", &input, sizeof input};
    const uint64_t order[] = {13, 17, 11, 15}, zeros[4] = {0};
    const MeshAttr attrs[] = {
        {"axes", MESH_ATTR_U64_LIST, {.u64_list = {order, 4}}},
        {"indices", MESH_ATTR_U64_LIST, {.u64_list = {zeros, 4}}},
    };
    const PublicFaultCase cases[] = {
        {"S18.tt.condition.v1", train.format, {&train}, {"function.condition", attrs, 2},
         MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S18.tt.multiply.v1", train.format, {&train, &train}, {"function.multiply", NULL, 0},
         MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    const size_t faults = sweep_public_faults(&train, 1, cases, 2);

    /* Opposite rank profiles need 48 cells for the block sum. The
     * previous twice-the-input-size estimate only allowed 44. */
    const uint64_t lr[] = {1, 5, 1, 1}, rr[] = {1, 1, 5, 1};
    const MeshTtI64Input a = {axes, dims, lr, 3, ones, 11}, b = {axes, dims, rr, 3, ones, 11};
    MeshContext *ctx = NULL;
    MeshValue *left = NULL, *right = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, train.format, &a, sizeof a, &left) == MESH_OK);
    assert(mesh_value_import(ctx, train.format, &b, sizeof b, &right) == MESH_OK);
    const MeshValue *inputs[] = {left, right};
    const MeshRequest add = {.operation_id = "function.add"}, sum = {.operation_id = "function.sum"};
    MeshValue *result = run_budgeted_grid(ctx, &add, "S18.tt.add.v1", inputs, 2, false);
    const MeshValue *operand[] = {result};
    MeshValue *total = NULL;
    int64_t observed;
    assert(mesh_call(ctx, &sum, operand, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &observed) == MESH_OK && observed == 10);
    mesh_value_release(total);
    mesh_value_release(result);
    mesh_value_release(right);
    mesh_value_release(left);
    MeshValue *ragged = NULL;
    assert(mesh_value_import(ctx, train.format, &input, sizeof input, &ragged) == MESH_OK);
    const MeshValue *pair[] = {ragged, ragged};
    for (size_t i = 0; i < 2; ++i) {
        result = run_budgeted_grid(ctx, &cases[i].request, cases[i].implementation, pair, i + 1, true);
        operand[0] = result;
        assert(mesh_call(ctx, &sum, operand, 1, NULL, &total) == MESH_OK);
        assert(mesh_value_get_i64(ctx, total, &observed) == MESH_OK && observed == (i ? 144 : 12));
        mesh_value_release(total);
        mesh_value_release(result);
    }
    mesh_value_release(ragged);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return faults;
}

/* A transfer initializes its boundary with one, even for zero inputs. */
static void check_zero_width_transfer(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 0;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint64_t axes[] = {5}, dims[] = {1}, ranks[] = {1, 1};
    const int64_t zero[] = {0};
    const MeshTtI64Input input = {axes, dims, ranks, 1, zero, 1};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &value) == MESH_OK);
    const MeshRequest contract = {.operation_id = "function.contract"};
    const MeshValue *inputs[] = {value, value};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slots[2], root;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < 2; ++i)
        assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
    assert(mesh_graph_add(graph, &contract, slots, 2, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan) == MESH_BUDGET && !plan);
    mesh_graph_release(graph);

    const MeshAttr selected = {"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes, 1}}};
    const MeshRequest project = {"field.project", &selected, 1};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &project, slots, 1, &root) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &root, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, inputs, 1, NULL, &plan) == MESH_BUDGET && !plan);
    mesh_graph_release(graph);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static size_t check_tt_operation_budgets(void)
{
    check_zero_width_transfer();
    check_tt_operation_budget(true);
    check_tt_operation_budget(false);
    return check_ragged_train_budgets();
}

enum {
    CSR_BUDGET_ORDER = 18,
    CSR_BUDGET_BANDWIDTH = 3,
    CSR_BUDGET_CELLS = CSR_BUDGET_ORDER * CSR_BUDGET_ORDER
};

static MeshValue *import_csr_budget_grid(MeshContext *ctx, size_t seed, int *dense)
{
    const size_t n = CSR_BUDGET_ORDER;
    size_t offsets[CSR_BUDGET_ORDER + 1] = {0}, columns[CSR_BUDGET_CELLS], nnz = 0;
    uint32_t magnitudes[CSR_BUDGET_CELLS];
    MeshNumberInput entries[CSR_BUDGET_CELLS];
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            if (j + CSR_BUDGET_BANDWIDTH < i || i + CSR_BUDGET_BANDWIDTH < j)
                continue;
            const size_t pattern = 3 * i + 2 * j + seed;
            const int magnitude = (int)(pattern % 7 + 1);
            int value = pattern % 2 ? -magnitude : magnitude;
            /* Identical right rows make the first product row cancel exactly. */
            if (seed == 1 && i == 0)
                value = j == 0 ? 1 : j == 1 ? -1 : 0;
            if (seed == 4 && i < 2)
                value = j <= CSR_BUDGET_BANDWIDTH ? (int)j + 1 : 0;
            dense[i * n + j] = value;
            if (value) {
                columns[nnz] = j;
                magnitudes[nnz] = (uint32_t)(value < 0 ? -value : value);
                entries[nnz] = (MeshNumberInput){.numerator = {value < 0 ? -1 : 1, 1, &magnitudes[nnz]}};
                ++nnz;
            }
        }
        offsets[i + 1] = nnz;
    }
    const MeshCsrInput input = {MESH_DOMAIN_Z, n, n, nnz, offsets, columns, n + 1, nnz, entries, nnz};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "linear.csr@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static void verify_csr_budget_grid(MeshContext *ctx, MeshValue *result, const int *a, const int *b)
{
    const size_t n = CSR_BUDGET_ORDER;
    const uint32_t one = 1;
    size_t nnz = 0;
    for (size_t j = 0; j < n; ++j) {
        int64_t column[CSR_BUDGET_ORDER] = {0};
        for (size_t i = 0; i < n; ++i) {
            for (size_t k = 0; k < n; ++k)
                column[i] += (int64_t)a[i * n + k] * b[k * n + j];
            nnz += column[i] != 0;
        }
        assert(column[0] == 0);
        MeshNumberInput basis[CSR_BUDGET_ORDER] = {0};
        basis[j].numerator = (MeshIntegerInput){1, 1, &one};
        const MeshNumericVectorInput input = {MESH_DOMAIN_Z, n, NULL, basis};
        MeshValue *point = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &point) == MESH_OK);
        const MeshRequest apply = {.operation_id = "linear.apply"};
        const MeshValue *operands[] = {result, point};
        MeshValue *observed = NULL;
        check_grid_status(ctx, &apply,
                          mesh_call_specialist(ctx, "S21.csr.apply.v1", &apply, operands, 2, NULL, &observed));
        MeshBlob values = {0};
        assert(mesh_value_export(ctx, observed, "array/row-major-i64", NULL, 0, &values) == MESH_OK);
        assert(values.size == sizeof column && !memcmp(values.data, column, sizeof column));
        mesh_blob_release(ctx, &values);
        mesh_value_release(observed);
        mesh_value_release(point);
    }
    MeshValueInfo info;
    assert(mesh_value_describe(result, &info) == MESH_OK && !strcmp(info.format_id, "linear.csr@1") &&
           info.domain == MESH_DOMAIN_Z && info.terms_upper == nnz);
}

static void check_csr_compose_budget(void)
{
    const MeshRequest compose = {.operation_id = "linear.compose"};
    const char *pin = "S21.csr.compose.v1";
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = 1024 * 1024;
    for (size_t limited = 0; limited < 2; ++limited) {
        MeshContext *ctx = NULL;
        int a[CSR_BUDGET_CELLS] = {0}, b[CSR_BUDGET_CELLS] = {0};
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *left = import_csr_budget_grid(ctx, 1, a), *right = import_csr_budget_grid(ctx, 4, b);
        const MeshValue *operands[] = {left, right};
        const MeshAccounting imported = mesh_context_usage(ctx);
        if (limited) {
            MeshValue *untouched = left;
            assert(mesh_call_specialist(ctx, pin, &compose, operands, 2, NULL, &untouched) == MESH_BUDGET);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(untouched == left && after.live_bytes == imported.live_bytes &&
                   after.emitted_bytes == imported.emitted_bytes);
        } else {
            for (size_t planned = 0; planned < 2; ++planned) {
                MeshValue *result = run_budgeted_grid(ctx, &compose, pin, operands, 2, planned != 0);
                verify_csr_budget_grid(ctx, result, a, b);
                mesh_value_release(result);
            }
            assert(mesh_context_usage(ctx).live_bytes == imported.live_bytes);
            config.budget.work_units = imported.charged_work;
        }
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}
