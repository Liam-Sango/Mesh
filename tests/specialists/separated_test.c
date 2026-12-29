#include <mesh/mesh.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/symbolic.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void unary_oracle(const char *pin, MeshDomain input, MeshDomain result, const char *sample, size_t checks)
{
    printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n",
           pin, (int)input, (int)result, sample, checks);
}

static void binary_oracle(const char *pin, MeshDomain left, MeshDomain right, MeshDomain result,
                          const char *sample, size_t checks)
{
    printf("registration_oracle %s inputs=%d,%d domain=%d case=%s checks=%zu\n",
           pin, (int)left, (int)right, (int)result, sample, checks);
}

static MeshApiStatus rational_point_trial(const MeshSymbolicInput *polynomial, size_t cap, bool pinned,
                                          bool verify_result, bool *evaluated)
{
    const uint64_t point[] = {1, 0, 1};
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 3}}};
    const MeshRequest evaluate = {"function.evaluate", &at, 1};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *product = NULL;
    *evaluated = false;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshApiStatus status = mesh_value_import(ctx, "polynomial.boolean_sparse@1", polynomial, sizeof *polynomial, &source);
    if (status == MESH_OK) {
        const MeshValue *factors[] = {source, source};
        MeshPolicy cp_policy = mesh_policy_default();
        cp_policy.result_format = "function.cp@1";
        status = mesh_call(ctx, &multiply, factors, 2, &cp_policy, &product);
    }
    if (status == MESH_OK) {
        MeshValueInfo info;
        assert(mesh_value_describe(product, &info) == MESH_OK && info.rank_upper == 16);
        const MeshValue *in[] = {product};
        MeshValue *output = source;
        const MeshAccounting before = mesh_context_usage(ctx);
        *evaluated = true;
        status = pinned ? mesh_call_specialist(ctx, "S15.cp.evaluate.v1", &evaluate, in, 1, NULL, &output) :
                          mesh_call(ctx, &evaluate, in, 1, NULL, &output);
        const MeshAccounting after = mesh_context_usage(ctx);
        if (status == MESH_OK) {
            assert(output != source && after.charged_work > before.charged_work);
            if (verify_result) {
                /* (-3 + 4*x0*x1 + x2 - 2*x0*x1*x2)^2 / 25 at (1,0,1). */
                MeshBlob result = {0};
                assert(mesh_value_export(ctx, output, "text/canonical", NULL, 0, &result) == MESH_OK);
                assert(result.size == 4 && !strcmp(result.data, "4/25"));
                mesh_blob_release(ctx, &result);
            }
            mesh_value_release(output);
        } else {
            assert(status == MESH_BUDGET && output == source);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(product);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void test_rational_point_admission(void)
{
    const uint64_t axes[] = {10, 17, 40}, masks[] = {0, 3, 4, 7};
    const uint32_t magnitudes[] = {3, 4, 1, 2}, five = 5;
    MeshNumberInput coefficients[4];
    for (size_t i = 0; i < 4; ++i) {
        coefficients[i] = (MeshNumberInput){
            .numerator = {i == 0 || i == 3 ? -1 : 1, 1, &magnitudes[i]}, .denominator = {1, 1, &five},
        };
    }
    const MeshSymbolicInput polynomial = {3, 4, axes, masks, coefficients, MESH_DOMAIN_Q};
    for (size_t mode = 0; mode < 2; ++mode) {
        const bool pinned = mode == 0;
        bool evaluated;
        size_t refused = 0, admitted = mesh_config_default().budget.work_units;
        assert(rational_point_trial(&polynomial, admitted, pinned, true, &evaluated) == MESH_OK && evaluated);
        while (admitted - refused > 1) {
            const size_t cap = refused + (admitted - refused) / 2;
            const MeshApiStatus status = rational_point_trial(&polynomial, cap, pinned, false, &evaluated);
            if (status == MESH_OK) {
                admitted = cap;
            } else {
                assert(status == MESH_BUDGET);
                refused = cap;
            }
        }
        assert(rational_point_trial(&polynomial, refused, pinned, false, &evaluated) == MESH_BUDGET && evaluated);
        assert(rational_point_trial(&polynomial, admitted, pinned, false, &evaluated) == MESH_OK && evaluated);
    }
    unary_oracle("S15.cp.evaluate.v1", MESH_DOMAIN_Q, MESH_DOMAIN_Q, "rational-rank-fill", 1);
}

static void test_certified_product(void)
{
    const char *selector = "function.dense_product_certified@1";
    const uint64_t ids[] = {23, 17}, shape[] = {2, 3};
    int64_t factors[] = {2, -1, 3, 0, -4}, dense[] = {6, 0, -8, -3, 0, 4};
    const int64_t expected[] = {6, 0, -8, -3, 0, 4};
    MeshCertifiedProductI64Input input = {{ids, shape, 2, 1, factors, 5}, dense, 6};
    MeshContext *ctx = NULL;
    MeshValue *product = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &product) == MESH_OK);
    const size_t admitted_work = mesh_context_usage(ctx).charged_work;
    MeshValueInfo info;
    assert(mesh_value_describe(product, &info) == MESH_OK);
    assert(!strcmp(info.format_id, "function.cp@1") && info.domain == MESH_DOMAIN_Z && info.rank_upper == 1);
    const MeshAttr tile[] = {{.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = 0},
                             {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 6}};
    MeshBlob values = {0};
    factors[0] = 9;
    dense[5] = 99;
    assert(mesh_value_export(ctx, product, "array/row-major-i64", tile, 2, &values) == MESH_OK);
    assert(values.size == sizeof expected && !memcmp(values.data, expected, sizeof expected));
    mesh_blob_release(ctx, &values);
    factors[0] = 2;
    MeshValue *untouched = product;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(untouched == product && after.live_bytes == before.live_bytes && after.charged_work > before.charged_work);
    dense[5] = expected[5];
    input.value_count = 5;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID && untouched == product);
    input.value_count = 6;
    const uint64_t repeated[] = {4, 4};
    input.factors.axis_ids = repeated;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID && untouched == product);
    input.factors.axis_ids = ids;
    input.factors.term_count = 2;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID && untouched == product);
    input.factors.term_count = 1;
    input.factors.coefficient_count = 4;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_INVALID && untouched == product);
    input.factors.coefficient_count = 5;
    const uint64_t huge[] = {(uint64_t)SIZE_MAX, 2};
    input.factors.arities = huge;
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &untouched) == MESH_RANGE && untouched == product);
    input.factors.arities = shape;
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    MeshConfig limited = mesh_config_default();
    limited.budget.work_units = admitted_work - 1;
    product = NULL;
    assert(mesh_context_create(&limited, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &product) == MESH_BUDGET && !product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    limited.budget.work_units = admitted_work;
    assert(mesh_context_create(&limited, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &product) == MESH_OK);
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    const uint64_t singleton_ids[] = {1, 2, 3}, singletons[] = {1, 1, 1};
    int64_t edge_factors[] = {-1, -1, INT64_MIN}, edge = INT64_MIN;
    MeshCertifiedProductI64Input boundary = {{singleton_ids, singletons, 3, 1, edge_factors, 3}, &edge, 1};
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    /* Intermediate sign can be positive at 2^63, but the final product fits. */
    assert(mesh_value_import(ctx, selector, &boundary, sizeof boundary, &product) == MESH_OK);
    mesh_value_release(product);
    product = NULL;
    edge_factors[0] = 1;
    assert(mesh_value_import(ctx, selector, &boundary, sizeof boundary, &product) == MESH_RANGE && !product);
    edge_factors[0] = 0;
    edge_factors[1] = INT64_MAX;
    edge_factors[2] = INT64_MAX;
    edge = 0;
    assert(mesh_value_import(ctx, selector, &boundary, sizeof boundary, &product) == MESH_OK);
    mesh_value_release(product);
    const int64_t scalar = -7;
    const MeshCertifiedProductI64Input axisless = {{NULL, NULL, 0, 1, &scalar, 1}, &scalar, 1};
    assert(mesh_value_import(ctx, selector, &axisless, sizeof axisless, &product) == MESH_OK);
    const MeshRequest sum = {.operation_id = "function.sum"};
    const MeshValue *args[] = {product};
    MeshValue *total = NULL;
    assert(mesh_call(ctx, &sum, args, 1, NULL, &total) == MESH_OK);
    int64_t result;
    assert(mesh_value_get_i64(ctx, total, &result) == MESH_OK && result == scalar);
    mesh_value_release(total);
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void test_empty_condition(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 16;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const int64_t coefficient = 7;
    const MeshCpI64Input input = {NULL, NULL, 0, 1, &coefficient, 1};
    const MeshAttr empty[] = {
        {.key = "axes", .kind = MESH_ATTR_U64_LIST},
        {.key = "indices", .kind = MESH_ATTR_U64_LIST},
    };
    const MeshRequest condition = {"function.condition", empty, 2};
    const MeshRequest sum = {.operation_id = "function.sum"};
    MeshValue *scalar = NULL, *conditioned = NULL, *total = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &scalar) == MESH_OK);
    const MeshValue *arg[] = {scalar};
    assert(mesh_call(ctx, &condition, arg, 1, NULL, &conditioned) == MESH_OK);
    /* The conservative sum bound can exceed the tight input cap; the
     * conditioned alias still preserves its imported coefficient and width. */
    assert(scalar == conditioned);
    mesh_value_release(conditioned);
    mesh_value_release(scalar);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &scalar) == MESH_OK);
    const MeshValue *input_again[] = {scalar};
    assert(mesh_call(ctx, &condition, input_again, 1, NULL, &conditioned) == MESH_OK);
    const MeshValue *sum_input[] = {conditioned};
    assert(mesh_call(ctx, &sum, sum_input, 1, NULL, &total) == MESH_OK);
    int64_t value;
    assert(mesh_value_get_i64(ctx, total, &value) == MESH_OK && value == 7);
    mesh_value_release(total);
    mesh_value_release(conditioned);
    mesh_value_release(scalar);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshInterval cp_test_scalar(MeshContext *ctx, const MeshValue *value, bool enclosed)
{
    MeshInterval result;
    if (enclosed) {
        assert(mesh_value_get_interval(ctx, value, &result) == MESH_OK);
    } else {
        int64_t bit;
        assert(mesh_value_get_i64(ctx, value, &bit) == MESH_OK);
        result = (MeshInterval){(double)bit, (double)bit};
    }
    return result;
}

