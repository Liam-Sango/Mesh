#include <mesh/formats/expression.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *import(MeshContext *ctx, const char *format, const void *data, size_t size)
{
    MeshValue *out = NULL;
    assert(mesh_value_import(ctx, format, data, size, &out) == MESH_OK);
    return out;
}

static MeshValue *call(MeshContext *ctx, const char *operation, const MeshValue *a, const MeshValue *b,
                       const MeshValue *c)
{
    const MeshRequest request = {.operation_id = operation};
    const MeshValue *inputs[] = {a, b, c};
    MeshValue *out = NULL;
    MeshApiStatus status = mesh_call(ctx, &request, inputs, c ? 3 : 2, NULL, &out);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", operation, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    return out;
}

static int64_t entry(MeshContext *ctx, const MeshValue *data, uint64_t index)
{
    const MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = index};
    const MeshRequest get = {"vector.entry", &at, 1};
    const MeshValue *args[] = {data};
    MeshValue *number = NULL;
    assert(mesh_call(ctx, &get, args, 1, NULL, &number) == MESH_OK);
    int64_t result;
    assert(mesh_value_get_i64(ctx, number, &result) == MESH_OK);
    mesh_value_release(number);
    return result;
}

static void expect_rational(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void expect_vector(MeshContext *ctx, const MeshValue *vector, const char *first, const char *second)
{
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64};
    const MeshRequest get = {"vector.entry", &index, 1};
    const char *expected[] = {first, second};
    const MeshValue *args[] = {vector};
    for (uint64_t i = 0; i < 2; ++i) {
        index.as.u64 = i;
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &get, args, 1, NULL, &entry) == MESH_OK);
        expect_rational(ctx, entry, expected[i]);
        mesh_value_release(entry);
    }
}

static void check_rational_division(void)
{
    const uint32_t one = 1, two = 2, three = 3, five = 5;
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_POWER, .left = 0, .exponent = -2},
        {.op = MESH_EXPR_SUBTRACT, .left = 1, .right = 0},
        {.op = MESH_EXPR_DIVIDE, .left = 2, .right = 3},
    };
    const MeshExpressionInput expression = {MESH_DOMAIN_Q, 2, 5, 4, NULL, nodes};
    const MeshNumberInput x[] = {
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &three}},
        {.numerator = {1, 1, &five}, .denominator = {1, 1, &three}},
    };
    const MeshNumberInput dx[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {-1, 1, &two}},
    };
    const MeshNumberInput seed = {.numerator = {-1, 1, &two}, .denominator = {1, 1, &three}};
    const MeshNumericVectorInput point = {MESH_DOMAIN_Q, 2, NULL, x};
    const MeshNumericVectorInput direction = {MESH_DOMAIN_Q, 2, NULL, dx};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *program = import(ctx, "expression.dag@1", &expression, sizeof expression);
    MeshValue *position = import(ctx, "vector.number@1", &point, sizeof point);
    MeshValue *tangent = import(ctx, "vector.number@1", &direction, sizeof direction);
    MeshValue *adjoint = import(ctx, "scalar.rational@1", &seed, sizeof seed);

    /* x^-2/(y-x) at (2/3, 5/3) has gradient (-9/2, -9/4). */
    MeshValue *value = call(ctx, "expression.evaluate", program, position, NULL);
    expect_rational(ctx, value, "9/4");
    MeshValue *dual = call(ctx, "calculus.directional_derivative", program, position, tangent);
    MeshValue *derivative = NULL;
    assert(mesh_tuple_get(ctx, dual, 1, &derivative) == MESH_OK);
    expect_rational(ctx, derivative, "9/4");
    MeshValue *gradient = call(ctx, "calculus.gradient", program, position, NULL);
    expect_vector(ctx, gradient, "-9/2", "-9/4");
    MeshValue *vjp = call(ctx, "calculus.vjp", program, position, adjoint);
    expect_vector(ctx, vjp, "3", "3/2");

    const MeshNumberInput same[] = {x[0], x[0]};
    const MeshNumericVectorInput pole = {MESH_DOMAIN_Q, 2, NULL, same};
    MeshValue *bad = import(ctx, "vector.number@1", &pole, sizeof pole);
    const MeshRequest request = {.operation_id = "calculus.gradient"};
    const MeshValue *args[] = {program, bad};
    MeshValue *untouched = value;
    assert(mesh_call_specialist(ctx, "S46", &request, args, 2, NULL, &untouched) == MESH_INVALID);
    assert(untouched == value);

    mesh_value_release(bad);
    mesh_value_release(vjp);
    mesh_value_release(gradient);
    mesh_value_release(derivative);
    mesh_value_release(dual);
    mesh_value_release(value);
    mesh_value_release(adjoint);
    mesh_value_release(tangent);
    mesh_value_release(position);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_ad(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 16;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint64_t ids[] = {9, 12};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput c1 = {.numerator = {1, 1, &one}}, c2 = {.numerator = {1, 1, &two}},
                          c3 = {.numerator = {1, 1, &three}}, zero = {0};
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1},
        {.op = MESH_EXPR_POWER, .left = 0, .exponent = 2},
        {.op = MESH_EXPR_ADD, .left = 2, .right = 3},
        {.op = MESH_EXPR_CONSTANT, .constant = zero},
        {.op = MESH_EXPR_DIVIDE, .left = 0, .right = 5},
    };
    const MeshExpressionInput input = {MESH_DOMAIN_Q, 2, 7, 4, ids, nodes};
    const MeshNumberInput point[] = {c2, c3}, seed[] = {c1, zero};
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 2, ids, point},
                                 direction = {MESH_DOMAIN_Q, 2, ids, seed};
    MeshValue *program = import(ctx, "expression.dag@1", &input, sizeof input);
    MeshValue *position = import(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *tangent = import(ctx, "vector.number@1", &direction, sizeof direction);
    MeshValue *adjoint = import(ctx, "scalar.rational@1", &c3, sizeof c3);
    MeshValue *value = call(ctx, "expression.evaluate", program, position, NULL);
    int64_t result;
    assert(mesh_value_get_i64(ctx, value, &result) == MESH_OK && result == 10);
    MeshValue *dual = call(ctx, "calculus.directional_derivative", program, position, tangent);
    MeshValue *child = NULL;
    assert(mesh_tuple_get(ctx, dual, 1, &child) == MESH_OK);
    assert(mesh_value_get_i64(ctx, child, &result) == MESH_OK && result == 7);
    MeshValue *gradient = call(ctx, "calculus.gradient", program, position, NULL);
    assert(entry(ctx, gradient, 0) == 7 && entry(ctx, gradient, 1) == 2);
    MeshValue *vjp = call(ctx, "calculus.vjp", program, position, adjoint);
    assert(entry(ctx, vjp, 0) == 21 && entry(ctx, vjp, 1) == 6);
    mesh_value_release(vjp);
    mesh_value_release(gradient);
    mesh_value_release(child);
    mesh_value_release(dual);
    mesh_value_release(value);

    const MeshExpressionNode shared[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_ADD, .left = 0, .right = 0},
        {.op = MESH_EXPR_POWER, .left = 1, .exponent = 2},
    };
    const MeshExpressionInput fanout = {MESH_DOMAIN_Q, 2, 3, 2, ids, shared};
    MeshValue *shared_program = import(ctx, "expression.dag@1", &fanout, sizeof fanout);
    gradient = call(ctx, "calculus.gradient", shared_program, position, NULL);
    assert(entry(ctx, gradient, 0) == 16 && entry(ctx, gradient, 1) == 0);
    mesh_value_release(gradient);
    mesh_value_release(shared_program);
    mesh_value_release(adjoint);
    mesh_value_release(tangent);
    mesh_value_release(position);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_interval(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_POWER, .left = 0, .exponent = -1},
    };
    const MeshExpressionInput input = {MESH_DOMAIN_INTERVAL, 1, 2, 1, NULL, nodes};
    MeshValue *program = import(ctx, "expression.dag@1", &input, sizeof input);
    MeshNumberInput interval = {.interval = {2, 2}};
    const MeshNumericVectorInput x = {MESH_DOMAIN_INTERVAL, 1, NULL, &interval};
    MeshValue *point = import(ctx, "vector.number@1", &x, sizeof x);
    const MeshRequest eval = {.operation_id = "expression.evaluate"};
    const MeshValue *args[] = {program, point};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *value = NULL;
    assert(mesh_call(ctx, &eval, args, 2, &policy, &value) == MESH_OK);
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
    assert(result.lower <= 0.5 && result.upper >= 0.5);
    mesh_value_release(value);
    mesh_value_release(point);
    interval.interval = (MeshInterval){-1, 1};
    point = import(ctx, "vector.number@1", &x, sizeof x);
    const MeshValue *bad[] = {program, point};
    value = point;
    assert(mesh_call(ctx, &eval, bad, 2, &policy, &value) == MESH_GUARANTEE);
    assert(value == point);
    mesh_value_release(point);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void fixed_work(void)
{
    const int64_t powers[] = {1, 16, 1000000, INT64_MAX};
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 1, NULL, &unit};
    size_t charged = 0, peak = 0;
    for (size_t i = 0; i < sizeof powers / sizeof powers[0]; ++i) {
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        const MeshExpressionNode nodes[] = {
            {.op = MESH_EXPR_INPUT, .slot = 0},
            {.op = MESH_EXPR_POWER, .left = 0, .exponent = powers[i]},
        };
        const MeshExpressionInput code = {MESH_DOMAIN_Q, 1, 2, 1, NULL, nodes};
        MeshValue *dag = import(ctx, "expression.dag@1", &code, sizeof code);
        MeshValue *point = import(ctx, "vector.number@1", &x, sizeof x);
        const size_t before = mesh_context_usage(ctx).charged_work;
        MeshValue *gradient = call(ctx, "calculus.gradient", dag, point, NULL);
        const MeshAccounting usage = mesh_context_usage(ctx);
        if (i == 0) {
            charged = usage.charged_work - before;
            peak = usage.peak_bytes;
        }
        assert(usage.charged_work - before == charged && usage.peak_bytes == peak);
        assert(entry(ctx, gradient, 0) == powers[i]);
        mesh_value_release(gradient);
        mesh_value_release(point);
        mesh_value_release(dag);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("AD unit-power sweep: %zu work, %zu peak bytes through INT64_MAX exponent.\n", charged, peak);
}

