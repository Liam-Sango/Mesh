static size_t sweep_matrix_operations(const FaultInput *inputs, const MeshNumericVectorInput *rhs, bool foreign)
{
    const MeshDomain domain = rhs->domain;
    const char *scalar = domain == MESH_DOMAIN_INTERVAL ? "scalar.interval@1" :
                         domain == MESH_DOMAIN_Z ? "scalar.bigint@1" : "scalar.rational@1";
    const FaultOperation rank_ops[] = {
        {"S20.low_rank.apply.v1", "linear.apply", "vector.number@1", SECOND_VECTOR, domain},
        {"S20.low_rank.transpose.v1", "linear.transpose", "linear.low_rank@1", NO_SECOND_OPERAND, domain},
        {"S20.low_rank.add.v1", "linear.add", "linear.low_rank@1", SECOND_MATRIX, domain},
        {"S20.low_rank.compose.v1", "linear.compose", "linear.low_rank@1", SECOND_MATRIX, domain},
        {"S20.low_rank.trace.v1", "linear.trace", scalar, NO_SECOND_OPERAND, domain},
    };
    const FaultOperation csr_ops[] = {
        {"S21.csr.apply.v1", "linear.apply", "vector.number@1", SECOND_VECTOR, domain},
        {"S21.csr.transpose.v1", "linear.transpose", "linear.csr@1", NO_SECOND_OPERAND, domain},
        {"S21.csr.add.v1", "linear.add", "linear.csr@1", SECOND_MATRIX, domain},
        {"S21.csr.compose.v1", "linear.compose", "linear.csr@1", SECOND_MATRIX, domain},
    };
    const FaultOperation band_ops[] = {
        {"S22.banded.apply.v1", "linear.apply", "vector.number@1", SECOND_VECTOR, domain},
        {"S22.banded.transpose.v1", "linear.transpose", "linear.banded@1", NO_SECOND_OPERAND, domain},
        {"S22.banded.compose.v1", "linear.compose", "linear.banded@1", SECOND_MATRIX, domain},
        {"S22.banded.solve.v1", "linear.solve_tridiagonal", "vector.number@1", SECOND_VECTOR, domain},
    };
    size_t checked = sweep_pinned_operations(&inputs[1], rhs, csr_ops, sizeof csr_ops / sizeof *csr_ops,
                                              NULL, foreign);
    if (domain != MESH_DOMAIN_GF2) {
        const size_t band_count = sizeof band_ops / sizeof *band_ops - (domain == MESH_DOMAIN_Z ? 1 : 0);
        checked += sweep_pinned_operations(&inputs[0], rhs, rank_ops, sizeof rank_ops / sizeof *rank_ops,
                                           NULL, foreign);
        checked += sweep_pinned_operations(&inputs[2], rhs, band_ops, band_count, NULL, foreign);
    }
    return checked;
}

enum { CHAIN_LOW_RANK, CHAIN_CSR, CHAIN_BANDED, CHAIN_POINT, CHAIN_INPUTS };

static const int matrix_chain_data[CHAIN_INPUTS][4] = {
    {2, -1, 3, 1}, {1, 2, -2, 1}, {2, 1, -1, 3}, {3, -2, 0, 0},
};
static const size_t matrix_chain_uncertain[] = {0, 2, 1, 1};