static void test_cp_pointwise_routes(void)
{
    const uint64_t axes[] = {7, 15}, shape[] = {2, 2}, fixed = 0;
    const uint32_t one = 1;
    const int bits[2][4] = {{1, 0, 0, 1}, {1, 1, 1, 1}};
    const int ends[2][4][2] = {{{4, 6}, {8, 9}, {12, 16}, {-4, -2}},
                               {{8, 12}, {0, 4}, {-4, -3}, {8, 12}}};
    const MeshAttr selection[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes, 1}}},
                                  {"indices", MESH_ATTR_U64_LIST, {.u64_list = {&fixed, 1}}}};
    const char *pins[] = {"S15.cp.add.v1", "S15.cp.multiply.v1", "S15.cp.condition.v1", "S15.cp.sum_conditioned.v1"};
    const MeshRequest operations[] = {{.operation_id = "function.add"}, {.operation_id = "function.multiply"},
                                      {"function.condition", selection, 2}, {"function.sum_conditioned", selection, 2}};
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = enclosed ? 64 : 1;
        config.budget.max_conversion_depth = 0;
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_BOOL;
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        MeshContext *ctx = NULL;
        MeshValue *models[2] = {0};
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        for (size_t source = 0; source < 2; ++source) {
            MeshNumberInput entries[4] = {0};
            for (size_t i = 0; i < 4; ++i) {
                if (enclosed)
                    entries[i].interval = (MeshInterval){ends[source][i][0] / 4.0, ends[source][i][1] / 4.0};
                else if (bits[source][i])
                    entries[i].numerator = (MeshIntegerInput){1, 1, &one};
            }
            const MeshCpInput input = {domain, axes, shape, 2, 1, entries, 4};
            assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, models + source) == MESH_OK);
        }
        const MeshValue *args[] = {models[0], models[1]};
        for (size_t op = 0; op < 4; ++op) {
            const size_t count = op < 2 ? 2 : 1;
            for (size_t pinned = 0; pinned < 2; ++pinned) {
                MeshValue *result = NULL;
                const MeshApiStatus status = pinned
                    ? mesh_call_specialist(ctx, pins[op], operations + op, args, count, &policy, &result)
                    : mesh_call(ctx, operations + op, args, count, &policy, &result);
                if (status != MESH_OK)
                    fprintf(stderr, "%s on %s (%s) returned %s (%s)\n", operations[op].operation_id,
                            enclosed ? "interval" : "Boolean", pinned ? "pinned" : "routed",
                            mesh_status_string(status), mesh_context_diagnostic(ctx).message);
                assert(status == MESH_OK);
                if (op == 2) {
                    MeshAxisGroup axis;
                    assert(mesh_value_axis_group(result, "domain", 0, &axis) == MESH_OK && axis.id_base == axes[1]);
                }
                const size_t points = op < 2 ? 4 : op == 2 ? 2 : 1;
                for (size_t p = 0; p < points; ++p) {
                    MeshValue *entry = result;
                    const uint64_t coords[] = {p / 2, p % 2};
                    if (op != 3) {
                        const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {op == 2 ? coords + 1 : coords,
                                                                                       op == 2 ? 1 : 2}}};
                        const MeshRequest evaluate = {"function.evaluate", &at, 1};
                        const MeshValue *in[] = {result};
                        const MeshApiStatus evaluated = pinned
                            ? mesh_call_specialist(ctx, "S15.cp.evaluate.v1", &evaluate, in, 1, &policy, &entry)
                            : mesh_call(ctx, &evaluate, in, 1, &policy, &entry);
                        assert(evaluated == MESH_OK);
                    }
                    const MeshInterval actual = cp_test_scalar(ctx, entry, enclosed != 0);
                    for (unsigned corner = 0; corner < (enclosed ? 256u : 1u); ++corner) {
                        double values[2][4];
                        for (size_t source = 0; source < 2; ++source)
                            for (size_t i = 0; i < 4; ++i)
                                values[source][i] = enclosed ? ends[source][i][(corner >> (4 * source + i)) & 1u] / 4.0
                                                             : bits[source][i];
                        const double lhs = values[0][coords[0]] * values[0][2 + coords[1]];
                        const double rhs = values[1][coords[0]] * values[1][2 + coords[1]];
                        double expected = lhs;
                        if (op == 0) expected = lhs + rhs;
                        if (op == 1) expected = lhs * rhs;
                        if (op == 3) expected = values[0][0] * (values[0][2] + values[0][3]);
                        if (!enclosed) expected = expected != 0;
                        assert(actual.lower <= expected && expected <= actual.upper);
                    }
                    if (op != 3)
                        mesh_value_release(entry);
                }
                if (pinned) {
                    if (count == 2)
                        binary_oracle(pins[op], domain, domain, domain, "pointwise", points);
                    else
                        unary_oracle(pins[op], domain, domain, "pointwise", points);
                }
                mesh_value_release(result);
            }
        }
        unary_oracle("S15.cp.evaluate.v1", domain, domain, "pointwise", 10);
        if (!enclosed) {
            const MeshRequest sum = {.operation_id = "function.sum"};
            MeshValue *out = NULL;
            assert(mesh_call_specialist(ctx, "S15.cp.sum.v1", &sum, args, 1, &policy, &out) == MESH_OK);
            bool dense = false;
            for (size_t x = 0; x < 4; ++x)
                dense |= bits[0][x / 2] && bits[0][2 + x % 2];
            assert(cp_test_scalar(ctx, out, false).lower == (double)dense);
            mesh_value_release(out);
            unary_oracle("S15.cp.sum.v1", domain, domain, "pointwise", 1);
        }
        mesh_value_release(models[0]);
        mesh_value_release(models[1]);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void test_rational_probability_budget(void)
{
    const uint64_t ids[] = {0, 1}, arities[] = {2, 2};
    const uint32_t one = 1, denominators[] = {2, 3, 5, 7};
    MeshNumberInput coefficients[4] = {0};
    for (size_t i = 0; i < 4; ++i) {
        coefficients[i].numerator = (MeshIntegerInput){1, 1, &one};
        coefficients[i].denominator = (MeshIntegerInput){1, 1, &denominators[i]};
    }
    const MeshCpInput schema = {MESH_DOMAIN_Q, ids, arities, 2, 1, coefficients, 4};
    const MeshRequest expect = {.operation_id = "distribution.expectation"};
    for (size_t maximum_bits = 39; maximum_bits <= 40; ++maximum_bits) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = maximum_bits;
        MeshContext *ctx = NULL;
        MeshValue *input = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "function.cp@1", &schema, sizeof schema, &input) == MESH_OK);
        const MeshValue *operands[] = {input, input};
        MeshValue *result = input;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S15.cp.expectation.v1", &expect, operands, 2, NULL, &result);
        if (maximum_bits == 39) {
            assert(status == MESH_BUDGET && result == input);
        } else {
            /* Sum of weights is 2/7. Sum of squares is 481/22050. */
            assert(status == MESH_OK);
            MeshBlob blob = {0};
            assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
            assert(!strcmp(blob.data, "481/6300"));
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
            const MeshRequest normalize = {.operation_id = "distribution.normalize"};
            assert(mesh_call_specialist(ctx, "S15.cp.normalize.v1", &normalize, operands, 1, NULL, &result) == MESH_OK);
            const char *masses[] = {"7/20", "1/4", "7/30", "1/6"};
            const MeshValue *normalized[] = {result};
            for (size_t i = 0; i < sizeof masses / sizeof *masses; ++i) {
                const uint64_t point[] = {i / 2, i % 2};
                const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 2}}};
                const MeshRequest evaluate = {"function.evaluate", &at, 1};
                MeshValue *entry = NULL;
                assert(mesh_call(ctx, &evaluate, normalized, 1, NULL, &entry) == MESH_OK);
                assert(mesh_value_export(ctx, entry, "text/canonical", NULL, 0, &blob) == MESH_OK);
                assert(blob.size == strlen(masses[i]) && !memcmp(blob.data, masses[i], blob.size));
                mesh_blob_release(ctx, &blob);
                mesh_value_release(entry);
            }
            mesh_value_release(result);
            unary_oracle("S15.cp.normalize.v1", MESH_DOMAIN_Q, MESH_DOMAIN_Q, "mixed-denominators", 4);
        }
        mesh_value_release(input);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    binary_oracle("S15.cp.expectation.v1", MESH_DOMAIN_Q, MESH_DOMAIN_Q, MESH_DOMAIN_Q, "mixed-denominators", 1);
}