typedef struct { const char *pin; MeshRequest request; size_t operands; } ExprRegistration;
enum { expr_eval, expr_forward, expr_gradient, expr_vjp_q, expr_vjp_interval };
static const ExprRegistration registrations[] = {
    {"S45.expression.evaluate.v1", {"expression.evaluate", NULL, 0}, 2},
    {"S45.expression.forward.v1", {"calculus.directional_derivative", NULL, 0}, 3},
    {"S46.expression.gradient.v1", {"calculus.gradient", NULL, 0}, 2},
    {"S46.expression.vjp.v1", {"calculus.vjp", NULL, 0}, 3},
    {"S46.expression.vjp.interval.v1", {"calculus.vjp", NULL, 0}, 3},
};

static MeshApiStatus expr_call(MeshContext *ctx, const ExprRegistration *route, const MeshPolicy *policy,
                               const MeshValue *const *args, MeshValue **result)
{
    return mesh_call_specialist(ctx, route->pin, &route->request, args, route->operands, policy, result);
}

static MeshValue *expr_result(MeshContext *ctx, size_t operation, const MeshPolicy *policy,
                              const MeshValue *const *args)
{
    MeshValue *out = NULL;
    const ExprRegistration *route = &registrations[operation];
    const MeshApiStatus status = expr_call(ctx, route, policy, args, &out);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", route->pin, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK && out != NULL);
    return out;
}

static void expr_reject(MeshContext *ctx, const ExprRegistration *route, const MeshPolicy *policy,
                        const MeshValue *const *args, MeshValue *sentinel, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = sentinel;
    const MeshApiStatus status = expr_call(ctx, route, policy, args, &out);
    if (status != expected)
        fprintf(stderr, "%s wanted %s, got %s\n", route->pin, mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && out == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static MeshValue *expr_vector_entry(MeshContext *ctx, const MeshValue *vector, size_t index, const MeshPolicy *policy)
{
    const MeshAttr attr = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = index};
    const MeshRequest request = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {vector};
    MeshValue *out = NULL;
    assert(mesh_call(ctx, &request, args, 1, policy, &out) == MESH_OK);
    return out;
}

static MeshInterval expr_enclosure(MeshContext *ctx, const MeshValue *value)
{
    MeshInterval result;
    assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
    assert(isfinite(result.lower) && isfinite(result.upper) && result.lower <= result.upper);
    return result;
}

static void expect_contains(MeshInterval box, long double value)
{
    assert(box.lower <= value && value <= box.upper);
}

static void extreme_interval_division(void)
{
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0}, {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_DIVIDE, .left = 0, .right = 1},
    };
    const MeshExpressionInput program_input = {MESH_DOMAIN_INTERVAL, 2, 3, 2, NULL, nodes};
    const MeshNumberInput direction_values[] = {{.interval = {0, 0}}, {.interval = {1, 1}}};
    const MeshNumericVectorInput direction_input = {MESH_DOMAIN_INTERVAL, 2, NULL, direction_values};
    const MeshInterval seed_input = {-2, -2};
    const double numerators[] = {0x1p-620, 0x1p620}, denominators[] = {0x1p-600, 0x1p600};
    const double values[] = {0x1p-20, 0x1p20}, dx[] = {0x1p600, 0x1p-600}, dy[] = {-0x1p580, -0x1p-580};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *program = import(ctx, "expression.dag@1", &program_input, sizeof program_input);
    MeshValue *direction = import(ctx, "vector.number@1", &direction_input, sizeof direction_input);
    MeshValue *seed = import(ctx, "scalar.interval@1", &seed_input, sizeof seed_input);
    for (size_t i = 0; i < 2; ++i) {
        const MeshNumberInput entries[] = {{.interval = {numerators[i], numerators[i]}},
                                           {.interval = {denominators[i], denominators[i]}}};
        const MeshNumericVectorInput point_input = {MESH_DOMAIN_INTERVAL, 2, NULL, entries};
        MeshValue *point = import(ctx, "vector.number@1", &point_input, sizeof point_input);
        const MeshValue *args[] = {program, point, direction};
        MeshValue *value = expr_result(ctx, expr_eval, &policy, args);
        expect_contains(expr_enclosure(ctx, value), values[i]);
        mesh_value_release(value);
        MeshValue *gradient = expr_result(ctx, expr_gradient, &policy, args);
        for (size_t slot = 0; slot < 2; ++slot) {
            value = expr_vector_entry(ctx, gradient, slot, &policy);
            expect_contains(expr_enclosure(ctx, value), slot ? dy[i] : dx[i]);
            mesh_value_release(value);
        }
        mesh_value_release(gradient);
        MeshValue *dual = expr_result(ctx, expr_forward, &policy, args);
        assert(mesh_tuple_get(ctx, dual, 1, &value) == MESH_OK);
        expect_contains(expr_enclosure(ctx, value), dy[i]);
        mesh_value_release(value);
        mesh_value_release(dual);
        args[2] = seed;
        MeshValue *vjp = expr_result(ctx, expr_vjp_interval, &policy, args);
        for (size_t slot = 0; slot < 2; ++slot) {
            value = expr_vector_entry(ctx, vjp, slot, &policy);
            expect_contains(expr_enclosure(ctx, value), -2 * (slot ? dy[i] : dx[i]));
            mesh_value_release(value);
        }
        mesh_value_release(vjp);
        mesh_value_release(point);
    }
    mesh_value_release(seed);
    mesh_value_release(direction);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static const uint64_t oracle_labels[] = {41, 3};