static MeshValue *matrix_chain_input(MeshContext *ctx, MeshDomain domain, size_t item)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput interval_unit = {.interval = {1, 1}};
    uint32_t magnitude[4];
    MeshNumberInput entries[4] = {0};
    for (size_t i = 0; i < 4; ++i) {
        const int value = matrix_chain_data[item][i];
        if (domain == MESH_DOMAIN_INTERVAL) {
            const double lower = (double)value / 2;
            entries[i].interval = (MeshInterval){lower, lower + (i == matrix_chain_uncertain[item] ? 0.5 : 0)};
        } else if (domain == MESH_DOMAIN_GF2) {
            if ((unsigned)value & 1u)
                entries[i] = unit;
        } else if (value) {
            magnitude[i] = (uint32_t)(value < 0 ? -value : value);
            entries[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, magnitude + i};
            if (domain == MESH_DOMAIN_Q)
                entries[i].denominator = (MeshIntegerInput){1, 1, &two};
        }
    }

    MeshValue *value = NULL;
    if (item == CHAIN_POINT) {
        const MeshNumericVectorInput point = {domain, 2, NULL, entries};
        assert(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &value) == MESH_OK);
    } else if (item == CHAIN_CSR || domain == MESH_DOMAIN_GF2) {
        size_t rows[3] = {0}, columns[4], count = 0;
        MeshNumberInput stored[4];
        for (size_t row = 0; row < 2; ++row) {
            for (size_t col = 0; col < 2; ++col) {
                const MeshNumberInput *entry = &entries[row * 2 + col];
                if (domain != MESH_DOMAIN_GF2 || entry->numerator.sign) {
                    columns[count] = col;
                    stored[count++] = *entry;
                }
            }
            rows[row + 1] = count;
        }
        const MeshCsrInput matrix = {domain, 2, 2, count, rows, columns, 3, count, stored, count};
        assert(mesh_value_import(ctx, "linear.csr@1", &matrix, sizeof matrix, &value) == MESH_OK);
    } else if (item == CHAIN_LOW_RANK) {
        const MeshNumberInput diagonal = domain == MESH_DOMAIN_INTERVAL ? interval_unit : unit;
        const MeshNumberInput identity[] = {diagonal, zero, zero, diagonal};
        const MeshLowRankInput matrix = {domain, 2, 2, 2, entries, identity, 4, 4};
        assert(mesh_value_import(ctx, "linear.low_rank@1", &matrix, sizeof matrix, &value) == MESH_OK);
    } else {
        const MeshNumberInput band[] = {zero, entries[0], entries[1], entries[2], entries[3], zero};
        const MeshBandedInput matrix = {domain, 2, 1, 1, band, 6};
        assert(mesh_value_import(ctx, "linear.banded@1", &matrix, sizeof matrix, &value) == MESH_OK);
    }
    return value;
}

static MeshGraph *matrix_chain_graph(MeshContext *ctx)
{
    MeshGraph *graph = NULL;
    MeshNodeId slots[CHAIN_INPUTS], applied, middle, transposed, branch, outputs[3];
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshRequest transpose = {.operation_id = "linear.transpose"};
    const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    const MeshRequest entry = {"vector.entry", &index, 1};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < CHAIN_INPUTS; ++i)
        assert(mesh_graph_input(graph, i, slots + i) == MESH_OK);
    const MeshNodeId b_args[] = {slots[CHAIN_CSR], slots[CHAIN_POINT]};
    assert(mesh_graph_add(graph, &apply, b_args, 2, &applied) == MESH_OK);
    const MeshNodeId a_args[] = {slots[CHAIN_LOW_RANK], applied};
    assert(mesh_graph_add(graph, &apply, a_args, 2, &middle) == MESH_OK);
    const MeshNodeId c_args[] = {slots[CHAIN_BANDED], middle};
    assert(mesh_graph_add(graph, &apply, c_args, 2, &outputs[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &transpose, slots + CHAIN_LOW_RANK, 1, &transposed) == MESH_OK);
    const MeshNodeId branch_args[] = {transposed, applied};
    assert(mesh_graph_add(graph, &apply, branch_args, 2, &branch) == MESH_OK);
    assert(mesh_graph_add(graph, &entry, &branch, 1, &outputs[1]) == MESH_OK);
    outputs[2] = applied;
    assert(mesh_graph_set_outputs(graph, outputs, 3) == MESH_OK);
    return graph;
}

static void matrix_chain_mul(const double a[4], const double x[2], double out[2])
{
    out[0] = a[0] * x[0] + a[1] * x[1];
    out[1] = a[2] * x[0] + a[3] * x[1];
}