static void test_enclosed_unit_mass(void)
{
    const MeshDomain domain = MESH_DOMAIN_INTERVAL;
    const uint64_t axis = 29, arity = 2;
    const MeshNumberInput weights[] = {{.interval = {1, 2}}, {.interval = {2, 3}}};
    const MeshNumberInput observable[] = {{.interval = {-2, -1}}, {.interval = {2, 3}}};
    const MeshCpInput weight_input = {domain, &axis, &arity, 1, 1, weights, 2};
    const MeshCpInput value_input = {domain, &axis, &arity, 1, 1, observable, 2};
    const MeshRequest normalize = {.operation_id = "distribution.normalize"};
    const MeshRequest unit_mass = {.operation_id = "distribution.expectation_unit_mass"};
    const MeshRequest requests[] = {{.operation_id = "function.sum"}, {.operation_id = "function.contract"},
                                     {.operation_id = "distribution.expectation"}};
    const char *pins[] = {"S15.cp.sum.v1", "S15.cp.contract.v1", "S15.cp.expectation.v1"};
    /* With both observable entries ordered, increasing w1/w0 raises the
     * expectation. The extremal ratios and normalized points are dyadic. */
    const MeshInterval expected[] = {{3, 5}, {0, 8}, {0, 2}};
    const MeshInterval masses[] = {{0.25, 0.5}, {0.5, 0.75}};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    MeshValue *raw = NULL, *values = NULL, *normalized = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &weight_input, sizeof weight_input, &raw) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &value_input, sizeof value_input, &values) == MESH_OK);
    const MeshValue *in[] = {raw, values};
    for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
        MeshValue *result = NULL;
        assert(mesh_call_specialist(ctx, pins[i], &requests[i], in, i ? 2u : 1u, &policy, &result) == MESH_OK);
        const MeshInterval checked = cp_test_scalar(ctx, result, true);
        assert(checked.lower <= expected[i].lower && checked.upper >= expected[i].upper);
        mesh_value_release(result);
        if (i)
            binary_oracle(pins[i], domain, domain, domain, "dyadic-weights", 1);
        else
            unary_oracle(pins[i], domain, domain, "dyadic-weights", 1);
    }

    assert(mesh_call_specialist(ctx, "S15.cp.normalize.v1", &normalize, in, 1, &policy, &normalized) == MESH_OK);
    mesh_value_release(raw);
    const MeshValue *distribution[] = {normalized, values};
    MeshNumberInput copied[2] = {0};
    for (uint64_t i = 0; i < 2; ++i) {
        const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {&i, 1}}};
        const MeshRequest evaluate = {"function.evaluate", &at, 1};
        MeshValue *entry = NULL;
        assert(mesh_call_specialist(ctx, "S15.cp.evaluate.v1", &evaluate, distribution, 1, &policy, &entry) == MESH_OK);
        copied[i].interval = cp_test_scalar(ctx, entry, true);
        assert(copied[i].interval.lower <= masses[i].lower && copied[i].interval.upper >= masses[i].upper);
        mesh_value_release(entry);
    }
    unary_oracle("S15.cp.normalize.v1", domain, domain, "dyadic-weights", 2);
    unary_oracle("S15.cp.evaluate.v1", domain, domain, "dyadic-normalized-weights", 2);
    const MeshCpInput copy = {domain, &axis, &arity, 1, 1, copied, 2};
    MeshValue *uncertified = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &copy, sizeof copy, &uncertified) == MESH_OK);
    const MeshValue *bad[] = {uncertified, values};
    MeshValue *unchanged = normalized;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_call_specialist(ctx, "S15.cp.expectation_unit_mass.v1", &unit_mass, bad, 2, &policy, &unchanged) ==
           MESH_NO_ROUTE);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(unchanged == normalized && before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes);
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S15.cp.expectation_unit_mass.v1", &unit_mass, distribution, 2, &policy, &result) ==
           MESH_OK);
    const MeshInterval checked = cp_test_scalar(ctx, result, true);
    assert(checked.lower <= 0 && checked.upper >= 2);
    binary_oracle("S15.cp.expectation_unit_mass.v1", domain, domain, domain, "dyadic-normalized-weights", 1);
    mesh_value_release(result);
    mesh_value_release(uncertified);
    mesh_value_release(normalized);
    mesh_value_release(values);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *import_rectangular_cp(MeshContext *ctx, MeshDomain domain, const uint64_t *axes,
                                        const uint64_t *arities, const int *factors, size_t rank)
{
    uint32_t magnitudes[10];
    MeshNumberInput coefficients[10] = {0};
    const size_t count = rank * 5;
    assert(count <= sizeof coefficients / sizeof *coefficients);
    for (size_t i = 0; i < count; ++i) {
        magnitudes[i] = (uint32_t)(factors[i] < 0 ? -factors[i] : factors[i]);
        if (magnitudes[i])
            coefficients[i].numerator = (MeshIntegerInput){factors[i] < 0 ? -1 : 1, 1, &magnitudes[i]};
    }
    const MeshCpInput cp = {domain, axes, arities, 2, rank, coefficients, count};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &value) == MESH_OK);
    return value;
}

static void check_rectangular_contract(MeshContext *ctx, const MeshValue *const *args, MeshDomain domain,
                                       int64_t expected)
{
    const MeshRequest contract = {.operation_id = "function.contract"};
    for (size_t routed = 0; routed < 2; ++routed) {
        MeshValue *result = NULL;
        const MeshApiStatus status = routed ? mesh_call(ctx, &contract, args, 2, NULL, &result) :
            mesh_call_specialist(ctx, "S15.cp.contract.v1", &contract, args, 2, NULL, &result);
        MeshValueInfo info;
        int64_t got;
        assert(status == MESH_OK);
        assert(mesh_value_describe(result, &info) == MESH_OK && info.domain == domain &&
               info.guarantee == MESH_PRECISION_EXACT);
        assert(mesh_value_get_i64(ctx, result, &got) == MESH_OK && got == expected);
        mesh_value_release(result);
    }
}