static MeshValue *oracle_expression(MeshContext *ctx, MeshDomain domain)
{
    uint32_t one = 1;
    const MeshNumberInput constant = {.numerator = {1, 1, &one}, .interval = {1, 1}};
    uint64_t labels[] = {oracle_labels[0], oracle_labels[1]};
    /* (xy + 1)^2/(y - x) + x^-2 - y^0, with two nodes for x, one shared
     * intermediate on both product edges, and an unused division by zero. */
    MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_INPUT, .slot = 1},
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1},
        {.op = MESH_EXPR_CONSTANT, .constant = constant},
        {.op = MESH_EXPR_ADD, .left = 3, .right = 4},
        {.op = MESH_EXPR_MULTIPLY, .left = 5, .right = 5},
        {.op = MESH_EXPR_SUBTRACT, .left = 1, .right = 2},
        {.op = MESH_EXPR_DIVIDE, .left = 6, .right = 7},
        {.op = MESH_EXPR_POWER, .left = 0, .exponent = -2},
        {.op = MESH_EXPR_POWER, .left = 1, .exponent = 0},
        {.op = MESH_EXPR_ADD, .left = 8, .right = 9},
        {.op = MESH_EXPR_SUBTRACT, .left = 11, .right = 10},
        {.op = MESH_EXPR_CONSTANT},
        {.op = MESH_EXPR_DIVIDE, .left = 1, .right = 13},
    };
    const MeshExpressionInput specification = {domain, 2, sizeof nodes / sizeof nodes[0], 12, labels, nodes};
    MeshValue *program = import(ctx, "expression.dag@1", &specification, sizeof specification);
    one = 2;
    labels[0] = 2;
    nodes[4].constant.interval = (MeshInterval){2, 2};
    nodes[8].op = MESH_EXPR_MULTIPLY;
    return program;
}

static void expect_labels(const MeshValue *vector, const uint64_t *ids, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        MeshAxisGroup group;
        assert(mesh_value_axis_group(vector, "domain", i, &group) == MESH_OK && group.id_base == ids[i]);
    }
    MeshAxisGroup marker = {9, 8, 7};
    assert(mesh_value_axis_group(vector, "domain", count, &marker) == MESH_RANGE && marker.id_base == 9);
}

static void exact_expression_oracles(void)
{
    enum { values = 5, outputs = 6 };
    const struct {
        int numerator[values];
        uint32_t denominator[values];
        const char *expected[outputs];
    } fixtures[] = {
        {{2, 5, -1, 3, -2}, {3, 3, 2, 4, 3}, {"1849/324", "-2335/648", "1537/324", "-133/81", "-1537/486", "266/243"}},
        {{-1, 3, 1, -1, 3}, {2, 2, 4, 2, 2}, {"97/32", "1067/256", "1049/64", "-9/64", "3147/128", "-27/128"}},
        {{3, 2, 0, 0, 0}, {2, 1, 1, 1, 1}, {"283/9", "0", "2576/27", "-40", "0", "0"}},
    };
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *program = oracle_expression(ctx, MESH_DOMAIN_Q);
    expect_labels(program, oracle_labels, 2);
    for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; ++i) {
        MeshNumberInput entries[values];
        uint32_t magnitude[values];
        for (size_t j = 0; j < values; ++j) {
            const int num = fixtures[i].numerator[j], sign = (num > 0) - (num < 0);
            magnitude[j] = (uint32_t)(sign * num);
            entries[j] = (MeshNumberInput){.numerator = {sign, num != 0, num ? &magnitude[j] : NULL},
                                           .denominator = {1, 1, &fixtures[i].denominator[j]}};
        }
        const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 2, oracle_labels, entries},
                                     dx = {MESH_DOMAIN_Q, 2, oracle_labels, entries + 2};
        MeshValue *point = import(ctx, "vector.number@1", &x, sizeof x);
        MeshValue *tangent = import(ctx, "vector.number@1", &dx, sizeof dx);
        MeshValue *seed = import(ctx, "scalar.rational@1", &entries[4], sizeof entries[4]);
        const MeshValue *args[] = {program, point, tangent};
        const char *const *expected = fixtures[i].expected;
        MeshValue *value = expr_result(ctx, expr_eval, NULL, args);
        expect_rational(ctx, value, expected[0]);
        mesh_value_release(value);
        MeshValue *pair = expr_result(ctx, expr_forward, NULL, args);
        for (size_t j = 0; j < 2; ++j) {
            assert(mesh_tuple_get(ctx, pair, j, &value) == MESH_OK);
            expect_rational(ctx, value, expected[j]);
            mesh_value_release(value);
        }
        mesh_value_release(pair);
        MeshValue *gradient = expr_result(ctx, expr_gradient, NULL, args);
        expect_labels(gradient, oracle_labels, 2);
        expect_vector(ctx, gradient, expected[2], expected[3]);
        mesh_value_release(gradient);
        args[2] = seed;
        MeshValue *vjp = expr_result(ctx, expr_vjp_q, NULL, args);
        expect_labels(vjp, oracle_labels, 2);
        expect_vector(ctx, vjp, expected[4], expected[5]);
        mesh_value_release(vjp);
        mesh_value_release(seed);
        mesh_value_release(tangent);
        mesh_value_release(point);
    }
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S45.expression.evaluate.v1 inputs=4,4 domain=4 case=exact-rational-expressions checks=3");
    puts("registration_oracle S45.expression.forward.v1 inputs=4,4,4 domain=4 case=exact-rational-directional checks=6");
    puts("registration_oracle S46.expression.gradient.v1 inputs=4,4 domain=4 case=exact-rational-gradient checks=6");
    puts("registration_oracle S46.expression.vjp.v1 inputs=4,4,4 domain=4 case=exact-rational-vjp checks=6");
}

static void expect_fraction_enclosed(MeshInterval interval, int64_t numerator, int64_t denominator)
{
    /* The integers fit in binary64. The sign of each fused residual
     * compares one endpoint directly to the rational oracle. */
    assert(fma(interval.lower, (double)denominator, -(double)numerator) <= 0);
    assert(fma(interval.upper, (double)denominator, -(double)numerator) >= 0);
}

