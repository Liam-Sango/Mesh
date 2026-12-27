#include <mesh/formats/structured_numeric.h>
#include <mesh/formats/vector.h>
#include <mesh/mesh.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static MeshValue *signal(MeshContext *ctx, const uint32_t *a, size_t n)
{
    MeshValue *v = NULL;
    MeshModularSignalInput x = {n, a};
    assert(mesh_value_import(ctx, "signal.modular@1", &x, sizeof x, &v) == MESH_OK);
    return v;
}
static void check(MeshContext *ctx, MeshValue *v, const uint32_t *want, size_t n)
{
    MeshBlob b = {0};
    assert(mesh_value_export(ctx, v, "array/u32", NULL, 0, &b) == MESH_OK);
    assert(b.size == n * sizeof(uint32_t));
    assert(!n || !memcmp(b.data, want, b.size));
    mesh_blob_release(ctx, &b);
}

static void check_rational_text(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void check_rational_ridge(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}},
                          half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
                          negative = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshNumberInput u[] = {half, third, zero, half}, v[] = {unit, half, half, unit};
    const MeshNumberInput y[] = {unit, negative};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 2, 2, u, v, y, half};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    const MeshRequest loss = {.operation_id = "optimization.loss"};
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *weights = NULL, *objective = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
    const MeshValue *input[] = {model};
    assert(mesh_call_specialist(ctx, "S50", &solve, input, 1, NULL, &weights) == MESH_OK);
    /* Dense normal equations are [145 74; 74 157] w = [60; 12]. */
    const char *expected[] = {"948/1921", "-300/1921"};
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
    const MeshRequest get = {"vector.entry", &index, 1};
    const MeshValue *weight_args[] = {weights};
    for (uint64_t i = 0; i < 2; ++i) {
        index.as.u64 = i;
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &get, weight_args, 1, NULL, &entry) == MESH_OK);
        check_rational_text(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
    const MeshValue *loss_args[] = {model, weights};
    assert(mesh_call_specialist(ctx, "S50", &loss, loss_args, 2, NULL, &objective) == MESH_OK);
    check_rational_text(ctx, objective, "3472/1921");
    mesh_value_release(objective);
    mesh_value_release(weights);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rational_woodbury(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}},
                          half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
                          negative = {.numerator = {-1, 1, &one}}, zero = {0};
    const MeshNumberInput identity[] = {unit, zero, zero, unit};
    const MeshNumberInput u[] = {half, third, zero, half}, v[] = {unit, half, half, unit};
    const MeshNumberInput c[] = {half, third, zero, unit}, forcing[] = {unit, negative};
    const MeshNumberInput observer[] = {half, third};
    const MeshWoodburyInput system = {MESH_DOMAIN_Q, 2, 2, identity, u, v, c, forcing, u, forcing};
    const MeshNumericVectorInput observation = {MESH_DOMAIN_Q, 2, NULL, observer};
    const MeshRequest solve = {.operation_id = "system.solve_updated"},
                      observe = {.operation_id = "system.observe"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 250000000;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *vector = NULL, *x = NULL, *measured = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "system.woodbury@1", &system, sizeof system, &model) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &observation, sizeof observation, &vector) == MESH_OK);
    const MeshValue *args[] = {model, vector};
    assert(mesh_call_specialist(ctx, "S28", &solve, args, 1, NULL, &x) == MESH_OK);
    /* The dense system is [12 5; 2 12] x = [8; -8]. */
    const char *expected[] = {"68/67", "-56/67"};
    const MeshValue *entry_args[] = {x};
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
    const MeshRequest get = {"vector.entry", &index, 1};
    for (uint64_t i = 0; i < 2; ++i) {
        index.as.u64 = i;
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &get, entry_args, 1, NULL, &entry) == MESH_OK);
        check_rational_text(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
    assert(mesh_call_specialist(ctx, "S28", &observe, args, 2, NULL, &measured) == MESH_OK);
    check_rational_text(ctx, measured, "46/201");
    mesh_value_release(measured);
    mesh_value_release(x);
    mesh_value_release(vector);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_ridge_coefficient_cap(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput a = {.numerator = {1, 1, &one}}, b = {.numerator = {1, 1, &two}};
    const MeshNumberInput u[] = {a, b}, v[] = {a, a};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 2, 1, u, v, u, a};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    for (size_t cap = 10; cap <= 11; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *model = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
        const MeshValue *input[] = {model};
        MeshValue *weights = model;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S50", &solve, input, 1, NULL, &weights);
        if (cap == 10) {
            assert(status == MESH_BUDGET && weights == model);
        } else {
            assert(status == MESH_OK && weights != model);
            const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 1};
            const MeshRequest get = {"vector.entry", &index, 1};
            const MeshValue *weight_args[] = {weights};
            MeshValue *entry = NULL;
            assert(mesh_call(ctx, &get, weight_args, 1, NULL, &entry) == MESH_OK);
            check_rational_text(ctx, entry, "5/11");
            mesh_value_release(entry);
            mesh_value_release(weights);
        }
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_integer_ridge_plan(void)
{
    enum { ROWS = 8, COLS = 4, RANK = 2 };
    const uint32_t one = 1, two = 2, penalty = ROWS / RANK, scale = 511;
    const uint32_t target = (COLS / RANK) * scale * scale + 1;
    MeshNumberInput u[ROWS * RANK] = {0}, v[COLS * RANK] = {0}, y[ROWS];
    for (size_t i = 0; i < ROWS; ++i) {
        u[i * RANK + i % RANK].numerator = (MeshIntegerInput){1, 1, &one};
        y[i] = (MeshNumberInput){.numerator = {i % RANK ? -1 : 1, 1, &target}};
    }
    for (size_t i = 0; i < COLS; ++i)
        v[i * RANK + i % RANK].numerator = (MeshIntegerInput){1, 1, &scale};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, ROWS, COLS, RANK, u, v, y,
                                        {.numerator = {1, 1, &penalty}}};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = 512 * 1024;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *fractional = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
    v[0].denominator = (MeshIntegerInput){1, 1, &two};
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &fractional) == MESH_OK);
    MeshValueInfo integer_info, fractional_info;
    assert(mesh_value_describe(model, &integer_info) == MESH_OK && mesh_value_describe(fractional, &fractional_info) == MESH_OK);
    assert(integer_info.coefficient_bits_upper == fractional_info.coefficient_bits_upper);
    assert(integer_info.stored_bytes == fractional_info.stored_bytes);
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"};
    const MeshValue *args[] = {model};
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId input, output;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    assert(mesh_graph_add(graph, &solve, &input, 1, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    MeshValue *weights = NULL;
    assert(mesh_plan_run(ctx, plan, args, 1, &weights, 1) == MESH_OK);
    const int64_t expected[] = {511, -511, 511, -511};
    MeshBlob entries = {0};
    assert(mesh_value_export(ctx, weights, "array/row-major-i64", NULL, 0, &entries) == MESH_OK);
    assert(entries.size == sizeof expected && !memcmp(entries.data, expected, sizeof expected));
    mesh_blob_release(ctx, &entries);
    const MeshValue *changed[] = {fractional};
    MeshValue *unchanged = weights;
    assert(mesh_plan_run(ctx, plan, changed, 1, &unchanged, 1) == MESH_STALE_PLAN && unchanged == weights);
    mesh_value_release(weights);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(fractional);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *system_vector_entry(MeshContext *ctx, const MeshValue *vector, uint64_t index,
                                      const MeshPolicy *policy)
{
    const MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest request = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {vector};
    MeshValue *entry = NULL;
    assert(mesh_call(ctx, &request, args, 1, policy, &entry) == MESH_OK);
    return entry;
}

static void check_wide_woodbury_boundaries(void)
{
    const uint32_t one = 1, two = 2, three = 3, limbs[] = {1, 0, 1}, doubled[] = {2, 0, 2};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput base_x = {.numerator = {1, 3, limbs}}, force = {.numerator = {1, 3, doubled}};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput a0[] = {zero, twice, unit, zero}, u[] = {twice, zero}, v[] = {half, half};
    const MeshNumberInput w[] = {zero, unit}, x0[] = {unit, base_x}, f[] = {force, unit};
    const MeshNumberInput obs[] = {{.numerator = {-1, 1, &one}},
                                   {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}}};
    const MeshWoodburyInput system = {MESH_DOMAIN_Q, 2, 1, a0, u, v, &twice, f, w, x0};
    const MeshNumericVectorInput observer = {MESH_DOMAIN_Q, 2, NULL, obs};
    const MeshRequest solve = {.operation_id = "system.solve_updated"}, observe = {.operation_id = "system.observe"};
    const size_t caps[] = {464, 465, 469, 470};
    for (size_t i = 0; i < sizeof caps / sizeof *caps; ++i) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = caps[i];
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *model = NULL, *vector = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "system.woodbury@1", &system, sizeof system, &model) == MESH_OK);
        assert(mesh_value_import(ctx, "vector.number@1", &observer, sizeof observer, &vector) == MESH_OK);
        const MeshValue *args[] = {model, vector};
        MeshValue *solution = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &solve, args, 1, NULL, &solution) :
            mesh_call_specialist(ctx, "S28.solve.v1", &solve, args, 1, NULL, &solution);
        if (i == 0) {
            assert(status == MESH_BUDGET && solution == model);
        } else {
            assert(status == MESH_OK && solution != model);
            /* The dense updated matrix has rows [2,4], [1,0] and RHS [2T,1],
             * where T=2^64+1. Its solution is [1, 2^63]. */
            const char *expected[] = {"1", "9223372036854775808"};
            for (size_t j = 0; j < 2; ++j) {
                MeshValue *entry = system_vector_entry(ctx, solution, j, NULL);
                check_rational_text(ctx, entry, expected[j]);
                mesh_value_release(entry);
            }
            mesh_value_release(solution);
        }
        const size_t emitted = mesh_context_usage(ctx).emitted_bytes;
        MeshValue *measurement = model;
        const MeshApiStatus observed = i == 3 ? mesh_call(ctx, &observe, args, 2, NULL, &measurement) :
            mesh_call_specialist(ctx, "S28.observe.v1", &observe, args, 2, NULL, &measurement);
        if (i < 3) {
            if (observed != MESH_BUDGET)
                fprintf(stderr, "Woodbury observation at %zu bits returned %s (%s)\n",
                        caps[i], mesh_status_string(observed), mesh_context_diagnostic(ctx).message);
            assert(observed == MESH_BUDGET && measurement == model);
            assert(mesh_context_usage(ctx).emitted_bytes == emitted);
        } else {
            assert(observed == MESH_OK && measurement != model);
            check_rational_text(ctx, measurement, "9223372036854775805/3");
            mesh_value_release(measurement);
            MeshWoodburyInput malformed = system;
            malformed.dimension = SIZE_MAX;
            MeshValue *unchanged = model;
            assert(mesh_value_import(ctx, "system.woodbury@1", &malformed, sizeof malformed, &unchanged) == MESH_BUDGET);
            malformed = system;
            malformed.x0 = f;
            assert(mesh_value_import(ctx, "system.woodbury@1", &malformed, sizeof malformed, &unchanged) == MESH_GUARANTEE);
            malformed = system;
            malformed.w = u;
            assert(mesh_value_import(ctx, "system.woodbury@1/enclosed-input", &malformed, sizeof malformed,
                                     &unchanged) == MESH_GUARANTEE);
            assert(unchanged == model);
            const uint64_t shifted[] = {1, 2};
            const MeshNumericVectorInput misaligned = {MESH_DOMAIN_Q, 2, shifted, obs};
            MeshValue *bad_vector = NULL;
            assert(mesh_value_import(ctx, "vector.number@1", &misaligned, sizeof misaligned, &bad_vector) == MESH_OK);
            const MeshValue *bad_args[] = {model, bad_vector};
            assert(mesh_call_specialist(ctx, "S28.observe.v1", &observe, bad_args, 2, NULL, &unchanged) == MESH_INVALID);
            assert(unchanged == model);
            mesh_value_release(bad_vector);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(vector);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_wide_ridge_boundaries(void)
{
    const uint32_t one = 1, two = 2, three = 3, limbs[] = {1, 0, 1}, doubled[] = {2, 0, 2};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput u[] = {unit, twice}, v[] = {unit, {.numerator = {-1, 1, &one}}, twice};
    const MeshNumberInput y[] = {{.numerator = {1, 3, limbs}, .denominator = {1, 1, &three}},
                                 {.numerator = {1, 3, doubled}, .denominator = {1, 1, &three}}};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 3, 1, u, v, y, unit};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"}, loss = {.operation_id = "optimization.loss"};
    const size_t caps[] = {926, 927, 1404, 1405};
    for (size_t i = 0; i < sizeof caps / sizeof *caps; ++i) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = caps[i];
        config.budget.work_units = SIZE_MAX;
        MeshContext *ctx = NULL;
        MeshValue *model = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
        const MeshValue *args[] = {model};
        MeshValue *weights = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &solve, args, 1, NULL, &weights) :
            mesh_call_specialist(ctx, "S50.ridge.v1", &solve, args, 1, NULL, &weights);
        if (i == 0) {
            assert(status == MESH_BUDGET && weights == model);
        } else {
            assert(status == MESH_OK && weights != model);
            /* With y=T U/3, the dense normal equations give w=5T V/93.
             * The minimum loss is 5T^2/279. T=2^64+1. */
            const char *expected[] = {"92233720368547758085/93", "-92233720368547758085/93", "184467440737095516170/93"};
            for (size_t j = 0; j < 3; ++j) {
                MeshValue *entry = system_vector_entry(ctx, weights, j, NULL);
                check_rational_text(ctx, entry, expected[j]);
                mesh_value_release(entry);
            }
            const MeshValue *loss_args[] = {model, weights};
            MeshValue *objective = model;
            const MeshApiStatus evaluated = mesh_call_specialist(ctx, "S50.loss.v1", &loss, loss_args, 2, NULL, &objective);
            if (i < 3) {
                assert(evaluated == MESH_BUDGET && objective == model);
            } else {
                assert(evaluated == MESH_OK && objective != model);
                check_rational_text(ctx, objective, "1701411834604692317501340477895936573445/279");
                puts("registration_oracle S50.loss.v1 inputs=4,4 domain=4 case=multilimb-dense-ridge-loss checks=1");
                mesh_value_release(objective);
                MeshRidgeDesignInput malformed = design;
                malformed.columns = SIZE_MAX;
                MeshValue *unchanged = model;
                assert(mesh_value_import(ctx, "linear.design_low_rank@1", &malformed, sizeof malformed,
                                         &unchanged) == MESH_BUDGET);
                const uint64_t shifted[] = {1, 2, 3};
                const MeshNumericVectorInput wrong_label = {MESH_DOMAIN_Q, 3, shifted, v};
                const MeshNumericVectorInput wrong_size = {MESH_DOMAIN_Q, 2, NULL, u};
                const MeshNumericVectorInput invalid[] = {wrong_label, wrong_size};
                for (size_t j = 0; j < sizeof invalid / sizeof *invalid; ++j) {
                    MeshValue *vector = NULL;
                    assert(mesh_value_import(ctx, "vector.number@1", &invalid[j], sizeof invalid[j], &vector) == MESH_OK);
                    const MeshValue *wrong[] = {model, vector};
                    assert(mesh_call_specialist(ctx, "S50.loss.v1", &loss, wrong, 2, NULL, &unchanged) == MESH_INVALID);
                    assert(unchanged == model);
                    mesh_value_release(vector);
                }
            }
            mesh_value_release(weights);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_enclosed_correction_guards(void)
{
    const uint32_t one = 1, almost_53[] = {UINT32_MAX, (UINT32_C(1) << 21) - 1},
                   almost_54[] = {UINT32_MAX, (UINT32_C(1) << 22) - 1},
                   power_53[] = {0, UINT32_C(1) << 21}, power_54[] = {0, UINT32_C(1) << 22};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput corrections[] = {
        {.numerator = {-1, 2, almost_53}, .denominator = {1, 2, power_53}},
        {.numerator = {-1, 2, almost_54}, .denominator = {1, 2, power_54}},
    };
    const MeshNumberInput enclosed_unit = {.interval = {1, 1}};
    const MeshNumericVectorInput observer = {MESH_DOMAIN_INTERVAL, 1, NULL, &enclosed_unit};
    const MeshRequest solve = {.operation_id = "system.solve_updated"}, observe = {.operation_id = "system.observe"};
    MeshContext *ctx = NULL;
    MeshValue *vector = NULL;
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &observer, sizeof observer, &vector) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        const MeshWoodburyInput system = {MESH_DOMAIN_Q, 1, 1, &unit, &unit, &unit, &corrections[i], &unit, &unit, &unit};
        MeshValue *model = NULL;
        assert(mesh_value_import(ctx, "system.woodbury@1/enclosed-input", &system, sizeof system, &model) == MESH_OK);
        const MeshValue *args[] = {model, vector};
        MeshValue *solution = model, *measurement = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus solved = mesh_call_specialist(ctx, "S28.solve.v1", &solve, args, 1, &enclosed, &solution);
        const MeshApiStatus observed = mesh_call_specialist(ctx, "S28.observe.interval.v1", &observe, args, 2,
                                                           &enclosed, &measurement);
        /* The exact pivot is 2^-53 or 2^-54. The latter input enclosure
         * reaches -1, leaving zero in the interval correction pivot. */
        if (i) {
            assert(solved == MESH_GUARANTEE && solution == model);
            assert(observed == MESH_GUARANTEE && measurement == model);
            assert(mesh_call(ctx, &solve, args, 1, &enclosed, &solution) == MESH_GUARANTEE && solution == model);
            assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
        } else {
            assert(solved == MESH_OK && observed == MESH_OK);
            MeshValue *entry = system_vector_entry(ctx, solution, 0, &enclosed);
            const MeshValue *results[] = {entry, measurement};
            for (size_t j = 0; j < 2; ++j) {
                MeshInterval interval;
                assert(mesh_value_get_interval(ctx, results[j], &interval) == MESH_OK);
                assert(interval.lower <= 0x1p53 && interval.upper >= 0x1p53);
                assert(isfinite(interval.lower) && isfinite(interval.upper) && interval.upper - interval.lower < 128);
            }
            mesh_value_release(entry);
            mesh_value_release(measurement);
            mesh_value_release(solution);
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(model);
    }
    mesh_value_release(vector);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_enclosed_ridge_guards(void)
{
    const MeshNumberInput unit = {.interval = {1, 1}}, half = {.interval = {0.5, 0.5}};
    const MeshNumberInput factors[] = {unit, unit};
    const MeshNumericVectorInput fixed_weight = {MESH_DOMAIN_INTERVAL, 1, NULL, &half};
    MeshRidgeDesignInput design = {MESH_DOMAIN_INTERVAL, 1, 1, 2, factors, factors, &unit, {.interval = {0.25, 0.25}}};
    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"}, loss = {.operation_id = "optimization.loss"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *fixed = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &fixed_weight, sizeof fixed_weight, &fixed) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        if (i) design.lambda.interval = (MeshInterval){0x1p-54, 0x1p-53};
        MeshValue *model = NULL;
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
        const MeshValue *args[] = {model};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *weights = model, *objective = model;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S50.ridge.v1", &solve, args, 1, &enclosed, &weights);
        const MeshValue *loss_args[] = {model, i ? fixed : weights};
        MeshInterval interval;
        if (i) {
            /* The reduced matrix is [[2+lambda,2],[2,2+lambda]].
             * Its second pivot cannot be separated from zero at this width. */
            assert(status == MESH_GUARANTEE && weights == model);
            assert(mesh_call(ctx, &solve, args, 1, &enclosed, &weights) == MESH_GUARANTEE && weights == model);
            assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
            assert(mesh_call_specialist(ctx, "S50.loss.interval.v1", &loss, loss_args, 2, &enclosed, &objective) ==
                   MESH_OK);
            assert(mesh_value_get_interval(ctx, objective, &interval) == MESH_OK);
            assert(interval.lower <= 0x1p-56 && interval.upper >= 0x1p-55);
            assert(interval.upper - interval.lower < 0x1p-54);
            puts("registration_oracle S50.loss.interval.v1 inputs=7,7 domain=7 case=dyadic-ridge-loss-corners checks=2");
        } else {
            /* The dense design is [2] and y=[1]. Its minimizer is 8/17. */
            assert(status == MESH_OK);
            MeshValue *entry = system_vector_entry(ctx, weights, 0, &enclosed);
            assert(mesh_value_get_interval(ctx, entry, &interval) == MESH_OK);
            assert(fma(interval.lower, 17, -8) <= 0 && fma(interval.upper, 17, -8) >= 0);
            assert(interval.upper - interval.lower < 1e-9);
            puts("registration_oracle S50.ridge.v1 inputs=7 domain=7 case=enclosed-dense-ridge-minimum checks=1");
            mesh_value_release(entry);
            assert(mesh_call(ctx, &loss, loss_args, 2, &enclosed, &objective) == MESH_OK);
            assert(mesh_value_get_interval(ctx, objective, &interval) == MESH_OK);
            assert(interval.lower <= 1.0 / 17 && interval.upper >= 1.0 / 17 && interval.upper - interval.lower < 1e-9);
            mesh_value_release(weights);
        }
        mesh_value_release(objective);
        design.lambda.interval.lower = 0;
        MeshValue *unchanged = model;
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &unchanged) == MESH_GUARANTEE);
        assert(unchanged == model && mesh_context_usage(ctx).live_bytes == before.live_bytes);
        mesh_value_release(model);
    }
    mesh_value_release(fixed);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *numeric_value(MeshContext *ctx, const char *format, const void *input, size_t size)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, size, &value) == MESH_OK);
    return value;
}