static void check_rectangular_fusion(MeshContext *ctx, const MeshValue *const *args,
                                     const int64_t *product, int64_t expected)
{
    const MeshRequest multiply = {.operation_id = "function.multiply"}, sum = {.operation_id = "function.sum"};
    MeshGraph *graph = NULL;
    MeshNodeId inputs[2], outputs[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < 2; ++i)
        assert(mesh_graph_input(graph, i, &inputs[i]) == MESH_OK);
    assert(mesh_graph_add(graph, &multiply, inputs, 2, &outputs[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &sum, &outputs[1], 1, &outputs[0]) == MESH_OK);
    for (size_t mode = 0; mode < 3; ++mode) {
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = mode == 1;
        const size_t count = mode == 2 ? 2 : 1;
        MeshPlan *plan = NULL;
        assert(mesh_graph_set_outputs(graph, outputs, count) == MESH_OK);
        assert(mesh_plan_compile(ctx, graph, args, 2, &policy, &plan) == MESH_OK);
        MeshBlob explain = {0};
        assert(mesh_plan_explain(ctx, plan, &explain) == MESH_OK);
        assert((strstr(explain.data, "fusion=F01") != NULL) == (mode == 0));
        mesh_blob_release(ctx, &explain);
        MeshValue *result[2] = {0};
        int64_t got;
        assert(mesh_plan_run(ctx, plan, args, 2, result, count) == MESH_OK);
        assert(mesh_value_get_i64(ctx, result[0], &got) == MESH_OK && got == expected);
        if (count == 2) {
            const MeshValue *observed[] = {result[1]};
            for (uint64_t i = 0; i < 6; ++i) {
                const uint64_t point[] = {i / 3, i % 3};
                const MeshAttr attr = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
                const MeshRequest evaluate = {"function.evaluate", &attr, 1};
                MeshValue *entry = NULL;
                assert(mesh_call(ctx, &evaluate, observed, 1, NULL, &entry) == MESH_OK);
                assert(mesh_value_get_i64(ctx, entry, &got) == MESH_OK && got == product[i]);
                mesh_value_release(entry);
            }
        }
        for (size_t i = 0; i < count; ++i)
            mesh_value_release(result[i]);
        mesh_plan_release(plan);
    }
    mesh_graph_release(graph);
}

static void test_rectangular_semiring_contraction(void)
{
    const uint64_t axes[] = {19, 71}, arities[] = {2, 3}, permuted[] = {71, 19}, other_shape[] = {3, 2};
    const struct {
        MeshDomain domain;
        int left[10], right[10], dense_left[6], dense_right[6];
    } cases[] = {
        {MESH_DOMAIN_BOOL, {1, 1, 1, 1, 0, 0, 1, 0, 1, 1}, {1, 1, 0, 1, 1, 1, 0, 1, 1, 0},
         {1, 1, 0, 1, 1, 1}, {1, 1, 1, 0, 1, 1}},
        {MESH_DOMAIN_Z, {1, -2, 3, 0, 1, 0, 1, 0, 5, -1}, {-1, 1, 2, 1, -1, 1, 0, 0, 2, 1},
         {3, 0, 1, -6, 5, -3}, {-2, 1, 2, 2, 1, -1}},
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const MeshDomain domain = cases[i].domain;
        const bool logical = domain == MESH_DOMAIN_BOOL;
        int64_t product[6], expected = 0, ordinary_sum = 0;
        for (size_t point = 0; point < 6; ++point) {
            product[point] = (int64_t)cases[i].dense_left[point] * cases[i].dense_right[point];
            ordinary_sum += product[point];
            expected = logical ? expected || product[point] : ordinary_sum;
        }
        assert(ordinary_sum == (logical ? 4 : -8));
        MeshValue *a = import_rectangular_cp(ctx, domain, axes, arities, cases[i].left, 2);
        MeshValue *b = import_rectangular_cp(ctx, domain, axes, arities, cases[i].right, 2);
        const MeshValue *args[] = {a, b};
        check_rectangular_contract(ctx, args, domain, expected);
        check_rectangular_fusion(ctx, args, product, expected);
        if (logical) {
            const int singleton[] = {1, 0, 0, 0, 1};
            MeshValue *disjoint = import_rectangular_cp(ctx, domain, axes, arities, singleton, 1);
            MeshValue *zero = import_rectangular_cp(ctx, domain, axes, arities, NULL, 0);
            args[1] = disjoint;
            assert(!cases[i].dense_left[2]);
            check_rectangular_contract(ctx, args, domain, 0);
            args[1] = zero;
            check_rectangular_contract(ctx, args, domain, 0);
            mesh_value_release(zero);
            mesh_value_release(disjoint);
        }
        binary_oracle("S15.cp.contract.v1", domain, domain, domain, "rectangular-dense", logical ? 3 : 1);
        const MeshRequest request = {.operation_id = "function.contract"};
        MeshValue *wrong[] = {import_rectangular_cp(ctx, domain, permuted, arities, cases[i].right, 2),
                              import_rectangular_cp(ctx, domain, axes, other_shape, cases[i].right, 2)};
        for (size_t j = 0; j < sizeof wrong / sizeof *wrong; ++j) {
            args[1] = wrong[j];
            MeshValue *untouched = a;
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_call_specialist(ctx, "S15.cp.contract.v1", &request, args, 2, NULL, &untouched) == MESH_INVALID);
            assert(mesh_call(ctx, &request, args, 2, NULL, &untouched) == MESH_INVALID);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(untouched == a && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            mesh_value_release(wrong[j]);
        }
        mesh_value_release(b);
        mesh_value_release(a);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_grouped_contraction_chain(MeshContext *ctx, const MeshValue *const *inputs,
                                            const MeshRequest *contract)
{
    const MeshRequest convert = {.operation_id = "convert.interval"};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId slots[2], outputs[2];
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &slots[0]) == MESH_OK);
    assert(mesh_graph_input(graph, 1, &slots[1]) == MESH_OK);
    assert(mesh_graph_add(graph, contract, slots, 2, &outputs[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &convert, outputs, 1, &outputs[1]) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, inputs, 2, &policy, &plan) == MESH_OK);
    MeshValue *result[2] = {0};
    assert(mesh_plan_run(ctx, plan, inputs, 2, result, 2) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(result[0], &info) == MESH_OK && info.coefficient_bits_upper == 321);
    MeshInterval enclosure;
    assert(mesh_value_get_interval(ctx, result[1], &enclosure) == MESH_OK);
    /* The two adjacent binary64 values bracketing -2^320 / 3. */
    assert(enclosure.lower <= -0x1.5555555555556p318 && enclosure.upper >= -0x1.5555555555555p318);
    mesh_value_release(result[1]);
    mesh_value_release(result[0]);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
}

static void test_grouped_asymmetric_contraction(void)
{
    const MeshAxisGroup singleton = {17, 1, 1};
    const uint32_t one = 1, three = 3, limbs[11] = {[10] = 1};
    const MeshNumberInput narrow = {.numerator = {-1, 1, &one}};
    /* Independent exact value of 2^320, the only wide coefficient. */
    const char magnitude[] = "2135987035920910082395021706169552114602704522356652769947041607822219725780640550022962086936576";
    const MeshRequest contract = {.operation_id = "function.contract"};
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q};
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const bool rational = domains[i] == MESH_DOMAIN_Q;
        const MeshNumberInput wide = {
            .numerator = {1, 11, limbs},
            .denominator = rational ? (MeshIntegerInput){1, 1, &three} : (MeshIntegerInput){0},
        };
        const MeshGroupedProductInput models[] = {
            {domains[i], &singleton, 1, &narrow, 1}, {domains[i], &singleton, 1, &wide, 1},
        };
        char expected[sizeof magnitude + 3];
        const int length = snprintf(expected, sizeof expected, "-%s%s", magnitude, rational ? "/3" : "");
        assert(length > 0 && (size_t)length < sizeof expected);
        /* The conservative integer bound is 1 + 321 + 2*(65 + 64).
         * The rational route also accounts for both denominators. */
        const size_t required_bits = rational ? 1160 : 580;
        for (size_t bits = required_bits - 1; bits <= required_bits; ++bits) {
            MeshConfig config = mesh_config_default();
            config.budget.max_coefficient_bits = bits;
            config.budget.work_units = UINT32_MAX;
            MeshContext *ctx = NULL;
            MeshValue *values[2] = {0};
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            for (size_t operand = 0; operand < 2; ++operand)
                assert(mesh_value_import(ctx, "function.grouped_product@1", &models[operand], sizeof models[operand],
                                         &values[operand]) == MESH_OK);
            for (size_t reversed = 0; reversed < 2; ++reversed) {
                const MeshValue *inputs[] = {values[reversed], values[1 - reversed]};
                for (size_t pinned = 0; pinned < 2; ++pinned) {
                    const MeshAccounting before = mesh_context_usage(ctx);
                    MeshValue *result = values[0];
                    const MeshApiStatus status = pinned
                        ? mesh_call_specialist(ctx, "S16.grouped.contract.v1", &contract, inputs, 2, NULL, &result)
                        : mesh_call(ctx, &contract, inputs, 2, NULL, &result);
                    if (bits < required_bits) {
                        const MeshAccounting after = mesh_context_usage(ctx);
                        assert(status == MESH_BUDGET && result == values[0]);
                        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
                    } else {
                        MeshValueInfo info;
                        MeshBlob text = {0};
                        assert(status == MESH_OK && result != values[0]);
                        assert(mesh_value_describe(result, &info) == MESH_OK && info.domain == domains[i]);
                        assert(info.coefficient_bits_upper == 321);
                        assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &text) == MESH_OK);
                        assert(text.size == (size_t)length && memcmp(text.data, expected, text.size) == 0);
                        mesh_blob_release(ctx, &text);
                        mesh_value_release(result);
                    }
                }
                if (rational && bits == required_bits)
                    check_grouped_contraction_chain(ctx, inputs, &contract);
            }
            mesh_value_release(values[1]);
            mesh_value_release(values[0]);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
        binary_oracle("S16.grouped.contract.v1", domains[i], domains[i], domains[i], "wide-reversed", 2);
    }
}

static void test_grouped_point_oracle(void)
{
    const MeshAxisGroup groups[] = {{20, 2, 2}, {7, 1, 3}};
    const int numerators[] = {-3, 1, 1, 4, -2};
    const uint32_t two = 2;
    MeshNumberInput coefficients[5];
    uint32_t magnitudes[5];
    for (size_t enclosed = 0; enclosed < 2; ++enclosed) {
        const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        for (size_t i = 0; i < 5; ++i) {
            const int integer = numerators[i];
            magnitudes[i] = (uint32_t)(integer < 0 ? -integer : integer);
            coefficients[i] = (MeshNumberInput){
                .numerator = {integer < 0 ? -1 : 1, 1, magnitudes + i}, .denominator = {1, 1, &two},
                .interval = {(double)integer / 2, (double)integer / 2 + 0.25},
            };
        }
        const MeshGroupedProductInput input = {domain, groups, 2, coefficients, 5};
        MeshConfig config = mesh_config_default();
        MeshContext *ctx = NULL;
        MeshValue *model = NULL;
        config.budget.max_coefficient_bits = enclosed ? 64 : 6;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &model) == MESH_OK);
        const MeshValue *args[] = {model};
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        uint64_t counts[5] = {0};
        const MeshAttr attr = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {counts, 5}}};
        const MeshRequest eval = {"function.evaluate_counts", &attr, 1};
        for (size_t point = 0; point < 12; ++point) {
            const size_t factor[] = {(point % 4) & 1u, (point % 4) >> 1, 2 + point / 4};
            memset(counts, 0, sizeof counts);
            for (size_t i = 0; i < 3; ++i)
                ++counts[factor[i]];
            for (size_t pinned = 0; pinned < 2; ++pinned) {
                MeshValue *result = NULL;
                const MeshApiStatus status = pinned
                    ? mesh_call_specialist(ctx, "S16.grouped.evaluate_counts.v1", &eval, args, 1, &policy, &result)
                    : mesh_call(ctx, &eval, args, 1, &policy, &result);
                assert(status == MESH_OK);
                if (enclosed) {
                    MeshInterval bounds;
                    assert(mesh_value_get_interval(ctx, result, &bounds) == MESH_OK);
                    for (unsigned corner = 0; corner < 8; ++corner) {
                        int corner_value = 1;
                        for (size_t i = 0; i < 3; ++i)
                            corner_value *= 2 * numerators[factor[i]] + (int)((corner >> i) & 1u);
                        const double expected = (double)corner_value / 64;
                        assert(bounds.lower <= expected && expected <= bounds.upper);
                    }
                } else {
                    int value = numerators[factor[0]] * numerators[factor[1]] * numerators[factor[2]];
                    int denominator = 8;
                    while (denominator > 1 && value % 2 == 0) {
                        denominator /= 2;
                        value /= 2;
                    }
                    char expected[32];
                    if (denominator == 1)
                        snprintf(expected, sizeof expected, "%d", value);
                    else
                        snprintf(expected, sizeof expected, "%d/%d", value, denominator);
                    MeshBlob text = {0};
                    assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &text) == MESH_OK);
                    assert(!strcmp(text.data, expected));
                    mesh_blob_release(ctx, &text);
                }
                mesh_value_release(result);
            }
        }

        unary_oracle("S16.grouped.evaluate_counts.v1", domain, domain, "mixed-arity-points", 12);
        /* Same total count, assigned to the wrong groups. */
        const uint64_t invalid[] = {1, 0, 2, 0, 0};
        memcpy(counts, invalid, sizeof counts);
        MeshValue *unchanged = model;
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_call(ctx, &eval, args, 1, &policy, &unchanged) == MESH_INVALID && unchanged == model);
        counts[0] = UINT64_MAX;
        assert(mesh_call_specialist(ctx, "S16", &eval, args, 1, &policy, &unchanged) == MESH_INVALID);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(unchanged == model && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        mesh_value_release(model);
        assert(mesh_context_destroy(ctx) == MESH_OK);
        if (!enclosed) {
            const uint64_t valid[] = {1, 1, 0, 1, 0};
            memcpy(counts, valid, sizeof counts);
            config.budget.max_coefficient_bits = 5;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            assert(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &model) == MESH_OK);
            const MeshValue *limited[] = {model};
            unchanged = model;
            assert(mesh_call_specialist(ctx, "S16", &eval, limited, 1, &policy, &unchanged) == MESH_BUDGET);
            assert(mesh_call(ctx, &eval, limited, 1, &policy, &unchanged) == MESH_BUDGET && unchanged == model);
            mesh_value_release(model);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void test_grouped_unit_point(void)
{
    const MeshAxisGroup axis = {0, UINT64_MAX, 2};
    const int64_t factors[] = {-1, 1};
    const MeshGroupedProductI64Input input = {&axis, 1, factors, 2};
    const uint64_t multiplicities[] = {UINT64_MAX, 0};
    const MeshAttr counts = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {multiplicities, 2}}};
    const MeshRequest eval = {"function.evaluate_counts", &counts, 1};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *result = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &model) == MESH_OK);
    const MeshValue *args[] = {model};
    assert(mesh_call_specialist(ctx, "S16.grouped.evaluate_counts.v1", &eval, args, 1, NULL, &result) == MESH_OK);
    int64_t value = 0;
    assert(mesh_value_get_i64(ctx, result, &value) == MESH_OK && value == -1);
    unary_oracle("S16.grouped.evaluate_counts.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, "unit-exponent-cap", 1);
    mesh_value_release(result);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_grouped_result(MeshContext *ctx, MeshValue *result, MeshDomain domain, int64_t lower,
                                 int64_t upper, int64_t denominator)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval interval;
        assert(mesh_value_get_interval(ctx, result, &interval) == MESH_OK);
        assert(interval.lower <= (double)lower / denominator && interval.upper >= (double)upper / denominator);
    } else if (domain == MESH_DOMAIN_Q) {
        while (denominator > 1 && lower % 2 == 0) {
            lower /= 2;
            denominator /= 2;
        }
        char expected[64];
        if (denominator == 1)
            snprintf(expected, sizeof expected, "%" PRId64, lower);
        else
            snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, lower, denominator);
        MeshBlob value = {0};
        assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &value) == MESH_OK);
        assert(value.size == strlen(expected) && !memcmp(value.data, expected, value.size));
        mesh_blob_release(ctx, &value);
    } else {
        int64_t value;
        assert(mesh_value_get_i64(ctx, result, &value) == MESH_OK);
        assert(value == (domain == MESH_DOMAIN_BOOL ? lower != 0 : lower));
    }
}