static void interval_expression_oracles(void)
{
    const MeshNumberInput position[] = {{.interval = {2, 2.5}}, {.interval = {4, 4.5}}},
                          tangent[] = {{.interval = {-0.75, -0.5}}, {.interval = {0.5, 1}}};
    const MeshNumericVectorInput x = {MESH_DOMAIN_INTERVAL, 2, oracle_labels, position},
                                 dx = {MESH_DOMAIN_INTERVAL, 2, oracle_labels, tangent};
    const MeshInterval seed = {-1.5, -0.5};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *program = oracle_expression(ctx, MESH_DOMAIN_INTERVAL);
    MeshValue *point = import(ctx, "vector.number@1", &x, sizeof x);
    MeshValue *direction = import(ctx, "vector.number@1", &dx, sizeof dx);
    MeshValue *cotangent = import(ctx, "scalar.interval@1", &seed, sizeof seed);
    const MeshValue *args[] = {program, point, direction};
    MeshValue *value = expr_result(ctx, expr_eval, &policy, args);
    const MeshInterval primal = expr_enclosure(ctx, value);
    mesh_value_release(value);
    MeshValue *pair = expr_result(ctx, expr_forward, &policy, args);
    assert(mesh_tuple_get(ctx, pair, 0, &value) == MESH_OK);
    const MeshInterval forward_value = expr_enclosure(ctx, value);
    mesh_value_release(value);
    assert(mesh_tuple_get(ctx, pair, 1, &value) == MESH_OK);
    const MeshInterval forward = expr_enclosure(ctx, value);
    mesh_value_release(pair);
    mesh_value_release(value);
    MeshValue *gradient = expr_result(ctx, expr_gradient, &policy, args);
    args[2] = cotangent;
    MeshValue *vjp = expr_result(ctx, expr_vjp_interval, &policy, args);
    expect_labels(gradient, oracle_labels, 2);
    expect_labels(vjp, oracle_labels, 2);
    MeshInterval partial[2], product[2];
    for (size_t i = 0; i < 2; ++i) {
        value = expr_vector_entry(ctx, gradient, i, &policy);
        partial[i] = expr_enclosure(ctx, value);
        mesh_value_release(value);
        value = expr_vector_entry(ctx, vjp, i, &policy);
        product[i] = expr_enclosure(ctx, value);
        mesh_value_release(value);
    }
    for (int64_t a = 8; a <= 10; ++a)
        for (int64_t b = 16; b <= 18; ++b) {
            /* With x=a/4 and y=b/4, use a common denominator for
             * (xy+1)^2/(y-x) + 1/x^2 - 1 and its two derivatives. */
            const int64_t h = a * b + 16, d = b - a, cube = a * a * a;
            const int64_t denominator = 64 * d * d * cube;
            const int64_t want = h * h * d * cube + 1024 * d * d * a - denominator;
            const int64_t grad_x = 8 * h * b * d * cube + 4 * h * h * cube - 8192 * d * d;
            const int64_t grad_y = 8 * h * a * d * cube - 4 * h * h * cube;
            expect_fraction_enclosed(primal, want, denominator);
            expect_fraction_enclosed(forward_value, want, denominator);
            expect_fraction_enclosed(partial[0], grad_x, denominator);
            expect_fraction_enclosed(partial[1], grad_y, denominator);
            for (int64_t u = -3; u <= -2; ++u)
                for (int64_t v = 1; v <= 2; ++v)
                    expect_fraction_enclosed(forward, u * grad_x + 2 * v * grad_y, 4 * denominator);
            expect_fraction_enclosed(product[0], -3 * grad_x, 2 * denominator);
            expect_fraction_enclosed(product[0], -grad_x, 2 * denominator);
            expect_fraction_enclosed(product[1], -3 * grad_y, 2 * denominator);
            expect_fraction_enclosed(product[1], -grad_y, 2 * denominator);
        }
    mesh_value_release(vjp);
    mesh_value_release(gradient);
    mesh_value_release(cotangent);
    mesh_value_release(direction);
    mesh_value_release(point);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S45.expression.evaluate.v1 inputs=7,7 domain=7 case=exact-rational-corners checks=9");
    puts("registration_oracle S45.expression.forward.v1 inputs=7,7,7 domain=7 case=exact-rational-corners checks=45");
    puts("registration_oracle S46.expression.gradient.v1 inputs=7,7 domain=7 case=exact-rational-corners checks=18");
    puts("registration_oracle S46.expression.vjp.interval.v1 inputs=7,7,7 domain=7 case=exact-rational-corners checks=36");
}