static void matrix_chain_expected(MeshDomain domain, MeshInterval ranges[5])
{
    const unsigned corners = domain == MESH_DOMAIN_INTERVAL ? 1u << CHAIN_INPUTS : 1u;
    const double scale = domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_GF2 ? 1 : 2;
    for (size_t i = 0; i < 5; ++i)
        ranges[i] = (MeshInterval){INFINITY, -INFINITY};
    for (unsigned mask = 0; mask < corners; ++mask) {
        double inputs[CHAIN_INPUTS][4];
        for (size_t i = 0; i < CHAIN_INPUTS; ++i)
            for (size_t j = 0; j < 4; ++j) {
                const int original = matrix_chain_data[i][j];
                const int shift = j == matrix_chain_uncertain[i] ? (int)((mask >> i) & 1u) : 0;
                inputs[i][j] = domain == MESH_DOMAIN_GF2 ? (double)((unsigned)original & 1u)
                                                         : (double)(original + shift) / scale;
            }
        double result[5], after_a[2];
        const double *a = inputs[CHAIN_LOW_RANK];
        matrix_chain_mul(inputs[CHAIN_CSR], inputs[CHAIN_POINT], result + 3);
        matrix_chain_mul(a, result + 3, after_a);
        matrix_chain_mul(inputs[CHAIN_BANDED], after_a, result);
        result[2] = a[0] * result[3] + a[2] * result[4];
        for (size_t j = 0; j < 5; ++j) {
            const double x = domain == MESH_DOMAIN_GF2 ? (double)((unsigned)(int)result[j] & 1u) : result[j];
            if (x < ranges[j].lower)
                ranges[j].lower = x;
            if (x > ranges[j].upper)
                ranges[j].upper = x;
        }
    }
}

static void check_matrix_chain_scalar(MeshContext *ctx, const MeshValue *out,
                                      MeshDomain domain, MeshInterval expected)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, out, &actual) == MESH_OK);
        assert(isfinite(actual.lower) && isfinite(actual.upper) &&
               actual.lower <= expected.lower && actual.upper >= expected.upper);
    } else if (domain == MESH_DOMAIN_Q) {
        int numerator = (int)(16 * expected.lower), divisor = 16;
        assert(expected.lower == expected.upper && (double)numerator / divisor == expected.lower);
        while (divisor > 1 && numerator % 2 == 0) {
            numerator /= 2;
            divisor /= 2;
        }
        char expected_text[40];
        if (divisor == 1)
            snprintf(expected_text, sizeof expected_text, "%d", numerator);
        else
            snprintf(expected_text, sizeof expected_text, "%d/%d", numerator, divisor);
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, expected_text));
        mesh_blob_release(ctx, &text);
    } else {
        int64_t actual;
        assert(mesh_value_get_i64(ctx, out, &actual) == MESH_OK && (double)actual == expected.lower);
    }
}

static void check_matrix_chain_results(MeshContext *ctx, MeshValue *const outputs[3], MeshDomain domain,
                                        const MeshPolicy *policy)
{
    MeshInterval expected[5];
    matrix_chain_expected(domain, expected);
    check_matrix_chain_scalar(ctx, outputs[1], domain, expected[2]);
    for (size_t i = 0; i < 2; ++i) {
        const MeshValue *source = outputs[i ? 2 : 0];
        const MeshValue *args[] = {source};
        for (size_t j = 0; j < 2; ++j) {
            const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = j};
            const MeshRequest entry = {"vector.entry", &index, 1};
            MeshValue *value = NULL;
            assert(mesh_call(ctx, &entry, args, 1, policy, &value) == MESH_OK);
            check_matrix_chain_scalar(ctx, value, domain, expected[(i ? 3 : 0) + j]);
            mesh_value_release(value);
        }
    }
}

typedef struct { size_t planning, running; } MatrixChainAllocations;