static MeshValue *numeric_call(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                               const MeshValue *const *operands, size_t count, const MeshPolicy *policy)
{
    MeshValue *value = NULL;
    const MeshApiStatus status = implementation
        ? mesh_call_specialist(ctx, implementation, request, operands, count, policy, &value)
        : mesh_call(ctx, request, operands, count, policy, &value);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s), work=%zu\n", implementation ? implementation : request->operation_id,
                mesh_status_string(status),
                mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    assert(status == MESH_OK);
    return value;
}

static void numeric_rejected(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                             const MeshValue *const *operands, size_t count, const MeshPolicy *policy,
                             MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *value = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = implementation
        ? mesh_call_specialist(ctx, implementation, request, operands, count, policy, &value)
        : mesh_call(ctx, request, operands, count, policy, &value);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation ? implementation : request->operation_id,
                mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected && value == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void numeric_bad_import(MeshContext *ctx, const char *format, const void *input, size_t size,
                               MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *value = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_value_import(ctx, format, input, size, &value);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", format, mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && value == sentinel);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
}

static void matrix_number_inputs(MeshDomain domain, const int *integers, size_t count,
                                  uint32_t *magnitude, MeshNumberInput *out)
{
    for (size_t i = 0; i < count; ++i) {
        const int value = integers[i];
        out[i] = (MeshNumberInput){0};
        if (domain == MESH_DOMAIN_INTERVAL) {
            out[i].interval = (MeshInterval){(double)value, (double)value};
        } else if (value) {
            magnitude[i] = (unsigned)(value < 0 ? -value : value);
            out[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, magnitude + i};
        }
    }
}

static void check_system_enclosure(MeshContext *ctx, const MeshValue *result, double low, double high)
{
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, result, &bounds) == MESH_OK);
    assert(isfinite(bounds.lower) && isfinite(bounds.upper) && bounds.lower <= low && bounds.upper >= high);
}