static void test_grouped_dense_reductions(void)
{
    const MeshAxisGroup groups[] = {{20, 2, 2}, {7, 1, 3}};
    const uint32_t magnitudes[2][5] = {{2, 1, 4, 0, 3}, {1, 3, 2, 1, 1}}, one = 1, two = 2;
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_BOOL, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    const MeshRequest requests[] = {{.operation_id = "function.sum"}, {.operation_id = "function.contract"}};
    const char *pins[] = {"S16.grouped.sum.v1", "S16.grouped.contract.v1"};
    for (size_t shape = 0; shape < sizeof domains / sizeof *domains; ++shape) {
        const MeshDomain domain = domains[shape];
        const bool boolean = domain == MESH_DOMAIN_BOOL;
        const bool rational = domain == MESH_DOMAIN_Q, enclosed = domain == MESH_DOMAIN_INTERVAL;
        const int64_t denominator = rational || enclosed ? 8 : 1;
        int64_t factors[2][5], upper[2][5];
        MeshNumberInput encoded[2][5] = {0};
        MeshValue *inputs[2] = {0};
        MeshContext *ctx = NULL;
        MeshConfig config = mesh_config_default();
        if (rational)
            config.budget.work_units = UINT32_MAX;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshPolicy policy = mesh_policy_default();
        if (enclosed)
            policy.precision = MESH_PRECISION_ENCLOSED;
        for (size_t i = 0; i < 2; ++i) {
            for (size_t k = 0; k < 5; ++k) {
                const uint32_t *magnitude = boolean ? &one : &magnitudes[i][k];
                const int sign = !magnitudes[i][k] || (boolean && k == i) ? 0
                               : ((domain == MESH_DOMAIN_Z || rational) && (k + i) % 2) ? -1 : 1;
                factors[i][k] = sign * (int64_t)*magnitude;
                upper[i][k] = factors[i][k] + (enclosed && (k + i) % 2 == 0);
                if (enclosed)
                    encoded[i][k].interval = (MeshInterval){(double)factors[i][k] / 2, (double)upper[i][k] / 2};
                else if (sign) {
                    encoded[i][k].numerator = (MeshIntegerInput){sign, 1, magnitude};
                    if (rational)
                        encoded[i][k].denominator = (MeshIntegerInput){1, 1, &two};
                }
            }
            const MeshGroupedProductInput input = {domain, groups, 2, encoded[i], 5};
            assert(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, inputs + i) == MESH_OK);
        }
        const MeshValue *args[] = {inputs[0], inputs[1]};
        int64_t expected[2] = {0}, expected_upper[2] = {0};
        for (size_t x = 0; x < 12; ++x) {
            const size_t f[] = {x & 1u, (x >> 1) & 1u, 2 + x / 4};
            const int64_t left = factors[0][f[0]] * factors[0][f[1]] * factors[0][f[2]];
            const int64_t right = factors[1][f[0]] * factors[1][f[1]] * factors[1][f[2]];
            expected[0] += left;
            expected[1] += left * right;
            /* The interval fixture is nonnegative, so monotonicity gives
             * the full range from the two simultaneous endpoint tables. */
            const int64_t left_upper = upper[0][f[0]] * upper[0][f[1]] * upper[0][f[2]];
            const int64_t right_upper = upper[1][f[0]] * upper[1][f[1]] * upper[1][f[2]];
            expected_upper[0] += left_upper;
            expected_upper[1] += left_upper * right_upper;
            uint64_t counts[5] = {0};
            for (size_t j = 0; j < 3; ++j)
                ++counts[f[j]];
            const MeshAttr attr = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {counts, 5}}};
            const MeshRequest evaluate = {"function.evaluate_counts", &attr, 1};
            MeshValue *value = NULL;
            assert(mesh_call_specialist(ctx, "S16.grouped.evaluate_counts.v1", &evaluate, args, 1, &policy, &value) ==
                   MESH_OK);
            check_grouped_result(ctx, value, domain, left, left_upper, denominator);
            mesh_value_release(value);
        }
        /* The separate wide-reversed fixture checks rational contraction
         * within one portable work budget. Its multiprecision admission
         * cannot be combined here with both rational sum calls on i386. */
        for (size_t i = 0; i < (rational ? 1u : 2u); ++i)
            for (size_t pinned = 0; pinned < 2; ++pinned) {
                MeshValue *result = NULL;
                const MeshApiStatus status = pinned
                    ? mesh_call_specialist(ctx, pins[i], requests + i, args, i + 1, &policy, &result)
                    : mesh_call(ctx, requests + i, args, i + 1, &policy, &result);
                assert(status == MESH_OK);
                check_grouped_result(ctx, result, domain, expected[i], expected_upper[i],
                                     i ? denominator * denominator : denominator);
                mesh_value_release(result);
            }
        unary_oracle("S16.grouped.evaluate_counts.v1", domain, domain, "dense-reductions", 12);
        unary_oracle(pins[0], domain, domain, "dense-reductions", 1);
        if (!rational)
            binary_oracle(pins[1], domain, domain, domain, "dense-reductions", 1);
        mesh_value_release(inputs[0]);
        mesh_value_release(inputs[1]);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static int64_t tropical_dense(const int64_t table[21], const uint64_t point[3], size_t *winner)
{
    int64_t best = INT64_MAX;
    for (size_t row = 0; row < 3; ++row) {
        const int64_t *local = table + row * 7;
        const int64_t a = local[point[0]], b = local[3 + point[1]], c = local[5 + point[2]];
        if (a == INT64_MAX || b == INT64_MAX || c == INT64_MAX)
            continue;
        const int64_t sum = a + b + c;
        if (sum < best) {
            best = sum;
            *winner = row;
        }
    }
    return best;
}

static void check_tropical_number(MeshContext *ctx, MeshValue *number, int64_t units, bool rational)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, number, "text/canonical", NULL, 0, &text) == MESH_OK);
    char expected[48];
    if (units == INT64_MAX)
        snprintf(expected, sizeof expected, "+inf");
    else if (rational && units % 2)
        snprintf(expected, sizeof expected, "%" PRId64 "/2", units);
    else
        snprintf(expected, sizeof expected, "%" PRId64, rational ? units / 2 : units);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
    mesh_value_release(number);
}