static MatrixChainAllocations matrix_chain_trial(MeshDomain domain, size_t compile_fault, size_t run_fault)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    config.budget.work_units = SIZE_MAX;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) {
        config.budget.max_coefficient_bits = 64;
        policy.precision = MESH_PRECISION_ENCLOSED;
    }
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *inputs[CHAIN_INPUTS];
    const MeshValue *args[CHAIN_INPUTS];
    for (size_t i = 0; i < CHAIN_INPUTS; ++i) {
        inputs[i] = matrix_chain_input(ctx, domain, i);
        args[i] = inputs[i];
    }
    MeshGraph *graph = matrix_chain_graph(ctx);
    MeshPlan *plan = NULL;
    MeshAccounting before = mesh_context_usage(ctx);
    size_t start = allocator.calls;
    allocator.fail_on = compile_fault ? start + compile_fault : 0;
    MeshApiStatus status = mesh_plan_compile(ctx, graph, args, CHAIN_INPUTS, &policy, &plan);
    const size_t planning = allocator.calls - start;
    if (compile_fault) {
        assert(status == MESH_NOMEM && plan == NULL && planning >= compile_fault);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        allocator.fail_on = 0;
        status = mesh_plan_compile(ctx, graph, args, CHAIN_INPUTS, &policy, &plan);
    }
    if (status != MESH_OK)
        fprintf(stderr, "matrix chain (%d) compile: %s (%s)\n", (int)domain,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_plan_output_count(plan) == 3);
    if (!compile_fault && !run_fault) {
        MeshBlob description = {0};
        assert(mesh_plan_explain(ctx, plan, &description) == MESH_OK);
        assert(strstr(description.data, "S21.csr.apply.v1") && strstr(description.data, "mesh.vector.entry.v1"));
        if (domain != MESH_DOMAIN_GF2) {
            assert(strstr(description.data, "S20.low_rank.transpose.v1") &&
                   strstr(description.data, "S20.low_rank.apply.v1") &&
                   strstr(description.data, "S22.banded.apply.v1"));
        }
        mesh_blob_release(ctx, &description);
    }

    MeshValue *outputs[] = {inputs[0], inputs[1], inputs[2]};
    before = mesh_context_usage(ctx);
    start = allocator.calls;
    allocator.fail_on = run_fault ? start + run_fault : 0;
    status = mesh_plan_run(ctx, plan, args, CHAIN_INPUTS, outputs, 3);
    const size_t running = allocator.calls - start;
    if (run_fault) {
        assert(status == MESH_NOMEM && running >= run_fault);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        for (size_t i = 0; i < 3; ++i)
            assert(outputs[i] == inputs[i]);
        allocator.fail_on = 0;
        status = mesh_plan_run(ctx, plan, args, CHAIN_INPUTS, outputs, 3);
    }
    if (status != MESH_OK)
        fprintf(stderr, "matrix chain (%d) run: %s (%s)\n", (int)domain,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    check_matrix_chain_results(ctx, outputs, domain, &policy);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(outputs[i]);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    mesh_plan_release(plan);
    for (size_t i = 0; i < CHAIN_INPUTS; ++i)
        mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return (MatrixChainAllocations){planning, running};
}

static size_t check_matrix_chain_allocations(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL, MESH_DOMAIN_GF2};
    size_t planning = 0, running = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MatrixChainAllocations base = matrix_chain_trial(domains[i], 0, 0);
        assert(base.planning && base.running);
        for (size_t fault = 1; fault <= base.planning; ++fault)
            matrix_chain_trial(domains[i], fault, 0);
        for (size_t fault = 1; fault <= base.running; ++fault)
            matrix_chain_trial(domains[i], 0, fault);
        planning += base.planning;
        running += base.running;
    }
    printf("Matrix chain allocation faults passed (%zu compile, %zu run).\n", planning, running);
    return planning + running;
}

static size_t sweep_matrix_domain(MeshDomain domain, const MeshNumberInput *data,
                                  MeshNumberInput unit, MeshNumberInput zero)
{
    const size_t offsets[] = {0, 2, 4}, indices[] = {0, 1, 0, 1};
    const MeshNumberInput transposed[] = {data[0], data[2], data[1], data[3]},
                          eye[] = {unit, zero, zero, unit},
                          band[] = {zero, data[0], data[1], data[2], data[3], zero},
                          rhs_entries[] = {unit, data[1]};
    const MeshLowRankInput low_rank = {domain, 2, 2, 2, data, eye, 4, 4};
    const MeshCsrInput csr = {domain, 2, 2, 4, offsets, indices, 3, 4, data, 4};
    const MeshCscInput csc = {domain, 2, 2, 4, offsets, indices, 3, 4, transposed, 4};
    const MeshBandedInput banded = {domain, 2, 1, 1, band, 6};
    const MeshNumericVectorInput rhs = {domain, 2, NULL, rhs_entries};
    const FaultInput inputs[] = {{"linear.low_rank@1", &low_rank, sizeof low_rank},
                                 {"linear.csr@1", &csr, sizeof csr},
                                 {"linear.banded@1", &banded, sizeof banded},
                                 {"linear.csc@1", &csc, sizeof csc}};
    size_t checked = sweep_import(&inputs[1]) + sweep_import(&inputs[3]);
    if (domain != MESH_DOMAIN_GF2)
        checked += sweep_import(&inputs[0]) + sweep_import(&inputs[2]);
    return checked + sweep_matrix_operations(inputs, &rhs, true);
}