static void check_rank_three_woodbury(void)
{
    enum { DIMENSION = 4, RANK = 3 };
    const int base[] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const int update[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    const int observation_update[] = {-1, 0, 4, 2, -1, 1, 0, -3, 0, -1, 2, 1};
    const int coefficient[] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const int forcing[] = {-4, -5, 12, 2}, observer[] = {-2, 3, -1, 4};
    const int dense_updated[] = {0, 2, 0, -1, 0, 0, -3, 2, 4, 1, 1, 1, 0, 0, 0, 1};
    const int64_t solution[] = {2, -1, 3, 2};
    /* The leading three-by-three block needs row swaps in the first and
     * second elimination columns. Check the proposed answer against A*x=f. */
    int64_t dot = 0;
    for (size_t i = 0; i < DIMENSION; ++i) {
        int64_t check = 0;
        for (size_t j = 0; j < DIMENSION; ++j)
            check += dense_updated[i * DIMENSION + j] * solution[j];
        assert(check == forcing[i]);
        dot += observer[i] * solution[i];
    }
    assert(dot == -2);

    MeshNumberInput a0[16], u[12], v[12], c[9], f[4], z[4];
    uint32_t ma[16], mu[12], mv[12], mc[9], mf[4], mz[4];
    matrix_number_inputs(MESH_DOMAIN_Q, base, 16, ma, a0);
    matrix_number_inputs(MESH_DOMAIN_Q, update, 12, mu, u);
    matrix_number_inputs(MESH_DOMAIN_Q, observation_update, 12, mv, v);
    matrix_number_inputs(MESH_DOMAIN_Q, coefficient, 9, mc, c);
    matrix_number_inputs(MESH_DOMAIN_Q, forcing, 4, mf, f);
    const MeshWoodburyInput model = {MESH_DOMAIN_Q, DIMENSION, RANK, a0, u, v, c, f, u, f};
    const MeshRequest solve = {.operation_id = "system.solve_updated"}, observe = {.operation_id = "system.observe"};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        const char *format = enclosed ? "system.woodbury@1/enclosed-input" : "system.woodbury@1";
        const char *observe_pin = enclosed ? "S28.observe.interval.v1" : "S28.observe.v1";
        matrix_number_inputs(domain, observer, 4, mz, z);
        if (enclosed)
            z[1].interval.upper += 0.5;
        const MeshNumericVectorInput observing = {domain, DIMENSION, NULL, z};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        if (enclosed)
            config.budget.max_coefficient_bits = 64;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *system = numeric_value(ctx, format, &model, sizeof model);
        MeshValue *observe_vector = numeric_value(ctx, "vector.number@1", &observing, sizeof observing);
        const MeshValue *args[] = {system, observe_vector};
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        MeshValue *weights = numeric_call(ctx, "S28.solve.v1", &solve, args, 1, &policy);
        for (size_t i = 0; i < DIMENSION; ++i) {
            MeshValue *entry = system_vector_entry(ctx, weights, i, &policy);
            if (enclosed)
                check_system_enclosure(ctx, entry, (double)solution[i], (double)solution[i]);
            else {
                int64_t got;
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == solution[i]);
            }
            mesh_value_release(entry);
        }
        MeshValue *result = numeric_call(ctx, observe_pin, &observe, args, 2, &policy);
        if (enclosed)
            check_system_enclosure(ctx, result, -2.5, -2.0);
        else
            check_rational_text(ctx, result, "-2");
        printf("registration_oracle %s inputs=%d,%d domain=%d case=dense-woodbury-observation checks=%d\n",
               observe_pin, (int)domain, (int)domain, (int)domain, enclosed ? 2 : 1);
        printf("registration_oracle S28.solve.v1 inputs=%d domain=%d case=dense-woodbury-solution checks=%d\n",
               (int)domain, (int)domain, DIMENSION);
        mesh_value_release(result);
        if (!enclosed) {
            MeshGraph *graph = NULL;
            MeshPlan *plan = NULL;
            MeshNodeId slot, output;
            assert(mesh_graph_create(ctx, &graph) == MESH_OK);
            assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
            assert(mesh_graph_add(graph, &solve, &slot, 1, &output) == MESH_OK);
            assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
            assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
            mesh_graph_release(graph);
            const uint32_t one = 1, two = 2;
            const MeshNumberInput original = v[0];
            v[0] = (MeshNumberInput){.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
            MeshValue *fractional = numeric_value(ctx, format, &model, sizeof model);
            v[0] = original;
            MeshValueInfo whole_info, fractional_info;
            assert(mesh_value_describe(system, &whole_info) == MESH_OK);
            assert(mesh_value_describe(fractional, &fractional_info) == MESH_OK);
            assert(whole_info.stored_bytes == fractional_info.stored_bytes);
            assert(whole_info.coefficient_bits_upper == fractional_info.coefficient_bits_upper);
            const MeshValue *replacement[] = {fractional};
            MeshValue *untouched = weights;
            assert(mesh_plan_run(ctx, plan, replacement, 1, &untouched, 1) == MESH_STALE_PLAN);
            assert(untouched == weights);
            MeshValue *replayed = NULL;
            assert(mesh_plan_run(ctx, plan, args, 1, &replayed, 1) == MESH_OK);
            for (size_t i = 0; i < DIMENSION; ++i) {
                MeshValue *entry = system_vector_entry(ctx, replayed, i, &policy);
                int64_t got;
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == solution[i]);
                mesh_value_release(entry);
            }
            mesh_value_release(replayed);
            mesh_value_release(fractional);
            mesh_plan_release(plan);
        }
        mesh_value_release(weights);
        mesh_value_release(observe_vector);
        mesh_value_release(system);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_rank_three_ridge_plan(void)
{
    enum { ROWS = 4, COLS = 3, RANK = 3 };
    const int left[] = {1, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1};
    const int right[] = {1, 0, 0, 1, 1, 0, -1, 1, 1};
    const int target[] = {-12, 7, 10, 0};
    const int dense[] = {1, 2, 0, 0, 1, 2, 1, 1, 0, 1, 2, 1};
    const int64_t expected[] = {1, -2, 3};
    const int64_t endpoint[] = {392, -735, 1136};
    const int64_t endpoint_denominator = 386;
    const int penalty = 2;
    /* Verify both proposed answers against the dense regularized normal
     * equations. At the second endpoint the first target is -23/2. */
    for (size_t corner = 0; corner < 2; ++corner) {
        const int64_t *weights = corner ? endpoint : expected;
        const int64_t divisor = corner ? endpoint_denominator : 1;
        int64_t loss = 0, gradient[COLS];
        for (size_t j = 0; j < COLS; ++j) {
            gradient[j] = penalty * weights[j];
            loss += penalty * weights[j] * weights[j];
        }
        for (size_t i = 0; i < ROWS; ++i) {
            const int *row = dense + i * COLS;
            int64_t residual = -(int64_t)target[i] * divisor;
            if (corner && !i)
                residual -= divisor / 2;
            for (size_t j = 0; j < COLS; ++j)
                residual += row[j] * weights[j];
            loss += residual * residual;
            for (size_t j = 0; j < COLS; ++j)
                gradient[j] += row[j] * residual;
        }
        for (size_t j = 0; j < COLS; ++j)
            assert(gradient[j] == 0);
        if (corner)
            assert(loss * 772 == INT64_C(177673) * divisor * divisor);
        else
            assert(loss == 239);
    }

    const MeshRequest solve = {.operation_id = "optimization.ridge_solve"}, loss = {.operation_id = "optimization.loss"};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        MeshNumberInput u[ROWS * RANK], v[COLS * RANK], y[ROWS], lambda;
        uint32_t mu[ROWS * RANK], mv[COLS * RANK], my[ROWS], ml;
        matrix_number_inputs(domain, left, ROWS * RANK, mu, u);
        matrix_number_inputs(domain, right, COLS * RANK, mv, v);
        matrix_number_inputs(domain, target, ROWS, my, y);
        matrix_number_inputs(domain, &penalty, 1, &ml, &lambda);
        if (enclosed)
            y[0].interval.upper = -11.5;
        const MeshRidgeDesignInput input = {domain, ROWS, COLS, RANK, u, v, y, lambda};
        MeshConfig config = mesh_config_default();
        config.budget.work_units = SIZE_MAX;
        if (enclosed)
            config.budget.max_coefficient_bits = 64;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *model = numeric_value(ctx, "linear.design_low_rank@1", &input, sizeof input);
        MeshGraph *graph = NULL;
        MeshNodeId slot, outputs[2];
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        assert(mesh_graph_create(ctx, &graph) == MESH_OK);
        assert(mesh_graph_input(graph, 0, &slot) == MESH_OK);
        assert(mesh_graph_add(graph, &solve, &slot, 1, &outputs[0]) == MESH_OK);
        const MeshNodeId loss_args[] = {slot, outputs[0]};
        assert(mesh_graph_add(graph, &loss, loss_args, 2, &outputs[1]) == MESH_OK);
        assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
        const MeshValue *args[] = {model};
        MeshPlan *plan = NULL;
        assert(mesh_plan_compile(ctx, graph, args, 1, &policy, &plan) == MESH_OK);
        mesh_graph_release(graph);
        MeshValue *results[2] = {0};
        assert(mesh_plan_run(ctx, plan, args, 1, results, 2) == MESH_OK);
        for (size_t j = 0; j < COLS; ++j) {
            MeshValue *entry = system_vector_entry(ctx, results[0], j, &policy);
            if (enclosed) {
                const double a = (double)expected[j], b = (double)endpoint[j] / endpoint_denominator;
                check_system_enclosure(ctx, entry, a < b ? a : b, a > b ? a : b);
            } else {
                int64_t got;
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == expected[j]);
            }
            mesh_value_release(entry);
        }
        if (enclosed)
            check_system_enclosure(ctx, results[1], 177673.0 / 772, 239);
        else
            check_rational_text(ctx, results[1], "239");
        mesh_value_release(results[1]);
        mesh_value_release(results[0]);
        mesh_plan_release(plan);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void exact_interpolation_oracle(void)
{
    const uint32_t one = 1, two = 2, three = 3, six = 6, seven = 7, twenty_three = 23, twenty_four = 24;
    const MeshNumberInput zero = {0};
    MeshNumberInput nodes[] = {
        {.numerator = {1, 1, &two}},
        {.numerator = {-1, 1, &one}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
    };
    const MeshNumberInput values[] = {
        {.numerator = {1, 1, &seven}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &twenty_three}, .denominator = {1, 1, &six}},
        {.numerator = {-1, 1, &seven}, .denominator = {1, 1, &twenty_four}},
    };
    const MeshNumberInput newton_coefficients[] = {
        values[0],
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
    };
    uint64_t labels[] = {81, 4, 19};
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 3, labels, nodes}, vy = {MESH_DOMAIN_Q, 3, labels, values};
    const MeshNewtonPolynomialInput exact = {MESH_DOMAIN_Q, 3, nodes, newton_coefficients};
    const MeshRequest make = {.operation_id = "polynomial.interpolate"};
    const MeshRequest convert = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *x = numeric_value(ctx, "vector.number@1", &nx, sizeof nx);
    MeshValue *y = numeric_value(ctx, "vector.number@1", &vy, sizeof vy);
    MeshValue *direct = numeric_value(ctx, "polynomial.newton@1", &exact, sizeof exact);
    const MeshValue *data[] = {x, y};
    MeshValue *interpolated = numeric_call(ctx, "S40.interpolate.v1", &make, data, 2, NULL);
    const MeshValue *newton_args[] = {interpolated};
    MeshValue *monomial = numeric_call(ctx, "S40.monomial.v1", &convert, newton_args, 1, NULL);
    mesh_value_release(x);
    mesh_value_release(y);
    nodes[0] = zero;
    labels[0] = 99;

    const MeshNumberInput query[] = {
        {.numerator = {-1, 1, &two}},
        {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &three}},
    };
    const char *expected[] = {"31/3", "17/24", "47/6"};
    const MeshValue *models[] = {direct, interpolated, monomial};
    for (size_t i = 0; i < sizeof query / sizeof query[0]; ++i) {
        MeshValue *point = numeric_value(ctx, "scalar.rational@1", &query[i], sizeof query[i]);
        for (size_t j = 0; j < sizeof models / sizeof models[0]; ++j) {
            const MeshValue *args[] = {models[j], point};
            const char *implementation = j == 2 ? "S25.poly.evaluate.v1" : "S40.evaluate.v1";
            MeshValue *result = numeric_call(ctx, implementation, &evaluate, args, 2, NULL);
            /* The source points lie on 1/3 - 2x + 3x²/2. */
            check_rational_text(ctx, result, expected[i]);
            mesh_value_release(result);
        }
        mesh_value_release(point);
    }
    mesh_value_release(direct);
    mesh_value_release(interpolated);
    MeshValue *at_zero = numeric_value(ctx, "scalar.rational@1", &zero, sizeof zero);
    const char *derivatives[] = {"1/3", "-2", "3"};
    for (size_t i = 0; i < sizeof derivatives / sizeof derivatives[0]; ++i) {
        const MeshValue *args[] = {monomial, at_zero};
        MeshValue *value = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, args, 2, NULL);
        check_rational_text(ctx, value, derivatives[i]);
        mesh_value_release(value);
        MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &partial, args, 1, NULL);
        mesh_value_release(monomial);
        monomial = next;
    }
    puts("registration_oracle S40.interpolate.v1 inputs=4,4 domain=4 case=exact-interpolation-polynomial checks=3");
    puts("registration_oracle S40.evaluate.v1 inputs=4,4 domain=4 case=exact-newton-point-values checks=6");
    puts("registration_oracle S40.monomial.v1 inputs=4 domain=4 case=exact-monomial-values-and-derivatives checks=6");
    mesh_value_release(at_zero);
    mesh_value_release(monomial);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void interval_interpolation_oracle(void)
{
    const MeshInterval node_ranges[] = {{1.75, 2}, {-1.25, -1}, {0.25, 0.5}};
    const MeshInterval value_ranges[] = {{2, 2.5}, {3.5, 4}, {-0.5, -0.25}};
    const MeshInterval eval_point = {1.5, 1.5}, eval_zero = {0, 0};
    MeshNumberInput nodes[3] = {0}, values[3] = {0};
    for (size_t i = 0; i < 3; ++i) {
        nodes[i].interval = node_ranges[i];
        values[i].interval = value_ranges[i];
    }
    const MeshNumericVectorInput nx = {MESH_DOMAIN_INTERVAL, 3, NULL, nodes},
                                 vy = {MESH_DOMAIN_INTERVAL, 3, NULL, values};
    const MeshRequest make = {.operation_id = "polynomial.interpolate"};
    const MeshRequest convert = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest partial = {.operation_id = "calculus.partial"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *x = numeric_value(ctx, "vector.number@1", &nx, sizeof nx);
    MeshValue *y = numeric_value(ctx, "vector.number@1", &vy, sizeof vy);
    const MeshValue *inputs[] = {x, y};
    MeshValue *interpolated = numeric_call(ctx, "S40.interpolate.v1", &make, inputs, 2, &enclosed);
    MeshValue *point = numeric_value(ctx, "scalar.interval@1", &eval_point, sizeof eval_point);
    const MeshValue *args[] = {interpolated, point};
    MeshValue *value = numeric_call(ctx, "S40.evaluate.interval.v1", &evaluate, args, 2, &enclosed);
    MeshInterval at_point, coefficient_enclosures[3];
    assert(mesh_value_get_interval(ctx, value, &at_point) == MESH_OK);
    mesh_value_release(value);
    MeshValue *p = numeric_call(ctx, "S40.monomial.v1", &convert, args, 1, &enclosed);
    numeric_rejected(ctx, "S40.evaluate.interval.v1", &evaluate, args, 2, NULL, interpolated, MESH_GUARANTEE);
    mesh_value_release(point);
    mesh_value_release(interpolated);
    point = numeric_value(ctx, "scalar.interval@1", &eval_zero, sizeof eval_zero);
    for (size_t i = 0; i < 3; ++i) {
        const MeshValue *current[] = {p, point};
        value = numeric_call(ctx, "S25.poly.evaluate.interval.v1", &evaluate, current, 2, &enclosed);
        assert(mesh_value_get_interval(ctx, value, &coefficient_enclosures[i]) == MESH_OK);
        mesh_value_release(value);
        MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &partial, current, 1, &enclosed);
        mesh_value_release(p);
        p = next;
    }
    for (unsigned corner = 0; corner < 64; ++corner) {
        int64_t xs[3], ys[3], denominator[3], numerator[4] = {0};
        for (size_t i = 0; i < 3; ++i) {
            const double x = (corner & (1u << i)) ? node_ranges[i].upper : node_ranges[i].lower;
            const double y = (corner & (1u << (i + 3))) ? value_ranges[i].upper : value_ranges[i].lower;
            xs[i] = (int64_t)(4 * x);
            ys[i] = (int64_t)(4 * y);
        }
        /* The source corners are integers in quarter units. Form an exact
         * Lagrange sum for the point and the three derivatives at zero. */
        int64_t common = 1;
        for (size_t i = 0; i < 3; ++i) {
            const size_t j = (i + 1) % 3, k = (i + 2) % 3;
            denominator[i] = (xs[i] - xs[j]) * (xs[i] - xs[k]);
            common *= denominator[i];
        }
        if (common < 0) common = -common;
        for (size_t i = 0; i < 3; ++i) {
            const size_t j = (i + 1) % 3, k = (i + 2) % 3;
            const int64_t factor = ys[i] * (common / denominator[i]);
            numerator[0] += factor * (6 - xs[j]) * (6 - xs[k]);
            numerator[1] += factor * xs[j] * xs[k];
            numerator[2] -= 4 * factor * (xs[j] + xs[k]);
            numerator[3] += 32 * factor;
        }
        const MeshInterval enclosures[] = {at_point, coefficient_enclosures[0],
                                           coefficient_enclosures[1], coefficient_enclosures[2]};
        for (size_t i = 0; i < 4; ++i) {
            /* Each integer fits exactly in binary64. The quotient's
             * neighboring floats bracket the rational value. */
            const double rounded = (double)numerator[i] / (double)(4 * common);
            assert(enclosures[i].lower <= nextafter(rounded, -INFINITY));
            assert(enclosures[i].upper >= nextafter(rounded, INFINITY));
        }
    }
    puts("registration_oracle S40.interpolate.v1 inputs=7,7 domain=7 case=exact-rational-corner-interpolation checks=256");
    puts("registration_oracle S40.evaluate.interval.v1 inputs=7,7 domain=7 case=exact-rational-corner-point checks=64");
    puts("registration_oracle S40.monomial.v1 inputs=7 domain=7 case=exact-rational-corner-derivatives checks=192");
    mesh_value_release(p);
    mesh_value_release(point);
    mesh_value_release(y);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static const uint32_t ntt_prime = 998244353;

static uint32_t test_mod_pow(uint32_t base, uint32_t exponent)
{
    if (!exponent)
        return 1;
    const uint64_t half = test_mod_pow(base, exponent / 2);
    const uint64_t square = half * half % ntt_prime;
    return (uint32_t)((exponent & 1) ? square * base % ntt_prime : square);
}

static void direct_transform(const uint32_t *coefficients, uint32_t *answer, size_t n, bool inverse)
{
    uint32_t powers[32] = {1};
    assert(n <= sizeof powers / sizeof powers[0]);
    const uint32_t root = test_mod_pow(3, (ntt_prime - 1) / (uint32_t)n);
    assert(test_mod_pow(root, (uint32_t)n) == 1);
    assert(n == 1 || test_mod_pow(root, (uint32_t)n / 2) == ntt_prime - 1);
    for (size_t i = 1; i < n; ++i)
        powers[i] = (uint32_t)((uint64_t)powers[i - 1] * root % ntt_prime);
    const uint32_t scale = inverse ? test_mod_pow((uint32_t)n, ntt_prime - 2) : 1;
    for (size_t k = 0; k < n; ++k) {
        uint64_t total = 0;
        for (size_t j = 0; j < n; ++j) {
            size_t index = k * j % n;
            if (inverse && index)
                index = n - index;
            total = (total + (uint64_t)coefficients[j] * powers[index]) % ntt_prime;
        }
        answer[k] = (uint32_t)(total * scale % ntt_prime);
    }
}

static void spectral_oracle_and_guards(void)
{
    /* Trial division checks the field prime independently of the radix-2 kernel. */
    assert((ntt_prime - 1) == (UINT32_C(1) << 23) * 7 * 17);
    for (uint32_t factor = 2; factor <= ntt_prime / factor; ++factor)
        assert(ntt_prime % factor);
    const uint32_t factors[] = {2, 7, 17};
    for (size_t i = 0; i < sizeof factors / sizeof factors[0]; ++i)
        assert(test_mod_pow(3, (ntt_prime - 1) / factors[i]) != 1);

    const MeshRequest transform = {.operation_id = "spectral.ntt"};
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest untransform = {"spectral.ntt", &inverse, 1};
    const MeshRequest convolution = {.operation_id = "signal.convolve"};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    for (size_t n = 1; n <= 32; n *= 2) {
        uint32_t input[32], original[32], forward[32], backward[32];
        for (size_t i = 0; i < n; ++i)
            input[i] = (uint32_t)((ntt_prime - 1 - i * i * 723) % ntt_prime);
        memcpy(original, input, n * sizeof *input);
        MeshValue *source = signal(ctx, input, n);
        input[0] = 0;
        direct_transform(original, forward, n, false);
        direct_transform(original, backward, n, true);
        const MeshValue *args[] = {source};
        MeshValue *t = numeric_call(ctx, "S41.ntt.v1", &transform, args, 1, NULL);
        MeshValue *u = numeric_call(ctx, "S41.ntt.v1", &untransform, args, 1, NULL);
        check(ctx, source, original, n);
        mesh_value_release(source);
        check(ctx, t, forward, n);
        check(ctx, u, backward, n);
        mesh_value_release(u);
        mesh_value_release(t);
    }

    const size_t left_sizes[] = {8, 5, 0}, right_sizes[] = {8, 13, 7};
    for (size_t c = 0; c < sizeof left_sizes / sizeof left_sizes[0]; ++c) {
        const size_t n = left_sizes[c], m = right_sizes[c];
        uint32_t a[8], b[13], product[20] = {0};
        for (size_t i = 0; i < n; ++i)
            a[i] = ntt_prime - 1 - (uint32_t)(17 * i);
        for (size_t j = 0; j < m; ++j)
            b[j] = ntt_prime - 1 - (uint32_t)(j * j);
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < m; ++j)
                product[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + product[i + j]) % ntt_prime);
        MeshValue *left = signal(ctx, n ? a : NULL, n), *right = signal(ctx, b, m);
        const MeshValue *args[] = {left, right};
        MeshValue *output = numeric_call(ctx, "S41.convolve.v1", &convolution, args, 2, NULL);
        mesh_value_release(right);
        mesh_value_release(left);
        check(ctx, output, product, n ? n + m - 1 : 0);
        mesh_value_release(output);
    }
    puts("registration_oracle S41.ntt.v1 inputs=5 domain=5 case=direct-forward-and-inverse-dft checks=126");
    puts("registration_oracle S41.convolve.v1 inputs=5,5 domain=5 case=schoolbook-convolution checks=32");
    const uint32_t coefficients[] = {1, 0, 2}, outside[] = {998244353};
    MeshValue *odd = signal(ctx, coefficients, 3), *empty = signal(ctx, NULL, 0);
    const MeshValue *only[] = {odd};
    numeric_rejected(ctx, "S41.ntt.v1", &transform, only, 1, NULL, odd, MESH_INVALID);
    only[0] = empty;
    numeric_rejected(ctx, "S41.ntt.v1", &transform, only, 1, NULL, empty, MESH_INVALID);
    MeshValue *even = signal(ctx, coefficients, 2);
    only[0] = even;
    const MeshAttr unsupported[] = {
        {.key = "modulus", .kind = MESH_ATTR_U64, .as.u64 = 17},
        {.key = "root", .kind = MESH_ATTR_U64, .as.u64 = 1},
        {.key = "inverse", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    for (size_t i = 0; i < sizeof unsupported / sizeof unsupported[0]; ++i) {
        const MeshRequest query = {"spectral.ntt", &unsupported[i], 1};
        numeric_rejected(ctx, "S41.ntt.v1", &query, only, 1, NULL, even, MESH_INVALID);
    }
    const MeshModularSignalInput out_of_field = {1, outside}, missing = {1, NULL},
                                 impossible = {SIZE_MAX / sizeof(uint32_t) + 1, coefficients};
    numeric_bad_import(ctx, "signal.modular@1", &out_of_field, sizeof out_of_field, even, MESH_INVALID);
    numeric_bad_import(ctx, "signal.modular@1", &missing, sizeof missing, even, MESH_INVALID);
    numeric_bad_import(ctx, "signal.modular@1", &impossible, sizeof impossible, even, MESH_BUDGET);
    numeric_bad_import(ctx, "signal.modular@17", &out_of_field, sizeof out_of_field, even, MESH_UNSUPPORTED);
    MeshContext *external = NULL;
    assert(mesh_context_create(NULL, &external) == MESH_OK);
    MeshValue *foreign = signal(external, coefficients, 2);
    const MeshValue *mixed[] = {even, foreign};
    numeric_rejected(ctx, "S41.convolve.v1", &convolution, mixed, 2, NULL, even, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(external) == MESH_OK);
    mesh_value_release(even);
    mesh_value_release(empty);
    mesh_value_release(odd);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void spectral_size_limits(void)
{
    const size_t max_length = (size_t)1 << 23;
    uint32_t *samples = calloc(max_length + 1, sizeof *samples);
    assert(samples != NULL);
    MeshContext *ctx = NULL;
    MeshConfig config = mesh_config_default();
    /* Permit two complete input validations and copies without admitting
     * the maximal transform. */
    config.budget.work_units = (size_t)1 << 28;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *long_signal = signal(ctx, samples, max_length + 1);
    const MeshRequest transform = {.operation_id = "spectral.ntt"};
    const MeshRequest convolution = {.operation_id = "signal.convolve"};
    const MeshValue *args[] = {long_signal};
    numeric_rejected(ctx, "S41.ntt.v1", &transform, args, 1, NULL, long_signal, MESH_INVALID);
    mesh_value_release(long_signal);
    samples[0] = 2;
    samples[1] = ntt_prime - 1;
    samples[max_length / 2] = 3;
    long_signal = signal(ctx, samples, max_length);
    args[0] = long_signal;
    numeric_rejected(ctx, "S41.ntt.v1", &transform, args, 1, NULL, long_signal, MESH_BUDGET);
    const uint32_t pair[] = {1, 2};
    MeshValue *short_signal = signal(ctx, pair, 2);
    const MeshValue *too_long[] = {long_signal, short_signal};
    numeric_rejected(ctx, "S41.convolve.v1", &convolution, too_long, 2, NULL, long_signal, MESH_NO_ROUTE);
    mesh_value_release(short_signal);
    mesh_value_release(long_signal);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = max_length * sizeof *samples;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    long_signal = signal(ctx, samples, max_length);
    assert(mesh_context_usage(ctx).charged_work >= 14 * max_length);
    free(samples);
    args[0] = long_signal;
    size_t before = mesh_context_usage(ctx).charged_work;
    MeshValue *spectrum = numeric_call(ctx, "S41.ntt.v1", &transform, args, 1, NULL);
    /* Two modular products, two comparisons and two arithmetic updates
     * per butterfly, plus the input copy and initialized output buffer. */
    const size_t forward_minimum = max_length * (4 * 23 + 2 * sizeof(uint32_t));
    assert(mesh_context_usage(ctx).charged_work - before >= forward_minimum);
    mesh_value_release(long_signal);
    MeshBlob values = {0};
    assert(mesh_value_export(ctx, spectrum, "array/u32", NULL, 0, &values) == MESH_OK);
    assert(values.size == max_length * sizeof(uint32_t));
    const uint32_t *coefficients = values.data;
    const uint32_t root = test_mod_pow(3, (ntt_prime - 1) / (uint32_t)max_length);
    uint32_t power = 1;
    for (size_t k = 0; k < max_length; ++k) {
        /* The three impulses give 2 - root^k + 3(-1)^k. */
        const uint32_t base = k & 1 ? ntt_prime - 1 : 5;
        assert(coefficients[k] == (base + ntt_prime - power) % ntt_prime);
        power = (uint32_t)((uint64_t)power * root % ntt_prime);
    }
    /* On 32-bit size_t the two individually representable transforms can
     * exceed one context's cumulative work allowance. */
    MeshContext *inverse_ctx = NULL;
    assert(mesh_context_create(&config, &inverse_ctx) == MESH_OK);
    MeshValue *inverse_input = signal(inverse_ctx, coefficients, max_length);
    mesh_blob_release(ctx, &values);
    mesh_value_release(spectrum);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    ctx = inverse_ctx;
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest untransform = {"spectral.ntt", &inverse, 1};
    args[0] = inverse_input;
    before = mesh_context_usage(ctx).charged_work;
    MeshValue *recovered = numeric_call(ctx, "S41.ntt.v1", &untransform, args, 1, NULL);
    assert(mesh_context_usage(ctx).charged_work - before >= forward_minimum + 2 * max_length);
    mesh_value_release(inverse_input);
    assert(mesh_value_export(ctx, recovered, "array/u32", NULL, 0, &values) == MESH_OK);
    assert(values.size == max_length * sizeof(uint32_t));
    coefficients = values.data;
    for (size_t j = 0; j < max_length; ++j) {
        const uint32_t expected = j == 0 ? 2 : j == 1 ? ntt_prime - 1 : j == max_length / 2 ? 3 : 0;
        assert(coefficients[j] == expected);
    }
    printf("registration_oracle S41.ntt.v1 inputs=5 domain=5 case=maximum-transform-length checks=%zu\n",
           2 * max_length);
    assert(mesh_context_usage(ctx).emitted_bytes == config.budget.output_bytes);
    mesh_blob_release(ctx, &values);
    mesh_value_release(recovered);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void spectral_work_caps(void)
{
    uint32_t a[16], b[5];
    for (size_t j = 0; j < 16; ++j)
        a[j] = ntt_prime - 1 - (uint32_t)(j * j);
    for (size_t j = 0; j < 5; ++j)
        b[j] = ntt_prime - 1 - (uint32_t)(31 * j);
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest queries[] = {{.operation_id = "spectral.ntt"}, {"spectral.ntt", &inverse, 1},
                                   {.operation_id = "signal.convolve"}, {.operation_id = "signal.convolve"}};
    for (size_t k = 0; k < sizeof queries / sizeof queries[0]; ++k) {
        const size_t n = 16, m = k < 2 ? 0 : k + 2;
        const size_t count = m ? 2 : 1, length = m ? n + m - 1 : n;
        uint32_t expected[20] = {0};
        if (m) {
            for (size_t i = 0; i < n; ++i)
                for (size_t j = 0; j < m; ++j)
                    expected[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + expected[i + j]) % ntt_prime);
        } else {
            direct_transform(a, expected, n, k == 1);
        }
        for (unsigned routed = 0; routed < 2; ++routed) {
            const char *pin = routed ? NULL : m ? "S41.convolve.v1" : "S41.ntt.v1";
            size_t work = 0;
            for (unsigned trial = 0; trial < 3; ++trial) {
                MeshConfig config = mesh_config_default();
                config.budget.work_units = trial == 0 ? SIZE_MAX : work - (trial == 2);
                MeshContext *ctx = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *first = signal(ctx, a, n), *second = m ? signal(ctx, b, m) : NULL;
                const MeshValue *inputs[] = {first, second};
                if (trial == 2) {
                    numeric_rejected(ctx, pin, &queries[k], inputs, count, NULL, first, MESH_BUDGET);
                } else {
                    MeshValue *result = numeric_call(ctx, pin, &queries[k], inputs, count, NULL);
                    const size_t charged = mesh_context_usage(ctx).charged_work;
                    if (trial == 0) {
                        assert(charged > 0);
                        work = charged;
                        check(ctx, result, expected, length);
                    } else {
                        assert(charged == work);
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(second);
                mesh_value_release(first);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }
    }
}

static void interpolation_shape_guards(void)
{
    const uint64_t labels[] = {11, 8}, wrong_order[] = {8, 11};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, next = {.numerator = {1, 1, &two}};
    const MeshNumberInput nodes[] = {zero, next}, values[] = {unit, next}, repeated[] = {zero, zero};
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 2, labels, nodes}, y = {MESH_DOMAIN_Q, 2, labels, values};
    const MeshNumericVectorInput reversed = {MESH_DOMAIN_Q, 2, wrong_order, values};
    const MeshNumericVectorInput short_y = {MESH_DOMAIN_Q, 1, labels, values};
    const MeshNumericVectorInput duplicate = {MESH_DOMAIN_Q, 2, labels, repeated};
    const MeshNumericVectorInput empty = {MESH_DOMAIN_Q, 0, NULL, NULL};
    const MeshNumericVectorInput integer = {MESH_DOMAIN_Z, 2, labels, nodes};
    const MeshNumberInput touching[] = {{.interval = {0, 1}}, {.interval = {1, 2}}};
    const MeshNumberInput enclosed_values[] = {{.interval = {1, 2}}, {.interval = {2, 3}}};
    const MeshNumericVectorInput ix = {MESH_DOMAIN_INTERVAL, 2, labels, touching},
                                 iy = {MESH_DOMAIN_INTERVAL, 2, labels, enclosed_values};
    const MeshRequest make = {.operation_id = "polynomial.interpolate"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *source = numeric_value(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *target = numeric_value(ctx, "vector.number@1", &y, sizeof y);
    const MeshNumericVectorInput bad_shapes[] = {reversed, short_y, duplicate, empty, integer};
    for (size_t i = 0; i < sizeof bad_shapes / sizeof bad_shapes[0]; ++i) {
        MeshValue *other = numeric_value(ctx, "vector.number@1", &bad_shapes[i], sizeof bad_shapes[i]);
        const MeshValue *args[] = {i == 2 || i == 3 ? other : source, i == 2 || i == 3 ? target : other};
        numeric_rejected(ctx, "S40.interpolate.v1", &make, args, 2, NULL, source, MESH_INVALID);
        mesh_value_release(other);
    }
    MeshValue *a = numeric_value(ctx, "vector.number@1", &ix, sizeof ix);
    MeshValue *b = numeric_value(ctx, "vector.number@1", &iy, sizeof iy);
    const MeshValue *uncertain[] = {a, b};
    numeric_rejected(ctx, "S40.interpolate.v1", &make, uncertain, 2, &policy, source, MESH_GUARANTEE);
    const MeshNewtonPolynomialInput invalid = {MESH_DOMAIN_Q, 2, repeated, values};
    const MeshNewtonPolynomialInput overlap = {MESH_DOMAIN_INTERVAL, 2, touching, enclosed_values};
    const MeshNewtonPolynomialInput impossible = {MESH_DOMAIN_Q, SIZE_MAX, nodes, values};
    const MeshNewtonPolynomialInput wrong_domain = {MESH_DOMAIN_MODULAR, 2, nodes, values};
    numeric_bad_import(ctx, "polynomial.newton@1", &invalid, sizeof invalid, source, MESH_INVALID);
    numeric_bad_import(ctx, "polynomial.newton@1", &overlap, sizeof overlap, source, MESH_GUARANTEE);
    numeric_bad_import(ctx, "polynomial.newton@1", &impossible, sizeof impossible, source, MESH_BUDGET);
    numeric_bad_import(ctx, "polynomial.newton@1", &wrong_domain, sizeof wrong_domain, source, MESH_UNSUPPORTED);
    MeshContext *other_ctx = NULL;
    assert(mesh_context_create(NULL, &other_ctx) == MESH_OK);
    MeshValue *foreign = numeric_value(other_ctx, "vector.number@1", &y, sizeof y);
    const MeshValue *both[] = {source, foreign};
    numeric_rejected(ctx, "S40.interpolate.v1", &make, both, 2, NULL, source, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other_ctx) == MESH_OK);

    const MeshNumberInput separated[] = {{.interval = {0.125, 0.125}}, {.interval = {2.25, 2.25}}};
    const MeshNewtonPolynomialInput supported = {MESH_DOMAIN_INTERVAL, 2, separated, enclosed_values};
    MeshValue *enclosed_model = numeric_value(ctx, "polynomial.newton@1", &supported, sizeof supported);
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshInterval point_value = {1, 1};
    MeshValue *point = numeric_value(ctx, "scalar.interval@1", &point_value, sizeof point_value);
    const MeshValue *valid[] = {enclosed_model, point};
    const int normal_rounding = fegetround();
    if (normal_rounding != -1 && fesetround(FE_UPWARD) == 0) {
        MeshValue *sentinel = enclosed_model;
        const MeshApiStatus status =
            mesh_call_specialist(ctx, "S40.evaluate.interval.v1", &evaluate, valid, 2, &policy, &sentinel);
        assert(fesetround(normal_rounding) == 0);
        assert((status == MESH_GUARANTEE || status == MESH_NO_ROUTE) && sentinel == enclosed_model);
    }
    mesh_value_release(point);
    mesh_value_release(enclosed_model);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(target);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void interpolation_adjacent_caps(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, second = {.numerator = {1, 1, &two}},
                          end = {.numerator = {1, 1, &three}};
    const MeshNumberInput nodes[] = {zero, second}, values[] = {unit, end}, coeffs[] = {unit, unit};
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 2, NULL, nodes}, vy = {MESH_DOMAIN_Q, 2, NULL, values};
    const MeshNewtonPolynomialInput model = {MESH_DOMAIN_Q, 2, nodes, coeffs};
    const MeshRequest request[] = {
        {.operation_id = "polynomial.interpolate"},
        {.operation_id = "polynomial.evaluate"},
        {.operation_id = "polynomial.to_monomial"},
    };
    const char *implementation[] = {"S40.interpolate.v1", "S40.evaluate.v1", "S40.monomial.v1"};
    const size_t threshold[] = {11, 10, 8};
    for (size_t i = 0; i < sizeof request / sizeof request[0]; ++i) {
        for (size_t cap = threshold[i] - 1; cap <= threshold[i]; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *a = i == 0 ? numeric_value(ctx, "vector.number@1", &nx, sizeof nx)
                                  : numeric_value(ctx, "polynomial.newton@1", &model, sizeof model);
            MeshValue *b = i == 0 ? numeric_value(ctx, "vector.number@1", &vy, sizeof vy)
                                  : numeric_value(ctx, "scalar.rational@1", &second, sizeof second);
            const MeshValue *args[] = {a, b};
            const size_t count = i == 2 ? 1 : 2;
            if (cap < threshold[i]) {
                numeric_rejected(ctx, implementation[i], &request[i], args, count, NULL, a, MESH_BUDGET);
            } else {
                MeshValue *out = numeric_call(ctx, implementation[i], &request[i], args, count, NULL);
                if (i == 1)
                    check_rational_text(ctx, out, "3");
                else {
                    MeshValueInfo info;
                    assert(mesh_value_describe(out, &info) == MESH_OK && info.terms_upper == 2);
                }
                mesh_value_release(out);
            }
            mesh_value_release(b);
            mesh_value_release(a);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void spectral_output_caps(void)
{
    const MeshRequest requests[] = {{.operation_id = "spectral.ntt"}, {.operation_id = "signal.convolve"}};
    const char *ids[] = {"S41.ntt.v1", "S41.convolve.v1"};
    const uint32_t values[] = {1, 2, 3, 4};
    for (size_t i = 0; i < 2; ++i) {
        const size_t output_count = i ? 3 : 4;
        const size_t bytes = output_count * sizeof(uint32_t);
        for (size_t cap = bytes - 1; cap <= bytes; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = cap;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *a = signal(ctx, values, i ? 2 : 4);
            const MeshValue *args[] = {a, a};
            MeshValue *result = numeric_call(ctx, ids[i], &requests[i], args, i + 1, NULL);
            MeshBlob blob = {0};
            const size_t previous = mesh_context_usage(ctx).emitted_bytes;
            MeshApiStatus status = mesh_value_export(ctx, result, "array/u32", NULL, 0, &blob);
            if (cap < bytes)
                assert(status == MESH_BUDGET && !blob.data && !blob.size && mesh_context_usage(ctx).emitted_bytes == previous);
            else {
                assert(status == MESH_OK && blob.size == bytes && mesh_context_usage(ctx).emitted_bytes - previous == bytes);
                mesh_blob_release(ctx, &blob);
            }
            mesh_value_release(result);
            mesh_value_release(a);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void convolution_padding_and_output_caps(void)
{
    enum { HALF = 128 };
    const MeshRequest convolve = {.operation_id = "signal.convolve"};
    for (size_t right_length = HALF; right_length <= HALF + 1; ++right_length) {
        uint32_t a[HALF + 1], b[HALF + 1], expected[2 * HALF + 1] = {0};
        for (size_t i = 0; i <= HALF; ++i) {
            a[i] = ntt_prime - 1 - (uint32_t)(i * i + 7 * i);
            b[i] = i % 5 == 3 && i != HALF ? 0 : ntt_prime - 1 - (uint32_t)(2 * i * i + 5);
        }
        for (size_t i = 0; i <= HALF; ++i)
            for (size_t j = 0; j < right_length; ++j)
                expected[i + j] = (uint32_t)(((uint64_t)a[i] * b[j] + expected[i + j]) % ntt_prime);
        const size_t length = HALF + right_length, bytes = length * sizeof(uint32_t);
        assert(expected[length - 1] != 0);
        for (unsigned routed = 0; routed < 2; ++routed)
            for (size_t cap = bytes - 1; cap <= bytes; ++cap) {
                MeshContext *ctx = NULL;
                MeshConfig config = mesh_config_default();
                config.budget.output_bytes = cap;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *left = signal(ctx, a, HALF + 1), *right = signal(ctx, b, right_length);
                const MeshValue *args[] = {left, right};
                MeshValue *result = numeric_call(ctx, routed ? NULL : "S41.convolve.v1", &convolve, args, 2, NULL);
                mesh_value_release(right);
                mesh_value_release(left);
                MeshValueInfo info;
                assert(mesh_value_describe(result, &info) == MESH_OK && info.stored_bytes == bytes);
                assert(!strcmp(info.format_id, "signal.modular@1") && info.domain == MESH_DOMAIN_MODULAR &&
                       info.guarantee == MESH_PRECISION_EXACT);
                const MeshAccounting before = mesh_context_usage(ctx);
                assert(before.emitted_bytes == 0);
                if (cap == bytes) {
                    check(ctx, result, expected, length);
                    assert(mesh_context_usage(ctx).emitted_bytes == bytes);
                } else {
                    MeshBlob unchanged = {0};
                    assert(mesh_value_export(ctx, result, "array/u32", NULL, 0, &unchanged) == MESH_BUDGET);
                    assert(!unchanged.data && !unchanged.size && !unchanged._owned);
                    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
                }
                assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
                mesh_value_release(result);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
    }
}

static void convolution_maximum_degree(void)
{
    /* Three fully budgeted transforms at 2^23 require more work than a
     * 32-bit size_t can represent. Verify the previous padding boundary
     * there, including the refusal when crossed, and the full limit on
     * wider platforms. */
    const size_t stages = SIZE_MAX <= UINT32_MAX ? 22 : 23;
    const size_t limit = (size_t)1 << stages;
    const size_t left_length = limit - 2, positions[] = {0, 1, limit / 2, left_length - 1};
    const uint32_t impulses[] = {ntt_prime - 1, ntt_prime - 7, ntt_prime - 11, ntt_prime - 17};
    const uint32_t short_values[] = {ntt_prime - 3, 5, ntt_prime - 1};
    uint32_t *samples = calloc(left_length + 1, sizeof *samples);
    assert(samples);
    for (size_t i = 0; i < sizeof positions / sizeof *positions; ++i) samples[positions[i]] = impulses[i];
    samples[left_length] = ntt_prime - 2;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.output_bytes = limit * sizeof(uint32_t);
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *left = signal(ctx, samples, left_length), *right = signal(ctx, short_values, 3),
              *over = signal(ctx, samples, left_length + 1);
    free(samples);
    const MeshRequest convolve = {.operation_id = "signal.convolve"};
    const MeshValue *bad[] = {over, right};
    const MeshApiStatus status = stages == 23 ? MESH_NO_ROUTE : MESH_BUDGET;
    numeric_rejected(ctx, "S41.convolve.v1", &convolve, bad, 2, NULL, left, status);
    numeric_rejected(ctx, NULL, &convolve, bad, 2, NULL, left, status);
    mesh_value_release(over);

    const MeshValue *args[] = {left, right};
    const size_t before = mesh_context_usage(ctx).charged_work;
    MeshValue *product = numeric_call(ctx, NULL, &convolve, args, 2, NULL);
    /* Three transforms, two modular-product passes, padded initialization,
     * input and output copies, and initialization of the retained result. */
    assert(mesh_context_usage(ctx).charged_work - before >= limit * (12 * stages + 24));
    mesh_value_release(right);
    mesh_value_release(left);
    MeshBlob blob = {0};
    assert(mesh_context_usage(ctx).emitted_bytes == 0);
    assert(mesh_value_export(ctx, product, "array/u32", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == config.budget.output_bytes);
    const uint32_t *actual = blob.data;
    for (size_t k = 0; k < limit; ++k) {
        uint64_t expected = 0;
        for (size_t i = 0; i < sizeof positions / sizeof *positions; ++i)
            if (k >= positions[i] && k - positions[i] < 3)
                expected += (uint64_t)impulses[i] * short_values[k - positions[i]];
        assert(actual[k] == expected % ntt_prime);
    }
    assert(actual[limit - 1] == 17);
    assert(mesh_context_usage(ctx).emitted_bytes == config.budget.output_bytes);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void spectral_typed_refusals(void)
{
    uint32_t values[] = {0, 17, 2, ntt_prime - 1};
    const MeshModularSignalInput data = {4, values};
    MeshContext *ctx = NULL, *other = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *owned = signal(ctx, values, 4), *foreign = signal(other, values, 4);
    numeric_bad_import(ctx, "signal.modular@1", &data, sizeof data - 1, owned, MESH_INVALID);
    numeric_bad_import(ctx, "signal.modular@1", NULL, sizeof data, owned, MESH_INVALID);
    values[3] = ntt_prime;
    numeric_bad_import(ctx, "signal.modular@1", &data, sizeof data, owned, MESH_INVALID);
    values[3] = UINT32_MAX;
    numeric_bad_import(ctx, "signal.modular@1", &data, sizeof data, owned, MESH_INVALID);

    const MeshAttr overrides[] = {{"inverse", MESH_ATTR_BOOL, {.boolean = false}},
                                  {"root", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshAttr modulus = {"modulus", MESH_ATTR_U64, {.u64 = ntt_prime}},
                   duplicate[] = {overrides[0], overrides[0]};
    const MeshRequest malformed[] = {{"spectral.ntt", overrides, 2}, {"spectral.ntt", &modulus, 1},
                                     {"spectral.ntt", duplicate, 2}};
    const MeshRequest transform = {.operation_id = "spectral.ntt"}, convolve = {.operation_id = "signal.convolve"};
    const MeshValue *local_args[] = {owned}, *unary[] = {foreign}, *left[] = {foreign, owned}, *right[] = {owned, foreign};
    for (unsigned routed = 0; routed < 2; ++routed) {
        const char *ntt_pin = routed ? NULL : "S41.ntt.v1", *convolution_pin = routed ? NULL : "S41.convolve.v1";
        for (size_t i = 0; i < sizeof malformed / sizeof *malformed; ++i)
            numeric_rejected(ctx, ntt_pin, &malformed[i], local_args, 1, NULL, owned, MESH_INVALID);
        numeric_rejected(ctx, ntt_pin, &transform, unary, 1, NULL, owned, MESH_INVALID);
        numeric_rejected(ctx, convolution_pin, &convolve, left, 2, NULL, owned, MESH_INVALID);
        numeric_rejected(ctx, convolution_pin, &convolve, right, 2, NULL, owned, MESH_INVALID);
    }
    MeshBlob blob = {0};
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_export(ctx, foreign, "array/u32", NULL, 0, &blob) == MESH_INVALID);
    assert(!blob.data && !blob.size && !blob._owned);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes && mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    values[3] = ntt_prime - 1;
    check(ctx, owned, values, 4);
    check(other, foreign, values, 4);
    mesh_value_release(foreign);
    mesh_value_release(owned);
    assert(mesh_context_destroy(other) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void interpolation_evaluation_bounds(void)
{
    enum { n_max = 32 };
    const MeshRequest request = {.operation_id = "polynomial.evaluate"};
    const uint32_t one = 1, two = 2, six = 6;
    const uint32_t magnitudes[] = {0, 1, 2, 3, 4, 5};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput point = {.numerator = {1, 1, &six}};
    MeshNumberInput exact_nodes[6] = {0}, exact_coefficients[6] = {half, half};
    for (size_t i = 1; i < 6; ++i)
        exact_nodes[i].numerator = (MeshIntegerInput){1, 1, magnitudes + i};
    const MeshNewtonPolynomialInput exact = {MESH_DOMAIN_Q, 6, exact_nodes, exact_coefficients};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *f = numeric_value(ctx, "polynomial.newton@1", &exact, sizeof exact);
    MeshValue *x = numeric_value(ctx, "scalar.rational@1", &point, sizeof point);
    const MeshValue *args[] = {f, x};
    MeshValue *answer = numeric_call(ctx, "S40.evaluate.v1", &request, args, 2, NULL);
    check_rational_text(ctx, answer, "7/2");
    mesh_value_release(answer);
    mesh_value_release(x);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    MeshNumberInput nodes[n_max] = {0}, coeffs[n_max] = {0};
    for (size_t i = 0; i < n_max; ++i)
        nodes[i].interval = (MeshInterval){(double)i, (double)i};
    coeffs[0].interval = (MeshInterval){2, 2};
    coeffs[1].interval = (MeshInterval){1, 1};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshInterval at = {0.5, 0.5};
    size_t first = 0;
    for (size_t n = 4; n <= n_max; n *= 2) {
        const MeshNewtonPolynomialInput input = {MESH_DOMAIN_INTERVAL, n, nodes, coeffs};
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        f = numeric_value(ctx, "polynomial.newton@1", &input, sizeof input);
        x = numeric_value(ctx, "scalar.interval@1", &at, sizeof at);
        const MeshValue *enclosed_args[] = {f, x};
        const size_t before = mesh_context_usage(ctx).charged_work;
        answer = numeric_call(ctx, "S40.evaluate.interval.v1", &request, enclosed_args, 2, &policy);
        const size_t charged = mesh_context_usage(ctx).charged_work - before;
        if (n == 4)
            first = charged;
        assert(charged <= first * (n / 4 + 1));
        MeshInterval interval;
        assert(mesh_value_get_interval(ctx, answer, &interval) == MESH_OK && interval.lower <= 2.5 && interval.upper >= 2.5);
        mesh_value_release(answer);
        mesh_value_release(x);
        mesh_value_release(f);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void rational_newton_live_bound(void)
{
    enum { MAX_NODES = 256 };
    const size_t n = SIZE_MAX > UINT32_MAX ? MAX_NODES : 32;
    uint32_t magnitudes[MAX_NODES];
    MeshNumberInput nodes[MAX_NODES], coefficients[MAX_NODES] = {0};
    const uint32_t one = 1, two = 2, three = 3;
    for (size_t i = 0; i < n; ++i) {
        magnitudes[i] = (uint32_t)(i + 1);
        nodes[i] = (MeshNumberInput){.numerator = {1, 1, &magnitudes[i]}};
    }
    coefficients[0].numerator = (MeshIntegerInput){1, 1, &three};
    coefficients[1].numerator = (MeshIntegerInput){1, 1, &one};
    const MeshNewtonPolynomialInput code = {MESH_DOMAIN_Q, n, nodes, coefficients};
    const MeshNumberInput point = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.live_bytes = SIZE_MAX > UINT32_MAX ? 4 * 1024 * 1024 : 256 * 1024;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *p = numeric_value(ctx, "polynomial.newton@1", &code, sizeof code);
    MeshValue *x = numeric_value(ctx, "scalar.rational@1", &point, sizeof point);
    const MeshValue *args[] = {p, x};
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &evaluate, args, 2, NULL, &out) == MESH_OK);
    check_rational_text(ctx, out, "7/2");
    assert(mesh_context_usage(ctx).peak_bytes < config.budget.live_bytes);
    mesh_value_release(out);
    mesh_value_release(x);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static int64_t interpolation_cubic(int64_t x)
{
    return x * x * x - 2 * x + 3;
}

static void rational_interpolation_growth(void)
{
    enum { N = 8 };
    const int64_t sites[N] = {0, 2, -1, 4, 1, 3, -2, 6};
    uint32_t node_limbs[N], value_limbs[N];
    MeshNumberInput nodes[N] = {0}, values[N] = {0};
    for (size_t i = 0; i < N; ++i) {
        const int64_t site = sites[i], y = interpolation_cubic(site);
        node_limbs[i] = (uint32_t)(site < 0 ? -site : site);
        if (site)
            nodes[i].numerator = (MeshIntegerInput){site < 0 ? -1 : 1, 1, &node_limbs[i]};
        value_limbs[i] = (uint32_t)(y < 0 ? -y : y);
        values[i].numerator = (MeshIntegerInput){y < 0 ? -1 : 1, 1, &value_limbs[i]};
    }
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, N, NULL, nodes}, y = {MESH_DOMAIN_Q, N, NULL, values};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"};
    const MeshRequest monomial = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *nx = numeric_value(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *ny = numeric_value(ctx, "vector.number@1", &y, sizeof y);
    const MeshValue *args[] = {nx, ny};
    MeshValue *code = numeric_call(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL);
    const MeshValue *converted[] = {code};
    MeshValue *poly = numeric_call(ctx, "S40.monomial.v1", &monomial, converted, 1, NULL);
    MeshValueInfo info;
    assert(mesh_value_describe(poly, &info) == MESH_OK && info.terms_upper == 3);
    const int64_t queries[] = {-5, -3, 0, 5, 8};
    for (size_t i = 0; i < sizeof queries / sizeof *queries; ++i) {
        const int64_t q = queries[i];
        const uint32_t magnitude = (uint32_t)(q < 0 ? -q : q);
        const MeshNumberInput point = {.numerator = {q < 0 ? -1 : q > 0, q != 0, &magnitude}};
        MeshValue *query = numeric_value(ctx, "scalar.rational@1", &point, sizeof point);
        const MeshValue *evaluation[] = {poly, query};
        MeshValue *out = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, evaluation, 2, NULL);
        char expected[32];
        snprintf(expected, sizeof expected, "%" PRId64, interpolation_cubic(q));
        check_rational_text(ctx, out, expected);
        mesh_value_release(out);
        mesh_value_release(query);
    }
    mesh_value_release(poly);
    mesh_value_release(code);
    mesh_value_release(ny);
    mesh_value_release(nx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_interpolation_coefficients(void)
{
    const uint32_t one = 1, three = 3, wide[] = {2, 0, 1};
    const MeshNumberInput zero = {0}, minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput nodes[] = {zero, {.numerator = {1, 1, &one}}};
    const MeshNumberInput values[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
        {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}},
    };
    const MeshNumericVectorInput nx = {MESH_DOMAIN_Q, 2, NULL, nodes}, vy = {MESH_DOMAIN_Q, 2, NULL, values};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *x = numeric_value(ctx, "vector.number@1", &nx, sizeof nx);
    MeshValue *y = numeric_value(ctx, "vector.number@1", &vy, sizeof vy);
    const MeshValue *args[] = {x, y};
    MeshValue *poly = numeric_call(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL);
    MeshValueInfo info;
    assert(mesh_value_describe(poly, &info) == MESH_OK && info.coefficient_bits_upper == 65);
    MeshValue *query = numeric_value(ctx, "scalar.rational@1", &minus_one, sizeof minus_one);
    const MeshValue *query_args[] = {poly, query};
    MeshValue *answer = numeric_call(ctx, "S40.evaluate.v1", &evaluate, query_args, 2, NULL);
    /* Linear extrapolation to -1 gives 2f(0) - f(1), or -2^64/3. */
    check_rational_text(ctx, answer, "-18446744073709551616/3");
    mesh_value_release(answer);
    mesh_value_release(query);
    mesh_value_release(poly);
    mesh_value_release(y);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { DENSE_POLYNOMIAL_TERMS = 8 };
static const int64_t dense_coefficients[] = {3, -2, 5, 1, -3, 2, -1, 1};
static const int64_t dense_node_numerators[] = {1, -2, -3, 0, 3, 1, 2, -1};
static const uint32_t dense_node_denominators[] = {2, 3, 2, 1, 4, 3, 1, 2};

static MeshNumberInput dense_rational_atom(int64_t numerator, uint32_t *magnitude, const uint32_t *denominator)
{
    const uint64_t absolute = numerator < 0 ? (uint64_t)(-numerator) : (uint64_t)numerator;
    assert(absolute <= UINT32_MAX);
    *magnitude = (uint32_t)absolute;
    return (MeshNumberInput){.numerator = {numerator < 0 ? -1 : numerator > 0, numerator != 0, magnitude},
                             .denominator = {1, 1, denominator}};
}

static int64_t dense_polynomial_sample(int64_t x, uint32_t divisor, uint32_t *denominator)
{
    int64_t scale = 1;
    for (size_t i = 1; i < DENSE_POLYNOMIAL_TERMS; ++i) scale *= divisor;
    *denominator = (uint32_t)(15 * scale);
    int64_t sum = 0, power = 1;
    for (size_t i = 0; i < DENSE_POLYNOMIAL_TERMS; ++i) {
        sum += dense_coefficients[i] * power * scale;
        power *= x;
        scale /= divisor;
    }
    return sum;
}

static void dense_rational_text(char expected[32], int64_t numerator, int64_t denominator)
{
    int64_t gcd = denominator, remainder = numerator < 0 ? -numerator : numerator;
    while (remainder) {
        const int64_t next = gcd % remainder;
        gcd = remainder;
        remainder = next;
    }
    if (denominator == gcd) snprintf(expected, 32, "%" PRId64, numerator / gcd);
    else snprintf(expected, 32, "%" PRId64 "/%" PRId64, numerator / gcd, denominator / gcd);
}

static void dense_rational_interpolation_caps(void)
{
    /* Eight value widths of 17 bits, 28 node differences of at most seven
     * bits, three reduction bits and a carry give the 336-bit envelope. */
    const size_t interpolation_bits = 336;
    const uint64_t labels[] = {13, 6, 99, UINT64_MAX, 14, 12, 3, 18};
    MeshNumberInput nodes[DENSE_POLYNOMIAL_TERMS], samples[DENSE_POLYNOMIAL_TERMS];
    uint32_t node_limbs[DENSE_POLYNOMIAL_TERMS], value_limbs[DENSE_POLYNOMIAL_TERMS],
             value_denominators[DENSE_POLYNOMIAL_TERMS];
    for (size_t i = 0; i < DENSE_POLYNOMIAL_TERMS; ++i) {
        nodes[i] = dense_rational_atom(dense_node_numerators[i], &node_limbs[i], dense_node_denominators + i);
        const int64_t numerator = dense_polynomial_sample(dense_node_numerators[i], dense_node_denominators[i],
                                                          value_denominators + i);
        samples[i] = dense_rational_atom(numerator, &value_limbs[i], value_denominators + i);
    }
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, DENSE_POLYNOMIAL_TERMS, labels, nodes},
                                 y = {MESH_DOMAIN_Q, DENSE_POLYNOMIAL_TERMS, labels, samples};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"}, evaluate = {.operation_id = "polynomial.evaluate"},
                      convert = {.operation_id = "polynomial.to_monomial"}, derivative = {.operation_id = "calculus.partial"};
    for (unsigned routed = 0; routed < 2; ++routed) {
        for (size_t cap = interpolation_bits - 1; cap <= interpolation_bits; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = cap;
            config.budget.work_units = SIZE_MAX;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *nx = numeric_value(ctx, "vector.number@1", &x, sizeof x);
            MeshValue *ny = numeric_value(ctx, "vector.number@1", &y, sizeof y);
            const MeshValue *args[] = {nx, ny};
            if (cap < interpolation_bits) {
                numeric_rejected(ctx, routed ? NULL : "S40.interpolate.v1", &interpolate, args, 2, NULL, nx, MESH_BUDGET);
                mesh_value_release(ny);
                mesh_value_release(nx);
            } else {
                MeshValue *code = numeric_call(ctx, routed ? NULL : "S40.interpolate.v1", &interpolate, args, 2, NULL);
                mesh_value_release(ny);
                mesh_value_release(nx);
                MeshValueInfo info;
                assert(mesh_value_describe(code, &info) == MESH_OK && info.terms_upper == DENSE_POLYNOMIAL_TERMS);
                assert(info.domain == MESH_DOMAIN_Q && !strcmp(info.format_id, "polynomial.newton@1"));
                const MeshValue *interpolant[] = {code};
                MeshValue *poly = numeric_call(ctx, routed ? NULL : "S40.monomial.v1", &convert, interpolant, 1, NULL);
                mesh_value_release(code);
                assert(mesh_value_describe(poly, &info) == MESH_OK && info.terms_upper == DENSE_POLYNOMIAL_TERMS);
                assert(info.domain == MESH_DOMAIN_Q && !strcmp(info.format_id, "polynomial.univariate@1"));

                const int64_t extrapolate_numerators[] = {-7, 3, 5};
                const uint32_t extrapolate_denominators[] = {4, 5, 4};
                for (size_t i = 0; i < sizeof extrapolate_numerators / sizeof *extrapolate_numerators; ++i) {
                    uint32_t limb, denominator;
                    const int64_t numerator = dense_polynomial_sample(extrapolate_numerators[i],
                                                                      extrapolate_denominators[i], &denominator);
                    const MeshNumberInput query = dense_rational_atom(extrapolate_numerators[i], &limb,
                                                                      extrapolate_denominators + i);
                    MeshValue *point = numeric_value(ctx, "scalar.rational@1", &query, sizeof query);
                    const MeshValue *query_args[] = {poly, point};
                    MeshValue *result = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, query_args, 2, NULL);
                    char expected[32];
                    dense_rational_text(expected, numerator, denominator);
                    check_rational_text(ctx, result, expected);
                    mesh_value_release(result);
                    mesh_value_release(point);
                }
                const MeshNumberInput zero = {0};
                MeshValue *point = numeric_value(ctx, "scalar.rational@1", &zero, sizeof zero);
                int64_t factorial = 1;
                for (size_t i = 0; i < DENSE_POLYNOMIAL_TERMS; ++i) {
                    const MeshValue *query_args[] = {poly, point};
                    MeshValue *result = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, query_args, 2, NULL);
                    char expected[32];
                    dense_rational_text(expected, dense_coefficients[i] * factorial, 15);
                    check_rational_text(ctx, result, expected);
                    mesh_value_release(result);
                    if (i + 1 < DENSE_POLYNOMIAL_TERMS) {
                        MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &derivative, query_args, 1, NULL);
                        mesh_value_release(poly);
                        poly = next;
                    }
                    factorial *= (int64_t)(i + 1);
                }
                mesh_value_release(point);
                mesh_value_release(poly);
            }
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }

    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t two = 2, four = 4;
    nodes[DENSE_POLYNOMIAL_TERMS - 1] = (MeshNumberInput){.numerator = {1, 1, &two}, .denominator = {1, 1, &four}};
    MeshValue *duplicate = numeric_value(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *target = numeric_value(ctx, "vector.number@1", &y, sizeof y);
    const MeshValue *args[] = {duplicate, target};
    /* The final stored node is 2/4, equal to the first node 1/2. */
    numeric_rejected(ctx, "S40.interpolate.v1", &interpolate, args, 2, NULL, target, MESH_INVALID);
    numeric_rejected(ctx, NULL, &interpolate, args, 2, NULL, target, MESH_INVALID);
    mesh_value_release(target);
    mesh_value_release(duplicate);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_monomial_and_evaluation_caps(void)
{
    const uint32_t one = 1, two = 2, three = 3, five = 5, seven = 7, eleven = 11,
                   power64[] = {0, 0, 1}, power64_plus_one[] = {1, 0, 1}, power64_plus_five[] = {5, 0, 1};
    const MeshNumberInput nodes[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &five}},
        {.numerator = {-1, 1, &three}, .denominator = {1, 1, &seven}},
    };
    const MeshNumberInput coefficients[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &eleven}},
        {.numerator = {-1, 3, power64}, .denominator = {1, 1, &five}},
        {.numerator = {1, 3, power64_plus_one}, .denominator = {1, 1, &three}},
        {.numerator = {-1, 3, power64_plus_five}, .denominator = {1, 1, &seven}},
    };
    const MeshNewtonPolynomialInput input = {MESH_DOMAIN_Q, 4, nodes, coefficients};
    /* Expansion uses elementary sums/products of the roots 1/2, -1/3,
     * and 2/5. Each coefficient is checked via its derivative at zero. */
    const char *monomial_derivatives[] = {"637730295119673070141/990", "-200278935657417988973/45",
                                          "229266676344675855821/15", "-15811494920322472818"};
    const char at_one[] = "594248684088786269929/495";
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshRequest convert = {.operation_id = "polynomial.to_monomial"}, evaluate = {.operation_id = "polynomial.evaluate"},
                      derivative = {.operation_id = "calculus.partial"};
    for (unsigned routed = 0; routed < 2; ++routed)
        for (unsigned evaluation = 0; evaluation < 2; ++evaluation) {
            /* The 65-bit input bound grows to 65 + 3(3×65 + 2) for
             * evaluation, or 7×65 + 3 + 2 after expansion. */
            const size_t admitted = evaluation ? 656 : 460;
            const MeshRequest *request = evaluation ? &evaluate : &convert;
            const char *pin = routed ? NULL : evaluation ? "S40.evaluate.v1" : "S40.monomial.v1";
            for (size_t cap = admitted - 1; cap <= admitted; ++cap) {
                MeshConfig config = mesh_config_default();
                config.budget.work_units = SIZE_MAX;
                config.budget.max_coefficient_bits = cap;
                MeshContext *ctx = NULL;
                assert(mesh_context_create(&config, &ctx) == MESH_OK);
                MeshValue *code = numeric_value(ctx, "polynomial.newton@1", &input, sizeof input);
                MeshValue *point = numeric_value(ctx, "scalar.rational@1", evaluation ? &unit : &zero, sizeof zero);
                const MeshValue *args[] = {code, point};
                if (cap < admitted) {
                    numeric_rejected(ctx, pin, request, args, evaluation ? 2 : 1, NULL, code, MESH_BUDGET);
                    mesh_value_release(code);
                } else {
                    MeshValue *result = numeric_call(ctx, pin, request, args, evaluation ? 2 : 1, NULL);
                    mesh_value_release(code);
                    if (evaluation) {
                        check_rational_text(ctx, result, at_one);
                    } else {
                        MeshValueInfo info;
                        assert(mesh_value_describe(result, &info) == MESH_OK && info.terms_upper == 4 &&
                               info.coefficient_bits_upper == 70);
                        for (size_t i = 0; i < sizeof monomial_derivatives / sizeof *monomial_derivatives; ++i) {
                            const MeshValue *query[] = {result, point};
                            MeshValue *scalar = numeric_call(ctx, "S25.poly.evaluate.v1", &evaluate, query, 2, NULL);
                            check_rational_text(ctx, scalar, monomial_derivatives[i]);
                            mesh_value_release(scalar);
                            if (i + 1 < sizeof monomial_derivatives / sizeof *monomial_derivatives) {
                                MeshValue *next = numeric_call(ctx, "S25.poly.derivative.v1", &derivative, query, 1, NULL);
                                mesh_value_release(result);
                                result = next;
                            }
                        }
                    }
                    mesh_value_release(result);
                }
                mesh_value_release(point);
                assert(mesh_context_destroy(ctx) == MESH_OK);
            }
        }

    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *code = numeric_value(ctx, "polynomial.newton@1", &input, sizeof input);
    MeshValue *external_code = numeric_value(foreign, "polynomial.newton@1", &input, sizeof input);
    MeshValue *point = numeric_value(ctx, "scalar.rational@1", &unit, sizeof unit);
    MeshValue *external_point = numeric_value(foreign, "scalar.rational@1", &unit, sizeof unit);
    const MeshValue *foreign_first[] = {external_code, point}, *foreign_second[] = {code, external_point};
    MeshNewtonPolynomialInput missing = input;
    missing.coefficients = NULL;
    numeric_bad_import(ctx, "polynomial.newton@1", &missing, sizeof missing, code, MESH_INVALID);
    numeric_bad_import(ctx, "polynomial.newton@1", &input, sizeof input - 1, code, MESH_INVALID);
    for (unsigned routed = 0; routed < 2; ++routed) {
        const char *pin = routed ? NULL : "S40.evaluate.v1";
        numeric_rejected(ctx, pin, &evaluate, foreign_first, 2, NULL, code, MESH_INVALID);
        numeric_rejected(ctx, pin, &evaluate, foreign_second, 2, NULL, code, MESH_INVALID);
        numeric_rejected(ctx, routed ? NULL : "S40.monomial.v1", &convert, foreign_first, 1, NULL, code, MESH_INVALID);
    }
    mesh_value_release(external_point);
    mesh_value_release(point);
    mesh_value_release(external_code);
    mesh_value_release(code);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct {
    size_t requests, fail_on, outstanding;
} AnalyticFault;

static void *analytic_alloc(void *state, size_t bytes)
{
    AnalyticFault *fault = state;
    if (++fault->requests == fault->fail_on)
        return NULL;
    void *result = malloc(bytes);
    assert(result != NULL);
    ++fault->outstanding;
    return result;
}

static void *analytic_realloc(void *state, void *allocation, size_t bytes)
{
    if (!allocation)
        return analytic_alloc(state, bytes);
    AnalyticFault *fault = state;
    if (++fault->requests == fault->fail_on)
        return NULL;
    void *result = realloc(allocation, bytes);
    assert(result != NULL);
    return result;
}

static void analytic_free(void *state, void *allocation)
{
    AnalyticFault *fault = state;
    assert(allocation != NULL && fault->outstanding);
    --fault->outstanding;
    free(allocation);
}

typedef struct {
    const char *format;
    const void *data;
    size_t size;
} AnalyticInput;

static size_t analytic_import_faults(MeshContext *ctx, AnalyticFault *fault, const AnalyticInput *schema,
                                    MeshValue *sentinel)
{
    const size_t initial = fault->requests, occupied = fault->outstanding;
    MeshValue *value = numeric_value(ctx, schema->format, schema->data, schema->size);
    const size_t count = fault->requests - initial;
    mesh_value_release(value);
    assert(count > 0 && fault->outstanding == occupied);
    for (size_t i = 1; i <= count; ++i) {
        fault->fail_on = fault->requests + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        numeric_bad_import(ctx, schema->format, schema->data, schema->size, sentinel, MESH_NOMEM);
        assert(fault->requests >= fault->fail_on && fault->outstanding == occupied &&
               mesh_context_usage(ctx).charged_work > work);
        fault->fail_on = 0;
    }
    return count;
}

typedef struct {
    const char *implementation;
    MeshRequest request;
    AnalyticInput first, second;
    const MeshPolicy *policy;
} AnalyticCase;

static size_t analytic_route_faults(const AnalyticCase *test, size_t *imports)
{
    AnalyticFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&fault, analytic_alloc, analytic_realloc, analytic_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *a = numeric_value(ctx, test->first.format, test->first.data, test->first.size);
    MeshValue *b = test->second.format ? numeric_value(ctx, test->second.format, test->second.data, test->second.size) : NULL;
    if (imports)
        *imports += analytic_import_faults(ctx, &fault, &test->first, a);
    const MeshValue *args[] = {a, b};
    const size_t inputs = b ? 2 : 1, initial = fault.requests, occupied = fault.outstanding;
    MeshValue *result = numeric_call(ctx, test->implementation, &test->request, args, inputs, test->policy);
    const size_t count = fault.requests - initial;
    mesh_value_release(result);
    assert(count > 0 && fault.outstanding == occupied);
    for (size_t i = 1; i <= count; ++i) {
        fault.fail_on = fault.requests + i;
        const size_t work = mesh_context_usage(ctx).charged_work;
        numeric_rejected(ctx, test->implementation, &test->request, args, inputs, test->policy, a, MESH_NOMEM);
        assert(fault.requests >= fault.fail_on && fault.outstanding == occupied &&
               mesh_context_usage(ctx).charged_work > work);
        fault.fail_on = 0;
    }
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK && fault.outstanding == 0);
    return count;
}

static void analytic_allocation_sweeps(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0}, half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          third = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput q_nodes[] = {zero, half}, q_values[] = {third, half};
    const MeshNumberInput i_nodes[] = {{.interval = {-0.5, -0.25}}, {.interval = {0.5, 0.75}}},
                          i_values[] = {{.interval = {-0.25, 0.125}}, {.interval = {0.5, 0.5}}};
    const MeshNumericVectorInput qx = {MESH_DOMAIN_Q, 2, NULL, q_nodes}, qy = {MESH_DOMAIN_Q, 2, NULL, q_values};
    const MeshNumericVectorInput ix = {MESH_DOMAIN_INTERVAL, 2, NULL, i_nodes},
                                 iy = {MESH_DOMAIN_INTERVAL, 2, NULL, i_values};
    const MeshNewtonPolynomialInput q_model = {MESH_DOMAIN_Q, 2, q_nodes, q_values};
    const MeshNewtonPolynomialInput i_model = {MESH_DOMAIN_INTERVAL, 2, i_nodes, i_values};
    const MeshInterval i_point = {0, 0.125};
    const uint32_t samples[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    const MeshModularSignalInput direct = {8, samples}, long_conv = {9, samples};
    const AnalyticInput qxs = {"vector.number@1", &qx, sizeof qx}, qys = {"vector.number@1", &qy, sizeof qy};
    const AnalyticInput ixs = {"vector.number@1", &ix, sizeof ix}, iys = {"vector.number@1", &iy, sizeof iy};
    const AnalyticInput qp = {"polynomial.newton@1", &q_model, sizeof q_model},
                        ip = {"polynomial.newton@1", &i_model, sizeof i_model};
    const AnalyticInput q_t = {"scalar.rational@1", &half, sizeof half},
                        i_t = {"scalar.interval@1", &i_point, sizeof i_point};
    const AnalyticInput short_signal = {"signal.modular@1", &direct, sizeof direct},
                        longer_signal = {"signal.modular@1", &long_conv, sizeof long_conv};
    const MeshRequest interpolate = {.operation_id = "polynomial.interpolate"};
    const MeshRequest evaluate = {.operation_id = "polynomial.evaluate"};
    const MeshRequest monomial = {.operation_id = "polynomial.to_monomial"};
    const MeshRequest ntt = {.operation_id = "spectral.ntt"};
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    const MeshRequest intt = {"spectral.ntt", &inverse, 1};
    const MeshRequest convolve = {.operation_id = "signal.convolve"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const AnalyticCase cases[] = {
        {"S40.interpolate.v1", interpolate, qxs, qys, NULL},
        {"S40.interpolate.v1", interpolate, ixs, iys, &enclosed},
        {"S40.evaluate.v1", evaluate, qp, q_t, NULL},
        {"S40.evaluate.interval.v1", evaluate, ip, i_t, &enclosed},
        {"S40.monomial.v1", monomial, qp, {0}, NULL},
        {"S40.monomial.v1", monomial, ip, {0}, &enclosed},
        {"S41.ntt.v1", ntt, short_signal, {0}, NULL},
        {"S41.ntt.v1", intt, short_signal, {0}, NULL},
        {"S41.convolve.v1", convolve, short_signal, short_signal, NULL},
        {"S41.convolve.v1", convolve, longer_signal, short_signal, NULL},
    };
    size_t routes = 0, imports = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        routes += analytic_route_faults(&cases[i], i == 2 || i == 3 || i == 6 ? &imports : NULL);
    printf("Interpolation and NTT allocation faults passed (%zu import and %zu route allocations).\n", imports, routes);
}

int main(void)
{
    exact_interpolation_oracle();
    interval_interpolation_oracle();
    spectral_oracle_and_guards();
    spectral_size_limits();
    spectral_work_caps();
    convolution_maximum_degree();
    interpolation_shape_guards();
    interpolation_adjacent_caps();
    spectral_output_caps();
    convolution_padding_and_output_caps();
    spectral_typed_refusals();
    interpolation_evaluation_bounds();
    rational_newton_live_bound();
    rational_interpolation_growth();
    dense_rational_interpolation_caps();
    wide_monomial_and_evaluation_caps();
    wide_interpolation_coefficients();
    analytic_allocation_sweeps();
    check_rational_ridge();
    check_rational_woodbury();
    check_ridge_coefficient_cap();
    check_integer_ridge_plan();
    check_wide_woodbury_boundaries();
    check_wide_ridge_boundaries();
    check_enclosed_correction_guards();
    check_enclosed_ridge_guards();
    check_rank_three_woodbury();
    check_rank_three_ridge_plan();
    MeshContext *ctx = NULL;
    MeshConfig c = mesh_config_default();
    c.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&c, &ctx) == MESH_OK);
    const uint32_t a[] = {1, 2, 3}, b[] = {4, 5}, expected[] = {4, 13, 22, 15};
    MeshValue *x = signal(ctx, a, 3), *y = signal(ctx, b, 2), *z = NULL;
    MeshRequest conv = {"signal.convolve", NULL, 0};
    const MeshValue *in[] = {x, y};
    assert(mesh_call_specialist(ctx, "S41", &conv, in, 2, NULL, &z) == MESH_OK);
    check(ctx, z, expected, 4);
    MeshValue *t = NULL, *u = NULL;
    MeshRequest ntt = {"spectral.ntt", NULL, 0};
    const MeshValue *one[] = {z};
    assert(mesh_call_specialist(ctx, "S41", &ntt, one, 1, NULL, &t) == MESH_OK);
    MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    ntt.attrs = &inverse;
    ntt.attr_count = 1;
    one[0] = t;
    assert(mesh_call_specialist(ctx, "S41", &ntt, one, 1, NULL, &u) == MESH_OK);
    check(ctx, u, expected, 4);
    one[0] = x;
    MeshValue *invalid_out = NULL;
    assert(mesh_call_specialist(ctx, "S41", &ntt, one, 1, NULL, &invalid_out) != MESH_OK);
    uint32_t long_a[17], long_b[13], reference[29] = {0};
    for (size_t i = 0; i < 17; i++)
        long_a[i] = (uint32_t)(i * i * 7919 + 12);
    for (size_t i = 0; i < 13; i++)
        long_b[i] = (uint32_t)(i * 12345 + 7);
    for (size_t i = 0; i < 17; i++)
        for (size_t j = 0; j < 13; j++)
            reference[i + j] =
                (uint32_t)(((uint64_t)reference[i + j] + (uint64_t)long_a[i] * long_b[j]) % 998244353);
    MeshValue *lx = signal(ctx, long_a, 17), *ly = signal(ctx, long_b, 13), *lz = NULL;
    const MeshValue *long_in[] = {lx, ly};
    assert(mesh_call_specialist(ctx, "S41", &conv, long_in, 2, NULL, &lz) == MESH_OK);
    check(ctx, lz, reference, 29);
    mesh_value_release(lx);
    mesh_value_release(ly);
    mesh_value_release(lz);
    uint32_t invalid = 998244353;
    MeshModularSignalInput bad = {1, &invalid};
    MeshValue *badval = NULL;
    assert(mesh_value_import(ctx, "signal.modular@1", &bad, sizeof bad, &badval) == MESH_INVALID);
    uint32_t one_i = 1, two_i = 2, three_i = 3, four_i = 4, nine_i = 9;
    MeshNumberInput nodes[] = {
        {.numerator = {0, 0, NULL}}, {.numerator = {1, 1, &one_i}}, {.numerator = {1, 1, &two_i}}};
    MeshNumberInput values[] = {
        {.numerator = {1, 1, &one_i}}, {.numerator = {1, 1, &four_i}}, {.numerator = {1, 1, &nine_i}}};
    MeshNumericVectorInput nv = {MESH_DOMAIN_Q, 3, NULL, nodes}, vv = {MESH_DOMAIN_Q, 3, NULL, values};
    MeshValue *ns = NULL, *vs = NULL, *poly = NULL, *point = NULL, *answer = NULL, *mono = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &nv, sizeof nv, &ns) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &vv, sizeof vv, &vs) == MESH_OK);
    MeshRequest interpolation = {"polynomial.interpolate", NULL, 0};
    const MeshValue *iv[] = {ns, vs};
    MeshApiStatus status = mesh_call_specialist(ctx, "S40", &interpolation, iv, 2, NULL, &poly);
    assert(status == MESH_OK);
    MeshNumberInput p3 = {.numerator = {1, 1, &three_i}};
    assert(mesh_value_import(ctx, "scalar.rational@1", &p3, sizeof p3, &point) == MESH_OK);
    MeshRequest evaluate = {"polynomial.evaluate", NULL, 0};
    const MeshValue *ev[] = {poly, point};
    assert(mesh_call_specialist(ctx, "S40", &evaluate, ev, 2, NULL, &answer) == MESH_OK);
    int64_t got = 0;
    assert(mesh_value_get_i64(ctx, answer, &got) == MESH_OK && got == 16);
    mesh_value_release(answer);
    answer = NULL;
    MeshRequest convert = {"polynomial.to_monomial", NULL, 0};
    const MeshValue *cv[] = {poly};
    assert(mesh_call_specialist(ctx, "S40", &convert, cv, 1, NULL, &mono) == MESH_OK);
    ev[0] = mono;
    assert(mesh_call_specialist(ctx, "S25", &evaluate, ev, 2, NULL, &answer) == MESH_OK);
    assert(mesh_value_get_i64(ctx, answer, &got) == MESH_OK && got == 16);
    mesh_value_release(answer);
    mesh_value_release(mono);
    mesh_value_release(poly);
    answer = NULL;
    poly = NULL;
    MeshNumberInput coeffs[] = {
        {.numerator = {1, 1, &one_i}}, {.numerator = {1, 1, &three_i}}, {.numerator = {1, 1, &one_i}}};
    MeshNewtonPolynomialInput imported = {MESH_DOMAIN_Q, 3, nodes, coeffs};
    assert(mesh_value_import(ctx, "polynomial.newton@1", &imported, sizeof imported, &poly) == MESH_OK);
    ev[0] = poly;
    assert(mesh_call_specialist(ctx, "S40", &evaluate, ev, 2, NULL, &answer) == MESH_OK);
    assert(mesh_value_get_i64(ctx, answer, &got) == MESH_OK && got == 16);
    mesh_value_release(answer);
    mesh_value_release(point);
    mesh_value_release(poly);
    mesh_value_release(ns);
    mesh_value_release(vs);
    nodes[2] = nodes[1];
    ns = NULL;
    vs = NULL;
    poly = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &nv, sizeof nv, &ns) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &vv, sizeof vv, &vs) == MESH_OK);
    iv[0] = ns;
    iv[1] = vs;
    assert(mesh_call_specialist(ctx, "S40", &interpolation, iv, 2, NULL, &poly) != MESH_OK);
    mesh_value_release(ns);
    mesh_value_release(vs);
    MeshNumberInput inode[] = {{.interval = {0, 0}}, {.interval = {1, 1}}, {.interval = {2, 2}}};
    MeshNumberInput ivalues[] = {{.interval = {1, 1}}, {.interval = {4, 4}}, {.interval = {9, 9}}};
    nv = (MeshNumericVectorInput){MESH_DOMAIN_INTERVAL, 3, NULL, inode};
    vv = (MeshNumericVectorInput){MESH_DOMAIN_INTERVAL, 3, NULL, ivalues};
    ns = NULL;
    vs = NULL;
    poly = NULL;
    point = NULL;
    answer = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &nv, sizeof nv, &ns) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &vv, sizeof vv, &vs) == MESH_OK);
    iv[0] = ns;
    iv[1] = vs;
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_call_specialist(ctx, "S40", &interpolation, iv, 2, &policy, &poly) == MESH_OK);
    MeshInterval ipoint = {3, 3};
    assert(mesh_value_import(ctx, "scalar.interval@1", &ipoint, sizeof ipoint, &point) == MESH_OK);
    ev[0] = poly;
    ev[1] = point;
    assert(mesh_call_specialist(ctx, "S40", &evaluate, ev, 2, &policy, &answer) == MESH_OK);
    MeshInterval enclosure;
    assert(mesh_value_get_interval(ctx, answer, &enclosure) == MESH_OK && enclosure.lower <= 16 &&
           enclosure.upper >= 16);
    mesh_value_release(answer);
    mesh_value_release(point);
    mesh_value_release(poly);
    mesh_value_release(ns);
    mesh_value_release(vs);
    inode[1].interval = (MeshInterval){0, 1};
    ns = NULL;
    vs = NULL;
    poly = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &nv, sizeof nv, &ns) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &vv, sizeof vv, &vs) == MESH_OK);
    iv[0] = ns;
    iv[1] = vs;
    assert(mesh_call_specialist(ctx, "S40", &interpolation, iv, 2, &policy, &poly) != MESH_OK);
    mesh_value_release(ns);
    mesh_value_release(vs);
    MeshNumberInput ru[] = {{.numerator = {1, 1, &one_i}}, {.numerator = {1, 1, &two_i}}};
    MeshNumberInput rv[] = {{.numerator = {1, 1, &one_i}}, {.numerator = {1, 1, &one_i}}};
    MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 2, 2, 1, ru, rv, ru, {.numerator = {1, 1, &one_i}}};
    MeshValue *rd = NULL, *weights = NULL, *objective = NULL;
    MeshRequest solve = {"optimization.ridge_solve", NULL, 0};
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &rd) == MESH_OK);
    const MeshValue *rdin[] = {rd};
    assert(mesh_call_specialist(ctx, "S50", &solve, rdin, 1, NULL, &weights) == MESH_OK);
    MeshAttr idx = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshRequest get = {"vector.entry", &idx, 1};
    const MeshValue *wi[] = {weights};
    MeshValue *w0 = NULL;
    MeshBlob text = {0};
    assert(mesh_call(ctx, &get, wi, 1, NULL, &w0) == MESH_OK);
    assert(mesh_value_export(ctx, w0, "text/canonical", NULL, 0, &text) == MESH_OK &&
           !strcmp(text.data, "5/11"));
    mesh_blob_release(ctx, &text);
    mesh_value_release(w0);
    MeshRequest loss = {"optimization.loss", NULL, 0};
    const MeshValue *li[] = {rd, weights};
    assert(mesh_call_specialist(ctx, "S50", &loss, li, 2, NULL, &objective) == MESH_OK);
    assert(mesh_value_export(ctx, objective, "text/canonical", NULL, 0, &text) == MESH_OK &&
           !strcmp(text.data, "5/11"));
    mesh_blob_release(ctx, &text);
    mesh_value_release(objective);
    mesh_value_release(weights);
    mesh_value_release(rd);
    MeshNumberInput iu[] = {{.interval = {1, 1}}, {.interval = {2, 2}}},
                    ivv[] = {{.interval = {1, 1}}, {.interval = {1, 1}}};
    MeshRidgeDesignInput idesign = {MESH_DOMAIN_INTERVAL, 2, 2, 1, iu, ivv, iu, {.interval = {1, 1}}};
    rd = NULL;
    weights = NULL;
    objective = NULL;
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &idesign, sizeof idesign, &rd) == MESH_OK);
    rdin[0] = rd;
    assert(mesh_call_specialist(ctx, "S50", &solve, rdin, 1, &policy, &weights) == MESH_OK);
    wi[0] = weights;
    w0 = NULL;
    assert(mesh_call(ctx, &get, wi, 1, &policy, &w0) == MESH_OK);
    assert(mesh_value_get_interval(ctx, w0, &enclosure) == MESH_OK && enclosure.lower <= 5.0 / 11 &&
           enclosure.upper >= 5.0 / 11);
    mesh_value_release(w0);
    li[0] = rd;
    li[1] = weights;
    assert(mesh_call_specialist(ctx, "S50", &loss, li, 2, &policy, &objective) == MESH_OK);
    assert(mesh_value_get_interval(ctx, objective, &enclosure) == MESH_OK && enclosure.lower <= 5.0 / 11 &&
           enclosure.upper >= 5.0 / 11);
    mesh_value_release(objective);
    mesh_value_release(weights);
    mesh_value_release(rd);
    MeshNumberInput ident[] = {{.numerator = {1, 1, &one_i}},
                               {.numerator = {0, 0, NULL}},
                               {.numerator = {0, 0, NULL}},
                               {.numerator = {1, 1, &one_i}}};
    MeshRidgeDesignInput design2 = {MESH_DOMAIN_Q, 2,     2,  2,
                                    ident,         ident, ru, {.numerator = {1, 1, &one_i}}};
    rd = NULL;
    weights = NULL;
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design2, sizeof design2, &rd) == MESH_OK);
    rdin[0] = rd;
    assert(mesh_call_specialist(ctx, "S50", &solve, rdin, 1, NULL, &weights) == MESH_OK);
    wi[0] = weights;
    w0 = NULL;
    assert(mesh_call(ctx, &get, wi, 1, NULL, &w0) == MESH_OK);
    assert(mesh_value_export(ctx, w0, "text/canonical", NULL, 0, &text) == MESH_OK &&
           !strcmp(text.data, "1/2"));
    mesh_blob_release(ctx, &text);
    mesh_value_release(w0);
    idx.as.u64 = 1;
    w0 = NULL;
    assert(mesh_call(ctx, &get, wi, 1, NULL, &w0) == MESH_OK);
    assert(mesh_value_get_i64(ctx, w0, &got) == MESH_OK && got == 1);
    mesh_value_release(w0);
    mesh_value_release(weights);
    mesh_value_release(rd);
    design.lambda = (MeshNumberInput){0};
    rd = NULL;
    assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &rd) ==
           MESH_GUARANTEE);
    MeshNumberInput wu[] = {{.numerator = {1, 1, &one_i}}, {.numerator = {0, 0, NULL}}};
    MeshNumberInput wf[] = {{.numerator = {1, 1, &three_i}}, {.numerator = {1, 1, &four_i}}};
    MeshNumberInput wc = {.numerator = {1, 1, &two_i}};
    MeshWoodburyInput wood = {MESH_DOMAIN_Q, 2, 1, ident, wu, wu, &wc, wf, wu, wf};
    MeshValue *wd = NULL, *solution = NULL, *obs = NULL, *measurement = NULL;
    assert(mesh_value_import(ctx, "system.woodbury@1", &wood, sizeof wood, &wd) == MESH_OK);
    MeshRequest updated = {"system.solve_updated", NULL, 0}, observe = {"system.observe", NULL, 0};
    const MeshValue *wdin[] = {wd};
    assert(mesh_call_specialist(ctx, "S28", &updated, wdin, 1, NULL, &solution) == MESH_OK);
    wi[0] = solution;
    idx.as.u64 = 0;
    w0 = NULL;
    assert(mesh_call(ctx, &get, wi, 1, NULL, &w0) == MESH_OK &&
           mesh_value_get_i64(ctx, w0, &got) == MESH_OK && got == 1);
    mesh_value_release(w0);
    idx.as.u64 = 1;
    w0 = NULL;
    assert(mesh_call(ctx, &get, wi, 1, NULL, &w0) == MESH_OK &&
           mesh_value_get_i64(ctx, w0, &got) == MESH_OK && got == 4);
    mesh_value_release(w0);
    MeshNumericVectorInput observation = {MESH_DOMAIN_Q, 2, NULL, rv};
    assert(mesh_value_import(ctx, "vector.number@1", &observation, sizeof observation, &obs) == MESH_OK);
    const MeshValue *obsi[] = {wd, obs};
    assert(mesh_call_specialist(ctx, "S28", &observe, obsi, 2, NULL, &measurement) == MESH_OK);
    assert(mesh_value_get_i64(ctx, measurement, &got) == MESH_OK && got == 5);
    mesh_value_release(measurement);
    mesh_value_release(obs);
    mesh_value_release(solution);
    mesh_value_release(wd);
    wd = NULL;
    solution = NULL;
    obs = NULL;
    measurement = NULL;
    assert(mesh_value_import(ctx, "system.woodbury@1/enclosed-input", &wood, sizeof wood, &wd) == MESH_OK);
    wdin[0] = wd;
    assert(mesh_call_specialist(ctx, "S28", &updated, wdin, 1, &policy, &solution) == MESH_OK);
    wi[0] = solution;
    idx.as.u64 = 0;
    w0 = NULL;
    assert(mesh_call(ctx, &get, wi, 1, &policy, &w0) == MESH_OK);
    assert(mesh_value_get_interval(ctx, w0, &enclosure) == MESH_OK && enclosure.lower <= 1 &&
           enclosure.upper >= 1);
    mesh_value_release(w0);
    observation.domain = MESH_DOMAIN_INTERVAL;
    observation.entries = ivv;
    assert(mesh_value_import(ctx, "vector.number@1", &observation, sizeof observation, &obs) == MESH_OK);
    obsi[0] = wd;
    obsi[1] = obs;
    assert(mesh_call_specialist(ctx, "S28", &observe, obsi, 2, &policy, &measurement) == MESH_OK);
    assert(mesh_value_get_interval(ctx, measurement, &enclosure) == MESH_OK && enclosure.lower <= 5 &&
           enclosure.upper >= 5);
    mesh_value_release(measurement);
    mesh_value_release(obs);
    mesh_value_release(solution);
    mesh_value_release(wd);
    wc.numerator.sign = -1;
    wc.numerator.limbs = &one_i;
    wd = NULL;
    solution = NULL;
    assert(mesh_value_import(ctx, "system.woodbury@1", &wood, sizeof wood, &wd) == MESH_OK);
    wdin[0] = wd;
    assert(mesh_call_specialist(ctx, "S28", &updated, wdin, 1, NULL, &solution) == MESH_GUARANTEE);
    mesh_value_release(wd);
    wc.numerator.sign = 1;
    wc.numerator.limbs = &two_i;
    MeshNumberInput zeros[4] = {0};
    wood.a0 = zeros;
    wood.u = zeros;
    wood.v = zeros;
    wood.f = zeros;
    wood.w = zeros;
    wood.x0 = zeros;
    wd = NULL;
    assert(mesh_value_import(ctx, "system.woodbury@1", &wood, sizeof wood, &wd) == MESH_GUARANTEE);
    mesh_value_release(x);
    mesh_value_release(y);
    mesh_value_release(z);
    mesh_value_release(t);
    mesh_value_release(u);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