static void expr_bad_import(MeshContext *ctx, const char *format, const void *input, size_t bytes,
                            MeshValue *sentinel, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = sentinel;
    const MeshApiStatus status = mesh_value_import(ctx, format, input, bytes, &out);
    assert(status == expected && out == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static void expression_guards(void)
{
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshValue *program = oracle_expression(ctx, MESH_DOMAIN_Q);
    const uint32_t one = 1, two = 2;
    const MeshNumberInput sample[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}}};
    const uint64_t repeated[] = {41, 41}, ordered_wrong[] = {3, 41};
    const MeshExpressionNode invalid[] = {{.op = MESH_EXPR_INPUT, .slot = 2},
                                          {.op = MESH_EXPR_ADD, .left = 0, .right = 0},
                                          {.op = (MeshExpressionOp)9}};
    MeshExpressionInput broken = {MESH_DOMAIN_Q, 2, 1, 0, oracle_labels, invalid};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        broken.nodes = invalid + i;
        expr_bad_import(ctx, "expression.dag@1", &broken, sizeof broken, program, MESH_INVALID);
    }
    const MeshExpressionNode constant = {.op = MESH_EXPR_CONSTANT, .constant = sample[0]};
    broken.nodes = &constant;
    broken.root = 1;
    expr_bad_import(ctx, "expression.dag@1", &broken, sizeof broken, program, MESH_INVALID);
    broken.root = 0;
    broken.input_ids = repeated;
    expr_bad_import(ctx, "expression.dag@1", &broken, sizeof broken, program, MESH_INVALID);
    broken.input_ids = oracle_labels;
    broken.domain = MESH_DOMAIN_Z;
    expr_bad_import(ctx, "expression.dag@1", &broken, sizeof broken, program, MESH_INVALID);
    broken.domain = MESH_DOMAIN_Q;
    broken.node_count = 0;
    expr_bad_import(ctx, "expression.dag@1", &broken, sizeof broken, program, MESH_INVALID);
    broken.node_count = SIZE_MAX;
    expr_bad_import(ctx, "expression.dag@1", &broken, sizeof broken, program, MESH_BUDGET);

    const MeshNumericVectorInput normal = {MESH_DOMAIN_Q, 2, oracle_labels, sample},
                                 wrong = {MESH_DOMAIN_Q, 2, ordered_wrong, sample},
                                 short_input = {MESH_DOMAIN_Q, 1, oracle_labels, sample};
    const MeshNumberInput both[] = {sample[0], sample[0]};
    const MeshNumericVectorInput pole = {MESH_DOMAIN_Q, 2, oracle_labels, both};
    MeshValue *point = import(ctx, "vector.number@1", &normal, sizeof normal);
    MeshValue *mislabeled = import(ctx, "vector.number@1", &wrong, sizeof wrong);
    MeshValue *short_point = import(ctx, "vector.number@1", &short_input, sizeof short_input);
    MeshValue *singular = import(ctx, "vector.number@1", &pole, sizeof pole);
    MeshValue *seed = import(ctx, "scalar.rational@1", &sample[0], sizeof sample[0]);
    MeshValue *foreign_model = oracle_expression(foreign, MESH_DOMAIN_Q);
    MeshValue *foreign_point = import(foreign, "vector.number@1", &normal, sizeof normal);
    MeshValue *foreign_seed = import(foreign, "scalar.rational@1", &sample[0], sizeof sample[0]);
    for (size_t op = expr_eval; op <= expr_vjp_q; ++op) {
        const ExprRegistration *route = &registrations[op];
        MeshValue *third = op == expr_vjp_q ? seed : point;
        const MeshValue *args[] = {program, singular, third};
        expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        args[1] = mislabeled;
        expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        args[1] = short_point;
        expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        args[1] = foreign_point;
        expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        args[0] = foreign_model;
        args[1] = point;
        expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        args[0] = program;
        if (route->operands == 3) {
            args[2] = op == expr_vjp_q ? foreign_seed : foreign_point;
            expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        }
        if (op == expr_forward) {
            args[2] = mislabeled;
            expr_reject(ctx, route, NULL, args, program, MESH_INVALID);
        }
    }
    mesh_value_release(foreign_seed);
    mesh_value_release(foreign_point);
    mesh_value_release(foreign_model);
    assert(mesh_context_destroy(foreign) == MESH_OK);

    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshNumberInput normal_boxes[] = {{.interval = {2, 3}}, {.interval = {4, 5}}},
                          bad_boxes[] = {{.interval = {2, 4}}, {.interval = {3, 5}}};
    const MeshNumericVectorInput good_box = {MESH_DOMAIN_INTERVAL, 2, oracle_labels, normal_boxes},
                                 bad_box = {MESH_DOMAIN_INTERVAL, 2, oracle_labels, bad_boxes};
    const MeshInterval i_seed = {1, 2};
    MeshValue *interval_program = oracle_expression(ctx, MESH_DOMAIN_INTERVAL);
    MeshValue *interval_point = import(ctx, "vector.number@1", &good_box, sizeof good_box);
    MeshValue *interval_pole = import(ctx, "vector.number@1", &bad_box, sizeof bad_box);
    MeshValue *interval_seed = import(ctx, "scalar.interval@1", &i_seed, sizeof i_seed);
    const size_t interval_ops[] = {expr_eval, expr_forward, expr_gradient, expr_vjp_interval};
    for (size_t i = 0; i < sizeof interval_ops / sizeof interval_ops[0]; ++i) {
        const size_t op = interval_ops[i];
        const ExprRegistration *route = &registrations[op];
        const MeshValue *args[] = {interval_program, interval_pole, op == expr_vjp_interval ? interval_seed : interval_point};
        expr_reject(ctx, route, &enclosed, args, interval_program, MESH_GUARANTEE);
        args[1] = interval_point;
        expr_reject(ctx, route, NULL, args, interval_program, MESH_GUARANTEE);
        args[1] = point;
        expr_reject(ctx, route, &enclosed, args, interval_program, MESH_INVALID);
    }
    const int rounding = fegetround();
    if (rounding != -1 && fesetround(FE_UPWARD) == 0) {
        const MeshValue *args[] = {interval_program, interval_point};
        MeshValue *unchanged = interval_program;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = expr_call(ctx, &registrations[expr_eval], &enclosed, args, &unchanged);
        assert(fesetround(rounding) == 0);
        assert((status == MESH_GUARANTEE || status == MESH_NO_ROUTE) && unchanged == interval_program);
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    }
    mesh_value_release(interval_seed);
    mesh_value_release(interval_pole);
    mesh_value_release(interval_point);
    mesh_value_release(interval_program);
    mesh_value_release(seed);
    mesh_value_release(singular);
    mesh_value_release(short_point);
    mesh_value_release(mislabeled);
    mesh_value_release(point);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void coefficient_cap(void)
{
    const uint32_t magnitude[] = {0, 1}, one = 1;
    const MeshNumberInput big = {.numerator = {1, 2, magnitude}}, minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 1, NULL, &big}, dx = {MESH_DOMAIN_Q, 1, NULL, &minus_one};
    const MeshExpressionNode nodes[] = {{.op = MESH_EXPR_INPUT, .slot = 0},
                                        {.op = MESH_EXPR_POWER, .left = 0, .exponent = 3}};
    const MeshExpressionInput code = {MESH_DOMAIN_Q, 1, 2, 1, NULL, nodes};
    for (size_t op = expr_eval; op <= expr_vjp_q; ++op) {
        /* The power's primal width is 3*33. The derivative bound adds
         * two base widths, the exponent and the tangent or adjoint width. */
        const size_t edge = op == expr_eval ? 99 : 165;
        for (size_t limit = edge - 1; limit <= edge; ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = limit;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *program = import(ctx, "expression.dag@1", &code, sizeof code);
            MeshValue *point = import(ctx, "vector.number@1", &x, sizeof x);
            MeshValue *tangent = import(ctx, "vector.number@1", &dx, sizeof dx);
            MeshValue *cotangent = import(ctx, "scalar.rational@1", &minus_one, sizeof minus_one);
            const MeshValue *args[] = {program, point, op == expr_vjp_q ? cotangent : tangent};
            if (limit < edge) {
                expr_reject(ctx, &registrations[op], NULL, args, program, MESH_BUDGET);
            } else {
                MeshValue *result = expr_result(ctx, op, NULL, args), *scalar = NULL;
                if (op == expr_forward) {
                    assert(mesh_tuple_get(ctx, result, 0, &scalar) == MESH_OK);
                    expect_rational(ctx, scalar, "79228162514264337593543950336");
                    mesh_value_release(scalar);
                    assert(mesh_tuple_get(ctx, result, 1, &scalar) == MESH_OK);
                } else if (op == expr_eval) {
                    scalar = result;
                } else {
                    scalar = expr_vector_entry(ctx, result, 0, NULL);
                }
                const char *expected[] = {"79228162514264337593543950336", "-55340232221128654848",
                                          "55340232221128654848", "-55340232221128654848"};
                expect_rational(ctx, scalar, expected[op]);
                if (scalar != result)
                    mesh_value_release(scalar);
                mesh_value_release(result);
            }
            mesh_value_release(cotangent);
            mesh_value_release(tangent);
            mesh_value_release(point);
            mesh_value_release(program);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void expression_power_boundaries(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput negative = {.numerator = {-1, 1, &one}}, zero = {0},
                          unit = {.numerator = {1, 1, &one}}, half = {.numerator = {1, 1, &one},
                                                                       .denominator = {1, 1, &two}};
    const MeshNumericVectorInput direction = {MESH_DOMAIN_Q, 1, NULL, &unit};
    const int64_t exponents[] = {0, INT64_MIN};
    const char *expected_derivatives[] = {"0", "9223372036854775808"};
    for (size_t i = 0; i < sizeof exponents / sizeof exponents[0]; ++i) {
        const MeshExpressionNode nodes[] = {{.op = MESH_EXPR_INPUT, .slot = 0},
                                            {.op = MESH_EXPR_POWER, .left = 0, .exponent = exponents[i]}};
        const MeshExpressionInput expression = {MESH_DOMAIN_Q, 1, 2, 1, NULL, nodes};
        const MeshNumericVectorInput x = {MESH_DOMAIN_Q, 1, NULL, i ? &negative : &zero};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        MeshValue *program = import(ctx, "expression.dag@1", &expression, sizeof expression);
        MeshValue *point = import(ctx, "vector.number@1", &x, sizeof x);
        MeshValue *tangent = import(ctx, "vector.number@1", &direction, sizeof direction);
        const MeshValue *args[] = {program, point, tangent};
        MeshValue *dual = expr_result(ctx, expr_forward, NULL, args);
        MeshValue *value = NULL;
        assert(mesh_tuple_get(ctx, dual, 0, &value) == MESH_OK);
        expect_rational(ctx, value, "1");
        mesh_value_release(value);
        assert(mesh_tuple_get(ctx, dual, 1, &value) == MESH_OK);
        expect_rational(ctx, value, expected_derivatives[i]);
        mesh_value_release(value);
        mesh_value_release(dual);
        MeshValue *gradient = expr_result(ctx, expr_gradient, NULL, args);
        value = expr_vector_entry(ctx, gradient, 0, NULL);
        expect_rational(ctx, value, expected_derivatives[i]);
        mesh_value_release(value);
        mesh_value_release(gradient);
        if (i) {
            const MeshNumericVectorInput growing = {MESH_DOMAIN_Q, 1, NULL, &half};
            MeshValue *fractional = import(ctx, "vector.number@1", &growing, sizeof growing);
            args[1] = fractional;
            expr_reject(ctx, &registrations[expr_eval], NULL, args, program, MESH_BUDGET);
            mesh_value_release(fractional);
        }
        mesh_value_release(tangent);
        mesh_value_release(point);
        mesh_value_release(program);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }

    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const MeshExpressionNode constant = {.op = MESH_EXPR_CONSTANT, .constant = half};
    const MeshExpressionInput expression = {MESH_DOMAIN_Q, 0, 1, 0, NULL, &constant};
    const MeshNumericVectorInput empty = {MESH_DOMAIN_Q, 0, NULL, NULL};
    MeshValue *program = import(ctx, "expression.dag@1", &expression, sizeof expression);
    MeshValue *point = import(ctx, "vector.number@1", &empty, sizeof empty);
    const MeshValue *args[] = {program, point, point};
    MeshValue *dual = expr_result(ctx, expr_forward, NULL, args), *scalar = NULL;
    MeshValue *gradient = expr_result(ctx, expr_gradient, NULL, args);
    mesh_value_release(point);
    mesh_value_release(program);
    expect_labels(gradient, NULL, 0);
    assert(mesh_tuple_get(ctx, dual, 0, &scalar) == MESH_OK);
    expect_rational(ctx, scalar, "1/2");
    mesh_value_release(scalar);
    assert(mesh_tuple_get(ctx, dual, 1, &scalar) == MESH_OK);
    expect_rational(ctx, scalar, "0");
    mesh_value_release(scalar);
    mesh_value_release(gradient);
    mesh_value_release(dual);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct { size_t calls, fail_at, live; } ExprFault;

static void *expr_alloc(void *state, size_t bytes)
{
    ExprFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *memory = malloc(bytes);
    assert(memory != NULL);
    ++fault->live;
    return memory;
}

static void *expr_realloc(void *state, void *memory, size_t bytes)
{
    if (!memory)
        return expr_alloc(state, bytes);
    ExprFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *updated = realloc(memory, bytes);
    assert(updated != NULL);
    return updated;
}

static void expr_free(void *state, void *memory)
{
    ExprFault *fault = state;
    assert(memory != NULL && fault->live);
    --fault->live;
    free(memory);
}

typedef struct { const char *format; const void *data; size_t bytes; } ExprSource;
typedef struct {
    const ExprRegistration *route;
    MeshPolicy policy;
    ExprSource operands[3];
} ExprCase;
typedef struct { MeshApiStatus status; size_t work, allocations; } ExprTrial;

static ExprTrial expression_trial(const ExprCase *test, MeshConfig config, size_t fail_on)
{
    ExprFault fault = {0};
    config.allocator = (MeshAllocator){&fault, expr_alloc, expr_realloc, expr_free};
    MeshContext *ctx = NULL;
    ExprTrial trial = {mesh_context_create(&config, &ctx), 0, 0};
    if (trial.status != MESH_OK) {
        assert(!ctx && !fault.live && !fail_on);
        return trial;
    }
    MeshValue *inputs[3] = {0};
    for (size_t i = 0; trial.status == MESH_OK && i < test->route->operands; ++i) {
        const ExprSource *source = &test->operands[i];
        trial.status = mesh_value_import(ctx, source->format, source->data, source->bytes, &inputs[i]);
    }
    if (trial.status == MESH_OK) {
        MeshValue *out = inputs[0];
        const MeshValue *args[] = {inputs[0], inputs[1], inputs[2]};
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t previous_calls = fault.calls, previous_live = fault.live;
        fault.fail_at = fail_on ? previous_calls + fail_on : 0;
        trial.status = expr_call(ctx, test->route, &test->policy, args, &out);
        trial.allocations = fault.calls - previous_calls;
        if (trial.status == MESH_OK) {
            assert(out != inputs[0]);
            mesh_value_release(out);
        } else {
            assert(out == inputs[0]);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(fault.live == previous_live);
        if (fail_on)
            assert(trial.status == MESH_NOMEM && trial.allocations >= fail_on && after.charged_work > before.charged_work);
    } else {
        assert(!fail_on);
    }
    trial.work = mesh_context_usage(ctx).charged_work;
    for (size_t i = 0; i < test->route->operands; ++i)
        mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    return trial;
}

static size_t sweep_expression_imports(const ExprSource *sources, size_t count)
{
    ExprFault fault = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&fault, expr_alloc, expr_realloc, expr_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *sentinel = import(ctx, sources[0].format, sources[0].data, sources[0].bytes);
    size_t swept = 0;
    for (size_t i = 0; i < count; ++i) {
        const ExprSource *source = &sources[i];
        const size_t previous_calls = fault.calls, live = fault.live;
        MeshValue *value = import(ctx, source->format, source->data, source->bytes);
        const size_t allocations = fault.calls - previous_calls;
        mesh_value_release(value);
        assert(allocations > 0 && fault.live == live);
        swept += allocations;
        for (size_t j = 1; j <= allocations; ++j) {
            fault.fail_at = fault.calls + j;
            const size_t work = mesh_context_usage(ctx).charged_work;
            expr_bad_import(ctx, source->format, source->data, source->bytes, sentinel, MESH_NOMEM);
            assert(fault.calls >= fault.fail_at && fault.live == live && mesh_context_usage(ctx).charged_work > work);
            fault.fail_at = 0;
        }
    }
    mesh_value_release(sentinel);
    assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    return swept;
}

static size_t check_expression_import_rejection(MeshContext *ctx, ExprFault *fault, MeshValue *retained,
                                                const void *input, size_t size, MeshApiStatus expected,
                                                bool allocated)
{
    const char *format = "expression.dag@1";
    const size_t before_calls = fault->calls, before_live = fault->live;
    const size_t before_work = mesh_context_usage(ctx).charged_work;
    expr_bad_import(ctx, format, input, size, retained, expected);
    const size_t calls = fault->calls - before_calls;
    assert((calls != 0) == allocated && fault->live == before_live);
    assert(mesh_context_usage(ctx).charged_work >= before_work);
    if (!allocated) {
        const size_t saved = fault->calls;
        fault->fail_at = saved + 1;
        expr_bad_import(ctx, format, input, size, retained, expected);
        assert(fault->calls == saved && fault->live == before_live);
        fault->fail_at = 0;
    }
    for (size_t i = 1; i <= calls; ++i) {
        fault->fail_at = fault->calls + i;
        expr_bad_import(ctx, format, input, size, retained, MESH_NOMEM);
        assert(fault->calls >= fault->fail_at && fault->live == before_live);
        fault->fail_at = 0;
    }
    return calls;
}

static void check_retained_expression(MeshContext *ctx, MeshValue *program, MeshDomain domain)
{
    const uint64_t ids[] = {91, 11};
    const uint32_t two = 2;
    const MeshNumberInput zero = {0};
    const MeshNumberInput samples[] = {{.numerator = {1, 1, &two}}, zero};
    const MeshNumberInput intervals[] = {{.interval = {2, 3}}, {.interval = {0.25, 0.75}}};
    const bool exact = domain == MESH_DOMAIN_Q;
    const MeshNumericVectorInput point_input = {domain, 2, ids, exact ? samples : intervals};
    MeshPolicy policy = mesh_policy_default();
    if (!exact) policy.precision = MESH_PRECISION_ENCLOSED;
    expect_labels(program, ids, 2);
    MeshValue *point = import(ctx, "vector.number@1", &point_input, sizeof point_input);
    const MeshValue *args[] = {program, point};
    for (size_t mode = 0; mode < 2; ++mode) {
        const ExprRegistration *eval = &registrations[expr_eval], *grad = &registrations[expr_gradient];
        MeshValue *value = NULL, *gradient = NULL;
        const MeshApiStatus eval_status = mode ? expr_call(ctx, eval, &policy, args, &value)
                                               : mesh_call(ctx, &eval->request, args, 2, &policy, &value);
        assert(eval_status == MESH_OK);
        const MeshApiStatus grad_status = mode ? expr_call(ctx, grad, &policy, args, &gradient)
                                               : mesh_call(ctx, &grad->request, args, 2, &policy, &gradient);
        assert(grad_status == MESH_OK);
        expect_labels(gradient, ids, 2);
        if (exact) {
            /* (2^80 + 1) - (3/2)*2^2 and its two partial derivatives. */
            expect_rational(ctx, value, "1208925819614629174706171");
            expect_vector(ctx, gradient, "-6", "0");
        } else {
            /* The endpoint extrema of C - (3/2)*x^2 on C=[2,3], x=[2,3]. */
            const MeshInterval y = expr_enclosure(ctx, value);
            expect_contains(y, -11.5L);
            expect_contains(y, -3.0L);
            assert(y.lower > -11.500001 && y.upper < -2.999999);
            MeshValue *dx = expr_vector_entry(ctx, gradient, 0, &policy);
            MeshValue *dy = expr_vector_entry(ctx, gradient, 1, &policy);
            const MeshInterval gx = expr_enclosure(ctx, dx), gy = expr_enclosure(ctx, dy);
            expect_contains(gx, -9.0L);
            expect_contains(gx, -6.0L);
            assert(gx.lower > -9.000001 && gx.upper < -5.999999 && gy.lower == 0 && gy.upper == 0);
            mesh_value_release(dy);
            mesh_value_release(dx);
        }
        mesh_value_release(gradient);
        mesh_value_release(value);
    }
    mesh_value_release(point);
}

static void expression_import_semantics(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    size_t prechecked = 0, rejected = 0, injected = 0;
    for (size_t mode = 0; mode < sizeof domains / sizeof *domains; ++mode) {
        const MeshDomain domain = domains[mode];
        const uint32_t trailing_zero[] = {1, 0};
        uint32_t large[] = {1, 0, UINT32_C(1) << 16}, three = 3, two = 2;
        uint64_t labels[] = {91, 11};
        const uint64_t duplicate_ids[] = {91, 91};
        const bool exact = domain == MESH_DOMAIN_Q;
        MeshExpressionNode nodes[] = {
            {.op = MESH_EXPR_INPUT, .slot = 0},
            {.op = MESH_EXPR_CONSTANT, .constant = exact ? (MeshNumberInput){.numerator = {1, 3, large}}
                                                        : (MeshNumberInput){.interval = {2, 3}}},
            {.op = MESH_EXPR_POWER, .left = 0, .exponent = 2},
            {.op = MESH_EXPR_CONSTANT, .constant = exact ? (MeshNumberInput){.numerator = {-1, 1, &three},
                                                                             .denominator = {1, 1, &two}}
                                                        : (MeshNumberInput){.interval = {-1.5, -1.5}}},
            {.op = MESH_EXPR_MULTIPLY, .left = 2, .right = 3},
            {.op = MESH_EXPR_ADD, .left = 4, .right = 1},
            {.op = MESH_EXPR_INPUT, .slot = 1},
        };
        const size_t n = sizeof nodes / sizeof *nodes;
        MeshExpressionInput model = {domain, 2, n, 5, labels, nodes};
        ExprFault fault = {0};
        MeshConfig cfg = mesh_config_default();
        cfg.budget.work_units = SIZE_MAX;
        cfg.allocator = (MeshAllocator){&fault, expr_alloc, expr_realloc, expr_free};
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        MeshValue *retained = import(ctx, "expression.dag@1", &model, sizeof model);

        const size_t scan_overflow = (size_t)1 << (sizeof(size_t) * CHAR_BIT / 2);
        const struct { MeshExpressionInput input; MeshApiStatus status; } malformed[] = {
            {{domain, 2, n, 5, labels, NULL}, MESH_INVALID},
            {{domain, 2, n, n, labels, nodes}, MESH_INVALID},
            {{domain, 2, 0, 0, labels, nodes}, MESH_INVALID},
            {{MESH_DOMAIN_GF2, 2, n, 5, labels, nodes}, MESH_INVALID},
            {{domain, 2, SIZE_MAX, 5, labels, nodes}, MESH_BUDGET},
            {{domain, SIZE_MAX / sizeof(uint64_t) + 1, n, 5, labels, nodes}, MESH_BUDGET},
            {{domain, scan_overflow, n, 5, labels, nodes}, MESH_BUDGET},
        };
        for (size_t i = 0; i < sizeof malformed / sizeof *malformed; ++i) {
            check_expression_import_rejection(ctx, &fault, retained, &malformed[i].input, sizeof model,
                                               malformed[i].status, false);
            ++prechecked;
        }
        check_expression_import_rejection(ctx, &fault, retained, &model, sizeof model - 1, MESH_INVALID, false);
        check_expression_import_rejection(ctx, &fault, retained, NULL, sizeof model, MESH_INVALID, false);
        prechecked += 2;

        MeshExpressionNode altered[sizeof nodes / sizeof *nodes];
        MeshExpressionInput broken = {domain, 2, n, 5, duplicate_ids, altered};
        memcpy(altered, nodes, sizeof nodes);
        injected += check_expression_import_rejection(ctx, &fault, retained, &broken, sizeof broken, MESH_INVALID, true);
        ++rejected;
        broken.input_ids = labels;
        const struct { size_t at; MeshExpressionNode node; } invalid_geometry[] = {
            {2, {.op = MESH_EXPR_POWER, .left = 3, .exponent = 2}},
            {4, {.op = MESH_EXPR_MULTIPLY, .left = 5, .right = 3}},
            {4, {.op = MESH_EXPR_MULTIPLY, .left = 2, .right = 6}},
            {5, {.op = MESH_EXPR_ADD, .left = 4, .right = 5}},
            {5, {.op = MESH_EXPR_INPUT, .slot = 2}},
            {6, {.op = (MeshExpressionOp)99}},
        };
        for (size_t i = 0; i < sizeof invalid_geometry / sizeof *invalid_geometry; ++i) {
            memcpy(altered, nodes, sizeof nodes);
            altered[invalid_geometry[i].at] = invalid_geometry[i].node;
            injected += check_expression_import_rejection(ctx, &fault, retained, &broken, sizeof broken, MESH_INVALID, true);
            ++rejected;
        }
        const struct { MeshNumberInput constant; MeshApiStatus status; } bad_constants[] = {
            {{.numerator = {2, 1, &three}}, MESH_INVALID},
            {{.numerator = {1, 1, NULL}}, MESH_INVALID},
            {{.numerator = {1, 2, trailing_zero}}, MESH_INVALID},
            {{.numerator = {1, 3, large}, .denominator = {1, 1, NULL}}, MESH_INVALID},
            {{.numerator = {1, 3, large}, .denominator = {-1, 1, &two}}, MESH_INVALID},
            {{.positive_infinity = true}, MESH_INVALID},
            {{.numerator = {1, SIZE_MAX, &three}}, MESH_BUDGET},
        }, bad_intervals[] = {
            {{.interval = {3, 2}}, MESH_INVALID},
            {{.interval = {NAN, 2}}, MESH_INVALID},
            {{.interval = {-INFINITY, 2}}, MESH_INVALID},
            {{.interval = {2, 3}, .positive_infinity = true}, MESH_INVALID},
        };
        const size_t coefficients = exact ? sizeof bad_constants / sizeof *bad_constants
                                          : sizeof bad_intervals / sizeof *bad_intervals;
        memcpy(altered, nodes, sizeof nodes);
        for (size_t i = 0; i < coefficients; ++i) {
            altered[6] = (MeshExpressionNode){.op = MESH_EXPR_CONSTANT,
                                               .constant = exact ? bad_constants[i].constant : bad_intervals[i].constant};
            const MeshApiStatus status = exact ? bad_constants[i].status : bad_intervals[i].status;
            injected += check_expression_import_rejection(ctx, &fault, retained, &broken, sizeof broken, status, true);
            ++rejected;
        }

        /* The original handle owns its labels, ordered nodes, and scalar
         * storage even after all caller-side backing arrays change. */
        memset(nodes, 0, sizeof nodes);
        memset(labels, 0, sizeof labels);
        memset(large, 0, sizeof large);
        three = 0;
        two = 0;
        model = (MeshExpressionInput){0};
        check_retained_expression(ctx, retained, domain);
        mesh_value_release(retained);
        assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
    }
    printf("Expression typed imports checked %zu preallocation refusals, %zu late refusals, and %zu injected failures.\n",
           prechecked, rejected, injected);
}

static void expression_resources(void)
{
    const uint32_t wide[] = {7, 9, 1}, two = 2, three = 3;
    const MeshNumberInput point = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}, .interval = {2, 3}},
                          direction = {.numerator = {-1, 3, wide}, .interval = {-1, 0}},
                          constant = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}, .interval = {1.5, 1.5}};
    const MeshInterval seed = {-2, -1.5};
    const MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = 0},
        {.op = MESH_EXPR_CONSTANT, .constant = constant},
        {.op = MESH_EXPR_DIVIDE, .left = 0, .right = 1},
        {.op = MESH_EXPR_ADD, .left = 2, .right = 0},
    };
    const MeshDomain domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    size_t calls = 0, imports = 0, checked = 0;
    for (size_t d = 0; d < sizeof domains / sizeof domains[0]; ++d) {
        const MeshDomain domain = domains[d];
        const bool enclosed = domain == MESH_DOMAIN_INTERVAL;
        const MeshExpressionInput code = {domain, 1, sizeof nodes / sizeof nodes[0], 3, NULL, nodes};
        const MeshNumericVectorInput position = {domain, 1, NULL, &point}, tangent = {domain, 1, NULL, &direction};
        const ExprSource sources[] = {
            {"expression.dag@1", &code, sizeof code},
            {"vector.number@1", &position, sizeof position},
            {"vector.number@1", &tangent, sizeof tangent},
            {enclosed ? "scalar.interval@1" : "scalar.rational@1",
             enclosed ? (const void *)&seed : (const void *)&direction, enclosed ? sizeof seed : sizeof direction},
        };
        imports += sweep_expression_imports(sources, sizeof sources / sizeof sources[0]);
        for (size_t op = expr_eval; op <= expr_vjp_q; ++op) {
            const size_t registration = enclosed && op == expr_vjp_q ? expr_vjp_interval : op;
            ExprCase test = {&registrations[registration], mesh_policy_default(), {sources[0], sources[1], {0}}};
            test.policy.precision = enclosed ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
            if (test.route->operands == 3)
                test.operands[2] = sources[op == expr_vjp_q ? 3 : 2];
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            const ExprTrial baseline = expression_trial(&test, config, 0);
            if (baseline.status != MESH_OK)
                fprintf(stderr, "%s baseline: %s\n", test.route->pin, mesh_status_string(baseline.status));
            assert(baseline.status == MESH_OK && baseline.allocations > 0 && baseline.work > 1);
            for (size_t i = 1; i <= baseline.allocations; ++i)
                assert(expression_trial(&test, config, i).status == MESH_NOMEM);
            calls += baseline.allocations;
            config.budget.work_units = baseline.work;
            assert(expression_trial(&test, config, 0).status == MESH_OK);
            config.budget.work_units = baseline.work - 1;
            assert(expression_trial(&test, config, 0).status == MESH_BUDGET);
            config.budget.work_units = SIZE_MAX;
            size_t refused = 0, admitted = config.budget.live_bytes;
            while (admitted - refused > 1) {
                config.budget.live_bytes = refused + (admitted - refused) / 2;
                const ExprTrial trial = expression_trial(&test, config, 0);
                if (trial.status == MESH_OK)
                    admitted = config.budget.live_bytes;
                else {
                    assert(trial.status == MESH_BUDGET);
                    refused = config.budget.live_bytes;
                }
            }
            assert(refused > 0);
            config.budget.live_bytes = refused;
            assert(expression_trial(&test, config, 0).status == MESH_BUDGET);
            config.budget.live_bytes = admitted;
            assert(expression_trial(&test, config, 0).status == MESH_OK);
            ++checked;
        }
    }
    printf("S45-S46 exercised %zu import and %zu call allocation failures across %zu operation/domain modes.\n",
           imports, calls, checked);
}

int main(void)
{
    check_ad();
    check_rational_division();
    check_interval();
    fixed_work();
    extreme_interval_division();
    exact_expression_oracles();
    interval_expression_oracles();
    expression_guards();
    coefficient_cap();
    expression_power_boundaries();
    expression_import_semantics();
    expression_resources();
}