static size_t check_matrix_allocations(void)
{
    const uint32_t one = 1, two = 2, three = 3, wide_magnitude[] = {3, 0, 1};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput negative_half = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
                          three_halves = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
                          wide = {.numerator = {1, 3, wide_magnitude}, .denominator = {1, 1, &three}};
    const size_t row_offsets[] = {0, 2, 4}, indices[] = {0, 1, 0, 1}, wide_offsets[] = {0, 1}, first = 0;
    const MeshNumberInput row_major[] = {twice, negative_half, three_halves, twice},
                          column_major[] = {twice, three_halves, negative_half, twice},
                          eye[] = {unit, zero, zero, unit}, band[] = {zero, twice, negative_half, three_halves, twice, zero},
                          rhs_entries[] = {unit, twice};
    const MeshLowRankInput low_rank = {MESH_DOMAIN_Q, 2, 2, 2, row_major, eye, 4, 4},
                           wide_rank = {MESH_DOMAIN_Q, 1, 1, 1, &wide, &unit, 1, 1};
    const MeshCsrInput csr = {MESH_DOMAIN_Q, 2, 2, 4, row_offsets, indices, 3, 4, row_major, 4},
                       wide_csr = {MESH_DOMAIN_Q, 1, 1, 1, wide_offsets, &first, 2, 1, &wide, 1};
    const MeshCscInput csc = {MESH_DOMAIN_Q, 2, 2, 4, row_offsets, indices, 3, 4, column_major, 4},
                       wide_csc = {MESH_DOMAIN_Q, 1, 1, 1, wide_offsets, &first, 2, 1, &wide, 1};
    const MeshBandedInput banded = {MESH_DOMAIN_Q, 2, 1, 1, band, 6},
                          wide_band = {MESH_DOMAIN_Q, 1, 0, 0, &wide, 1};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, rhs_entries}, single_rhs = {MESH_DOMAIN_Q, 1, NULL, &unit};
    const FaultInput normal[] = {{"linear.low_rank@1", &low_rank, sizeof low_rank},
                                  {"linear.csr@1", &csr, sizeof csr},
                                  {"linear.banded@1", &banded, sizeof banded},
                                  {"linear.csc@1", &csc, sizeof csc}};
    const FaultInput large_coefficients[] = {{"linear.low_rank@1", &wide_rank, sizeof wide_rank},
                                              {"linear.csr@1", &wide_csr, sizeof wide_csr},
                                              {"linear.banded@1", &wide_band, sizeof wide_band},
                                              {"linear.csc@1", &wide_csc, sizeof wide_csc}};
    size_t imports = 0;
    for (size_t i = 0; i < sizeof normal / sizeof *normal; ++i) {
        imports += sweep_import(&normal[i]);
        imports += sweep_import(&large_coefficients[i]);
    }
    const size_t small_operations = sweep_matrix_operations(normal, &rhs, true);
    const size_t wide_operations = sweep_matrix_operations(large_coefficients, &single_rhs, false);
    const MeshNumberInput signed_entries[] = {{.numerator = {1, 3, wide_magnitude}},
                                              {.numerator = {-1, 1, &one}}, twice,
                                              {.numerator = {-1, 3, wide_magnitude}}};
    const MeshNumberInput interval_entries[] = {{.interval = {2, 2.125}}, {.interval = {-0.625, -0.5}},
                                                {.interval = {1, 1.25}}, {.interval = {2, 2.25}}};
    const MeshNumberInput interval_unit = {.interval = {1, 1}};
    const MeshNumberInput gf2_entries[] = {unit, unit, unit, unit};
    const size_t integer_paths = sweep_matrix_domain(MESH_DOMAIN_Z, signed_entries, unit, zero);
    const size_t interval_paths = sweep_matrix_domain(MESH_DOMAIN_INTERVAL, interval_entries, interval_unit, zero);
    const size_t gf2_paths = sweep_matrix_domain(MESH_DOMAIN_GF2, gf2_entries, unit, zero);
    printf("Matrix allocation faults passed (%zu Q imports, %zu compact Q routes, %zu wide Q routes, "
           "%zu Z, %zu interval, %zu GF(2)).\n",
           imports, small_operations, wide_operations, integer_paths, interval_paths, gf2_paths);
    return imports + small_operations + wide_operations + integer_paths + interval_paths + gf2_paths;
}