static void test_tropical_domains(bool rational)
{
    const char *sample = rational ? "rational-tropical" : "integer-tropical";
    const uint64_t axes[] = {31, 6, 85}, arities[] = {3, 2, 2};
    /* Term zero and term one tie globally at different points. The third
     * term has no feasible assignment and some points have no finite term. */
    const int64_t table[] = {3, -4, INT64_MAX, 2, -3, 1, 1,
                              -3, 5, 2, INT64_MAX, -3, 0, 5,
                              INT64_MAX, INT64_MAX, INT64_MAX, -20, -9, -10, -12};
    int64_t values[21];
    bool infinity[21];
    uint32_t magnitude[21];
    const uint32_t half = 2;
    MeshNumberInput coefficients[21] = {0};
    for (size_t i = 0; i < 21; ++i) {
        infinity[i] = table[i] == INT64_MAX;
        coefficients[i].positive_infinity = infinity[i];
        values[i] = infinity[i] ? 0 : table[i];
        magnitude[i] = (uint32_t)(values[i] < 0 ? -values[i] : values[i]);
        if (values[i]) {
            coefficients[i].numerator = (MeshIntegerInput){values[i] < 0 ? -1 : 1, 1, &magnitude[i]};
            coefficients[i].denominator = (MeshIntegerInput){1, 1, &half};
        }
    }
    const MeshTropicalI64Input integer = {{axes, arities, 3, 3, values, 21}, infinity, 21};
    const MeshCpInput exact = {MESH_DOMAIN_MINPLUS, axes, arities, 3, 3, coefficients, 21};
    const char *format = "function.cp_tropical@1";
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *source = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, format, rational ? (const void *)&exact : &integer,
                             rational ? sizeof exact : sizeof integer, &source) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(source, &info) == MESH_OK && info.domain == MESH_DOMAIN_MINPLUS);
    assert(info.logical_axis_count == 3 && info.rank_upper == 3);
    const MeshValue *args[] = {source};
    uint64_t point[3] = {0};
    MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 3}}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    uint64_t witness_check[3] = {0};
    int64_t minimum = INT64_MAX;
    size_t minimum_row = SIZE_MAX;
    for (uint64_t i = 0; i < 12; ++i) {
        point[0] = i / 4;
        point[1] = i / 2 % 2;
        point[2] = i % 2;
        size_t row = SIZE_MAX;
        const int64_t expected = tropical_dense(table, point, &row);
        if (expected < minimum || (expected == minimum && row < minimum_row)) {
            minimum = expected;
            minimum_row = row;
            memcpy(witness_check, point, sizeof point);
        }
        MeshValue *result = NULL;
        const MeshApiStatus status = i % 2 ? mesh_call(ctx, &evaluate, args, 1, NULL, &result) :
            mesh_call_specialist(ctx, "S34.tropical.evaluate.v1", &evaluate, args, 1, NULL, &result);
        assert(status == MESH_OK);
        check_tropical_number(ctx, result, expected, rational);
    }
    assert(minimum == -6 && minimum_row == 0);
    unary_oracle("S34.tropical.evaluate.v1", MESH_DOMAIN_MINPLUS, MESH_DOMAIN_MINPLUS, sample, 6);
    MeshAttr mode = {"mode", MESH_ATTR_STRING, {.string = "min_with_witness"}};
    const MeshRequest extrema = {"function.extrema", &mode, 1};
    MeshValue *result = NULL, *child = NULL;
    assert(mesh_call_specialist(ctx, "S34.tropical.extrema.v1", &extrema, args, 1, NULL, &result) == MESH_OK);
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    check_tropical_number(ctx, child, minimum, rational);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    int64_t row;
    assert(mesh_value_get_i64(ctx, child, &row) == MESH_OK && (size_t)row == minimum_row);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 2, &child) == MESH_OK);
    MeshBlob coordinates = {0};
    assert(mesh_value_export(ctx, child, "array/row-major-u64", NULL, 0, &coordinates) == MESH_OK);
    assert(coordinates.size == sizeof witness_check && !memcmp(coordinates.data, witness_check, coordinates.size));
    mesh_blob_release(ctx, &coordinates);
    mesh_value_release(child);
    assert(mesh_value_describe(result, &info) == MESH_OK && info.domain == MESH_DOMAIN_Z);
    mesh_value_release(result);
    unary_oracle("S34.tropical.extrema.v1", MESH_DOMAIN_MINPLUS, MESH_DOMAIN_Z, sample, 3);

    mode.as.string = "min";
    assert(mesh_call_specialist(ctx, "S34.tropical.extrema.v1", &extrema, args, 1, NULL, &result) == MESH_OK);
    check_tropical_number(ctx, result, minimum, rational);
    unary_oracle("S34.tropical.extrema.v1", MESH_DOMAIN_MINPLUS, MESH_DOMAIN_MINPLUS, sample, 1);
    uint64_t fixed[] = {85, 31, 6}, locations[] = {1, 0, 1};
    MeshAttr selection[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {fixed, 2}}},
                             {"indices", MESH_ATTR_U64_LIST, {.u64_list = {locations, 2}}}};
    const MeshRequest condition = {"function.condition", selection, 2};
    MeshValue *restricted = NULL;
    assert(mesh_call_specialist(ctx, "S34.tropical.condition.v1", &condition, args, 1, NULL, &restricted) == MESH_OK);
    MeshAxisGroup axis;
    assert(mesh_value_axis_group(restricted, "domain", 0, &axis) == MESH_OK);
    assert(axis.id_base == axes[1] && axis.arity == arities[1]);
    const MeshValue *limited[] = {restricted};
    indices.as.u64_list.length = 1;
    for (uint64_t i = 0; i < 2; ++i) {
        const uint64_t full[] = {0, i, 1};
        size_t best_row = SIZE_MAX;
        point[0] = i;
        assert(mesh_call(ctx, &evaluate, limited, 1, NULL, &result) == MESH_OK);
        check_tropical_number(ctx, result, tropical_dense(table, full, &best_row), rational);
    }
    mesh_value_release(restricted);
    unary_oracle("S34.tropical.condition.v1", MESH_DOMAIN_MINPLUS, MESH_DOMAIN_MINPLUS, sample, 2);

    selection[0].as.u64_list.length = selection[1].as.u64_list.length = 3;
    assert(mesh_call(ctx, &condition, args, 1, NULL, &restricted) == MESH_OK);
    const MeshValue *constant[] = {restricted};
    indices.as.u64_list.length = 0;
    const uint64_t fixed_point[] = {locations[1], locations[2], locations[0]};
    size_t ignored = SIZE_MAX;
    assert(mesh_call(ctx, &evaluate, constant, 1, NULL, &result) == MESH_OK);
    check_tropical_number(ctx, result, tropical_dense(table, fixed_point, &ignored), rational);
    mesh_value_release(restricted);

    MeshValue *unchanged = source;
    fixed[0] = fixed[1];
    assert(mesh_call_specialist(ctx, "S34.tropical.condition.v1", &condition, args, 1, NULL, &unchanged) == MESH_INVALID);
    fixed[0] = 85;
    locations[0] = 2;
    assert(mesh_call_specialist(ctx, "S34.tropical.condition.v1", &condition, args, 1, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    indices.as.u64_list.length = 3;
    point[0] = 3;
    assert(mesh_call_specialist(ctx, "S34.tropical.evaluate.v1", &evaluate, args, 1, NULL, &unchanged) == MESH_INVALID);
    mode.as.string = "max";
    assert(mesh_call_specialist(ctx, "S34.tropical.extrema.v1", &extrema, args, 1, NULL, &unchanged) == MESH_NO_ROUTE);
    assert(unchanged == source);
    if (rational) {
        const uint64_t duplicate[] = {31, 6, 31};
        MeshCpInput malformed = exact;
        malformed.axis_ids = duplicate;
        assert(mesh_value_import(ctx, format, &malformed, sizeof malformed, &unchanged) == MESH_INVALID);
        malformed = exact;
        malformed.domain = MESH_DOMAIN_Q;
        assert(mesh_value_import(ctx, format, &malformed, sizeof malformed, &unchanged) == MESH_INVALID);
    } else {
        MeshTropicalI64Input malformed = integer;
        malformed.infinity_count = 20;
        assert(mesh_value_import(ctx, format, &malformed, sizeof malformed, &unchanged) == MESH_INVALID);
        malformed = integer;
        malformed.cp.coefficient_count = 20;
        malformed.infinity_count = 20;
        assert(mesh_value_import(ctx, format, &malformed, sizeof malformed, &unchanged) == MESH_INVALID);
    }
    assert(unchanged == source);

    const MeshCpInput empty = {MESH_DOMAIN_MINPLUS, axes, arities, 3, 0, NULL, 0};
    MeshValue *infeasible = NULL;
    assert(mesh_value_import(ctx, format, &empty, sizeof empty, &infeasible) == MESH_OK);
    const MeshValue *no_terms[] = {infeasible};
    mode.as.string = "min_with_witness";
    assert(mesh_call_specialist(ctx, "S34.tropical.extrema.v1", &extrema, no_terms, 1, NULL, &unchanged) ==
           MESH_INVALID);
    assert(unchanged == source);
    mode.as.string = "min";
    assert(mesh_call(ctx, &extrema, no_terms, 1, NULL, &result) == MESH_OK);
    check_tropical_number(ctx, result, INT64_MAX, rational);
    mesh_value_release(infeasible);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_tropical_scalar_width(void)
{
    const int64_t coefficient = -1;
    const MeshTropicalI64Input input = {{NULL, NULL, 0, 1, &coefficient, 1}, NULL, 0};
    MeshConfig config = mesh_config_default();
    config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    MeshValue *scalar = NULL, *result = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp_tropical@1", &input, sizeof input, &scalar) == MESH_OK);
    const MeshValue *args[] = {scalar};
    const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {NULL, 0}}};
    const MeshRequest evaluate = {"function.evaluate", &indices, 1};
    const MeshApiStatus status = mesh_call_specialist(ctx, "S34.tropical.evaluate.v1", &evaluate, args, 1, NULL, &result);
    if (status != MESH_OK)
        fprintf(stderr, "S34 scalar at one-bit cap returned %s (%s)\n", mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    check_tropical_number(ctx, result, coefficient, false);
    unary_oracle("S34.tropical.evaluate.v1", MESH_DOMAIN_MINPLUS, MESH_DOMAIN_MINPLUS, "axisless-cap", 1);
    const MeshAttr mode = {"mode", MESH_ATTR_STRING, {.string = "min"}};
    const MeshRequest extrema = {"function.extrema", &mode, 1};
    assert(mesh_call_specialist(ctx, "S34.tropical.extrema.v1", &extrema, args, 1, NULL, &result) == MESH_OK);
    check_tropical_number(ctx, result, coefficient, false);
    unary_oracle("S34.tropical.extrema.v1", MESH_DOMAIN_MINPLUS, MESH_DOMAIN_MINPLUS, "axisless-cap", 1);
    mesh_value_release(scalar);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void test_interval_cp_binary64_rollback(void)
{
    const uint64_t axis = 17, arity = 2;
    const MeshNumberInput values[] = {{.interval = {1, 1}}, {.interval = {2, 3}}};
    const MeshCpInput input = {MESH_DOMAIN_INTERVAL, &axis, &arity, 1, 1, values, 2};
    MeshAttr block[] = {{.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = 0},
                        {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 1},
                        {.key = "rounding", .kind = MESH_ATTR_STRING, .as.string = "nearest-even"}};
    const char *target = "array/row-major-f64";
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = 3 * sizeof(double);
    MeshContext *ctx = NULL;
    MeshValue *field = NULL;
    MeshBlob output = {0};
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &field) == MESH_OK);
    assert(mesh_value_export(ctx, field, target, block, 3, &output) == MESH_OK);
    assert(output.size == sizeof(double) && *(const double *)output.data == 1);
    const MeshBlob prior = output;
    const MeshAccounting before = mesh_context_usage(ctx);
    /* The first requested point is representable. The second is not a point. */
    block[1].as.u64 = 2;
    assert(mesh_value_export(ctx, field, target, block, 3, &output) == MESH_GUARANTEE);
    assert(mesh_context_diagnostic(ctx).code == MESH_GUARANTEE);
    assert(output.data == prior.data && output._owned == prior._owned && output.size == prior.size);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work > before.charged_work);
    assert(*(const double *)output.data == 1);
    MeshBlob retry = {0};
    block[1].as.u64 = 1;
    assert(mesh_value_export(ctx, field, target, block, 3, &retry) == MESH_OK);
    assert(retry.size == sizeof(double) && *(const double *)retry.data == 1);
    assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes + sizeof(double));
    mesh_blob_release(ctx, &retry);
    mesh_blob_release(ctx, &output);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("CP binary64 export refused a late nonpoint with MESH_GUARANTEE and preserved its prior blob.");
}

static void test_v2_normalized_distributions(void)
{
    const uint64_t axes[] = {8, 2}, arities[] = {2, 2}, ranks[] = {1, 1, 1};
    const int64_t weights[] = {1, 3, 2, 5};
    const uint32_t one = 1, denominators[] = {2, 3, 5, 7}, two = 2;
    const MeshNumberInput observable[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &denominators[0]}},
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &denominators[1]}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &denominators[2]}},
        {.numerator = {1, 1, &two}, .denominator = {1, 1, &denominators[3]}},
    };
    const MeshCpI64Input cp_weights = {axes, arities, 2, 1, weights, 4};
    const MeshTtI64Input tt_weights = {axes, arities, ranks, 2, weights, 4};
    const MeshCpInput cp_observable = {MESH_DOMAIN_Q, axes, arities, 2, 1, observable, 4};
    const MeshTtInput tt_observable = {MESH_DOMAIN_Q, axes, arities, ranks, 2, observable, 4};
    const MeshRequest normalize = {"distribution.normalize", NULL, 0};
    const MeshRequest expectation = {"distribution.expectation_unit_mass", NULL, 0};
    const MeshWorkPolicy policies[] = {MESH_WORK_GUARANTEED, MESH_WORK_INCREMENTAL};
    for (size_t i = 0; i < sizeof policies / sizeof *policies; ++i) {
        for (size_t train = 0; train < 2; ++train) {
            MeshConfig base = mesh_config_default();
            base.budget.work_units = 200000;
            const MeshContextConfigV2 config = {
                MESH_CONTEXT_CONFIG_V2_VERSION, base, MESH_WORK_MODEL_V2, policies[i], base.budget.work_units,
            };
            const char *format = train ? "function.tt@1" : "function.cp@1";
            const char *normalize_pin = train ? "S18.tt.normalize.v1" : "S15.cp.normalize.v1";
            const char *expectation_pin = train ? "S18.tt.expectation_unit_mass.v1"
                                                : "S15.cp.expectation_unit_mass.v1";
            MeshContext *ctx = NULL;
            MeshValue *weight = NULL, *obs = NULL, *normalized = NULL, *result = NULL;
            assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
            if (train) {
                assert(mesh_value_import(ctx, format, &tt_weights, sizeof tt_weights, &weight) == MESH_OK);
                assert(mesh_value_import(ctx, format, &tt_observable, sizeof tt_observable, &obs) == MESH_OK);
            } else {
                assert(mesh_value_import(ctx, format, &cp_weights, sizeof cp_weights, &weight) == MESH_OK);
                assert(mesh_value_import(ctx, format, &cp_observable, sizeof cp_observable, &obs) == MESH_OK);
            }
            const MeshValue *source[] = {weight};
            assert(mesh_call_specialist(ctx, normalize_pin, &normalize, source, 1, NULL, &normalized) == MESH_OK);
            const MeshValue *inputs[] = {normalized, obs};
            assert(mesh_call_specialist(ctx, expectation_pin, &expectation, inputs, 2, NULL, &result) == MESH_OK);
            /* The mass is (1+3)(2+5). The weighted observable separates
             * as (1/2-3/3)(2/5+10/7), giving -8/245 after normalization. */
            MeshBlob blob = {0};
            assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &blob) == MESH_OK);
            assert(blob.size == 6 && memcmp(blob.data, "-8/245", 6) == 0);
            mesh_blob_release(ctx, &blob);
            mesh_value_release(result);
            mesh_value_release(normalized);
            mesh_value_release(obs);
            mesh_value_release(weight);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

int main(void)
{
    test_v2_normalized_distributions();
    test_interval_cp_binary64_rollback();
    test_tropical_domains(false);
    test_tropical_domains(true);
    check_tropical_scalar_width();
    test_rational_point_admission();
    test_certified_product();
    test_empty_condition();
    test_cp_pointwise_routes();
    test_rational_probability_budget();
    test_enclosed_unit_mass();
    test_rectangular_semiring_contraction();
    test_grouped_asymmetric_contraction();
    test_grouped_point_oracle();
    test_grouped_unit_point();
    test_grouped_dense_reductions();
    MeshContext *ctx = NULL;
    MeshValue *f = NULL, *total = NULL, *eval = NULL;
    const uint64_t axes[] = {0, 1}, arities[] = {2, 2}, indices[] = {0, 1};
    const int64_t coeff[] = {1, 2, 3, 4, 2, 0, 1, 1};
    MeshCpI64Input cp = {axes, arities, 2, 2, coeff, 8};
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &f) == MESH_OK);
    MeshRequest sum = {"function.sum", NULL, 0};
    const MeshValue *inputs[] = {f};
    assert(mesh_call_specialist(ctx, "S15.cp.sum.v1", &sum, inputs, 1, NULL, &total) == MESH_OK);
    int64_t got = 0;
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 25);
    unary_oracle("S15.cp.sum.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, "rank-two-dense", 1);
    MeshAttr index = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {indices, 2}};
    MeshRequest get = {"function.evaluate", &index, 1};
    assert(mesh_call_specialist(ctx, "S15.cp.evaluate.v1", &get, inputs, 1, NULL, &eval) == MESH_OK);
    assert(mesh_value_get_i64(ctx, eval, &got) == MESH_OK && got == 6);
    unary_oracle("S15.cp.evaluate.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, "rank-two-dense", 1);
    mesh_value_release(eval);
    mesh_value_release(total);
    MeshAttr tile[] = {{.key = "offset", .kind = MESH_ATTR_U64, .as.u64 = 1},
                       {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshBlob block = {0};
    assert(mesh_value_export(ctx, f, "array/row-major-i64", tile, 2, &block) == MESH_OK);
    assert(block.size == 2 * sizeof(int64_t));
    const int64_t *entries = block.data;
    assert(entries[0] == 6 && entries[1] == 6);
    mesh_blob_release(ctx, &block);
    const MeshAttr floating_tile[] = {tile[0], tile[1],
        {.key = "rounding", .kind = MESH_ATTR_STRING, .as.string = "nearest-even"}};
    assert(mesh_value_export(ctx, f, "array/row-major-f64", floating_tile, 3, &block) == MESH_OK);
    assert(block.size == 2 * sizeof(double));
    const double *floats = block.data;
    assert(floats[0] == 6 && floats[1] == 6);
    mesh_blob_release(ctx, &block);
    const MeshValue *pair[] = {f, f};
    MeshValue *prod = NULL, *contract = NULL;
    MeshRequest mul = {"function.multiply", NULL, 0}, con = {"function.contract", NULL, 0};
    assert(mesh_call(ctx, &mul, pair, 2, NULL, &prod) == MESH_OK);
    assert(mesh_call(ctx, &con, pair, 2, NULL, &contract) == MESH_OK);
    assert(mesh_value_get_i64(ctx, contract, &got) == MESH_OK && got == 161);
    mesh_value_release(contract);
    mesh_value_release(prod);
    MeshRequest add = {"function.add", NULL, 0};
    assert(mesh_call(ctx, &add, pair, 2, NULL, &prod) == MESH_OK);
    const MeshValue *pi[] = {prod};
    assert(mesh_call(ctx, &sum, pi, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 50);
    mesh_value_release(total);
    mesh_value_release(prod);
    const uint64_t ax[] = {0}, ix[] = {0};
    MeshAttr selection[] = {{.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ax, 1}},
                            {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ix, 1}}};
    MeshRequest cond = {"function.condition", selection, 2},
                fused = {"function.sum_conditioned", selection, 2};
    MeshValue *v = NULL;
    assert(mesh_call_specialist(ctx, "S15.cp.condition.v1", &cond, inputs, 1, NULL, &v) == MESH_OK);
    const MeshValue *vi[] = {v};
    assert(mesh_call(ctx, &sum, vi, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 11);
    unary_oracle("S15.cp.condition.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, "rank-two-slice", 1);
    mesh_value_release(total);
    mesh_value_release(v);
    assert(mesh_call_specialist(ctx, "S15.cp.sum_conditioned.v1", &fused, inputs, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 11);
    unary_oracle("S15.cp.sum_conditioned.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, "rank-two-slice", 1);
    mesh_value_release(total);
    mesh_value_release(f);
    MeshAxisGroup group = {0, 8, 2};
    int64_t factors[] = {1, 3};
    MeshGroupedProductI64Input grouped = {&group, 1, factors, 2};
    assert(mesh_value_import(ctx, "function.grouped_product@1", &grouped, sizeof grouped, &v) == MESH_OK);
    const MeshValue *gi[] = {v};
    assert(mesh_call(ctx, &sum, gi, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 65536);
    mesh_value_release(total);
    const uint64_t counts[] = {5, 3};
    MeshAttr cnt = {.key = "counts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {counts, 2}};
    MeshRequest evc = {"function.evaluate_counts", &cnt, 1};
    assert(mesh_call(ctx, &evc, gi, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 27);
    mesh_value_release(total);
    const MeshValue *gg[] = {v, v};
    assert(mesh_call(ctx, &con, gg, 2, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 100000000);
    mesh_value_release(total);
    mesh_value_release(v);
    int64_t tropical[] = {3, 1, 0, 2, 0, 5, 3, 4};
    MeshTropicalI64Input ti = {{axes, arities, 2, 2, tropical, 8}, NULL, 0};
    assert(mesh_value_import(ctx, "function.cp_tropical@1", &ti, sizeof ti, &v) == MESH_OK);
    const MeshValue *tv[] = {v};
    assert(mesh_call(ctx, &get, tv, 1, NULL, &eval) == MESH_OK);
    assert(mesh_value_get_i64(ctx, eval, &got) == MESH_OK && got == 4);
    mesh_value_release(eval);
    MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "min_with_witness"};
    MeshRequest min = {"function.extrema", &mode, 1};
    assert(mesh_call(ctx, &min, tv, 1, NULL, &total) == MESH_OK);
    MeshValue *minimum = NULL;
    assert(mesh_tuple_get(ctx, total, 0, &minimum) == MESH_OK);
    assert(mesh_value_get_i64(ctx, minimum, &got) == MESH_OK && got == 1);
    mesh_value_release(minimum);
    mesh_value_release(total);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 4;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &f) == MESH_OK);
    const MeshValue *pp[] = {f, f};
    MeshRequest expectation = {"distribution.expectation", NULL, 0},
                normalize = {"distribution.normalize", NULL, 0};
    /* The expanded weights are 5, 6, 6 and 8. Their squared sum is 161. */
    const char *masses[] = {"1/5", "6/25", "6/25", "8/25"};
    for (unsigned pinned = 0; pinned < 2; ++pinned) {
        total = NULL;
        const MeshApiStatus status = pinned
            ? mesh_call_specialist(ctx, "S15.cp.expectation.v1", &expectation, pp, 2, NULL, &total)
            : mesh_call(ctx, &expectation, pp, 2, NULL, &total);
        assert(status == MESH_OK);
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, total, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(text.size == 6 && memcmp(text.data, "161/25", text.size) == 0);
        mesh_blob_release(ctx, &text);
        mesh_value_release(total);
        if (pinned)
            binary_oracle("S15.cp.expectation.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Z, MESH_DOMAIN_Q, "dense-weights", 1);

        const MeshApiStatus normalize_status = pinned
            ? mesh_call_specialist(ctx, "S15.cp.normalize.v1", &normalize, pp, 1, NULL, &v)
            : mesh_call(ctx, &normalize, pp, 1, NULL, &v);
        assert(normalize_status == MESH_OK);
        const MeshValue *normalized[] = {v};
        assert(mesh_call(ctx, &sum, normalized, 1, NULL, &total) == MESH_OK);
        assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 1);
        mesh_value_release(total);
        for (size_t i = 0; i < sizeof masses / sizeof *masses; ++i) {
            const uint64_t point[] = {i / 2, i % 2};
            const MeshAttr at = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
            const MeshRequest evaluate = {"function.evaluate", &at, 1};
            assert(mesh_call(ctx, &evaluate, normalized, 1, NULL, &eval) == MESH_OK);
            assert(mesh_value_export(ctx, eval, "text/canonical", NULL, 0, &text) == MESH_OK);
            assert(text.size == strlen(masses[i]) && memcmp(text.data, masses[i], text.size) == 0);
            mesh_blob_release(ctx, &text);
            mesh_value_release(eval);
        }
        if (pinned) {
            unary_oracle("S15.cp.normalize.v1", MESH_DOMAIN_Z, MESH_DOMAIN_Q, "dense-weights", 5);
            const MeshValue *qq[] = {v, v};
            const MeshRequest unit_mass = {.operation_id = "distribution.expectation_unit_mass"};
            const MeshRequest *requests[] = {&unit_mass, &con};
            const char *pins[] = {"S15.cp.expectation_unit_mass.v1", "S15.cp.contract.v1"};
            for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
                /* The four independent probabilities have squared sum 161/625. */
                assert(mesh_call_specialist(ctx, pins[i], requests[i], qq, 2, NULL, &total) == MESH_OK);
                assert(mesh_value_export(ctx, total, "text/canonical", NULL, 0, &text) == MESH_OK);
                assert(text.size == 7 && !memcmp(text.data, "161/625", text.size));
                mesh_blob_release(ctx, &text);
                mesh_value_release(total);
                binary_oracle(pins[i], MESH_DOMAIN_Q, MESH_DOMAIN_Q, MESH_DOMAIN_Q, "dense-normalized-weights", 1);
            }
        }
        mesh_value_release(v);
    }
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    uint64_t oneaxis[] = {7}, arity[] = {2};
    uint32_t one[] = {1}, two[] = {2};
    MeshNumberInput rational[2] = {0};
    for (size_t i = 0; i < 2; i++) {
        rational[i].numerator = (MeshIntegerInput){1, 1, one};
        rational[i].denominator = (MeshIntegerInput){1, 1, two};
    }
    MeshCpInput qcp = {MESH_DOMAIN_Q, oneaxis, arity, 1, 1, rational, 2};
    assert(mesh_value_import(ctx, "function.cp@1", &qcp, sizeof qcp, &v) == MESH_OK);
    const MeshValue *qv[] = {v};
    assert(mesh_call_specialist(ctx, "S15.cp.sum.v1", &sum, qv, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 1);
    unary_oracle("S15.cp.sum.v1", MESH_DOMAIN_Q, MESH_DOMAIN_Q, "two-halves", 1);
    mesh_value_release(total);
    mesh_value_release(v);
    MeshNumberInput interval[2] = {0};
    interval[0].interval = (MeshInterval){1, 1};
    interval[1].interval = (MeshInterval){2, 2};
    MeshCpInput icp = {MESH_DOMAIN_INTERVAL, oneaxis, arity, 1, 1, interval, 2};
    assert(mesh_value_import(ctx, "function.cp@1", &icp, sizeof icp, &v) == MESH_OK);
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *iv[] = {v};
    assert(mesh_call_specialist(ctx, "S15.cp.sum.v1", &sum, iv, 1, &enclosed, &total) == MESH_OK);
    MeshInterval enclosure;
    assert(mesh_value_get_interval(ctx, total, &enclosure) == MESH_OK && enclosure.lower <= 3 &&
           enclosure.upper >= 3);
    unary_oracle("S15.cp.sum.v1", MESH_DOMAIN_INTERVAL, MESH_DOMAIN_INTERVAL, "two-points", 1);
    mesh_value_release(total);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    uint64_t aids[] = {0, 1}, d2[] = {2, 2}, controls[] = {1}, masks[] = {0, 2};
    int64_t fac[] = {1, 2, 3, 4};
    MeshCpI64Input original = {aids, d2, 2, 1, fac, 4};
    MeshControlXorInput mapping = {2, 1, aids, controls, masks};
    MeshValue *map = NULL, *pull = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &original, sizeof original, &f) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.control_xor@1", &mapping, sizeof mapping, &map) == MESH_OK);
    const MeshValue *pb[] = {f, map};
    MeshRequest pullback = {"function.pullback", NULL, 0};
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        const MeshApiStatus status = pinned
            ? mesh_call_specialist(ctx, "S15.cp.control_pullback.v1", &pullback, pb, 2, NULL, &pull)
            : mesh_call(ctx, &pullback, pb, 2, NULL, &pull);
        assert(status == MESH_OK);
        const MeshValue *pbi[] = {pull};
        for (uint64_t a = 0; a < 2; a++)
            for (uint64_t b = 0; b < 2; b++) {
                uint64_t coords[] = {a, b};
                MeshAttr ia = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coords, 2}};
                MeshRequest er = {"function.evaluate", &ia, 1};
                assert(mesh_call(ctx, &er, pbi, 1, NULL, &total) == MESH_OK);
                assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK &&
                       got == (int64_t)((a ? 2 : 1) * ((b ^ a) ? 4 : 3)));
                mesh_value_release(total);
            }
        if (pinned)
            binary_oracle("S15.cp.control_pullback.v1", MESH_DOMAIN_Z, MESH_DOMAIN_GF2, MESH_DOMAIN_Q, "dense-xor", 4);
        mesh_value_release(pull);
    }
    mesh_value_release(map);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    cfg.budget.max_rank = 3;
    cfg.budget.output_bytes = 8;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.cp@1", &original, sizeof original, &f) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.control_xor@1", &mapping, sizeof mapping, &map) == MESH_OK);
    const MeshValue *limited[] = {f, map};
    pull = NULL;
    assert(mesh_call(ctx, &pullback, limited, 2, NULL, &pull) == MESH_BUDGET && pull == NULL);
    MeshBlob refused = {0};
    assert(mesh_value_export(ctx, f, "array/row-major-i64", tile, 2, &refused) == MESH_BUDGET &&
           refused.data == NULL);
    mesh_value_release(map);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    int64_t dense[] = {7, 7, 7, 7};
    MeshCertifiedConstantI64Input cert = {aids, d2, 2, dense, 4};
    assert(mesh_value_import(ctx, "function.dense_constant_certified@1", &cert, sizeof cert, &f) ==
           MESH_OK);
    dense[2] = 9;
    const MeshValue *cf[] = {f};
    assert(mesh_call(ctx, &sum, cf, 1, NULL, &total) == MESH_OK);
    assert(mesh_value_get_i64(ctx, total, &got) == MESH_OK && got == 28);
    mesh_value_release(total);
    mesh_value_release(f);
    f = NULL;
    assert(mesh_value_import(ctx, "function.dense_constant_certified@1", &cert, sizeof cert, &f) ==
               MESH_INVALID &&
           f == NULL);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
