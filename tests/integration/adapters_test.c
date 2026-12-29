#include <mesh/adapters/learning.h>
#include <mesh/adapters/fields.h>
#include <mesh/adapters/graph.h>
#include <mesh/adapters/int.h>
#include <mesh/adapters/simulation.h>
#include <mesh/adapters/symbolic.h>
#include <mesh/adapters/tensor.h>
#include <mesh/adapters/vector.h>
#include <mesh/adapters/probability.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void check_scalar(MeshContext *ctx, const MeshValue *value, int64_t expected)
{
    int64_t result;
    assert(mesh_value_get_i64(ctx, value, &result) == MESH_OK && result == expected);
}

static void check_vector(MeshContext *ctx, const MeshValue *value, const int64_t *expected, size_t length)
{
    MeshBlob entries = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &entries) == MESH_OK);
    assert(entries.size == length * sizeof *expected);
    assert(memcmp(entries.data, expected, entries.size) == 0);
    mesh_blob_release(ctx, &entries);
}

static MeshNumberInput small_integer(int value)
{
    static const uint32_t magnitudes[] = {0, 1, 2, 3, 4, 5, 6};
    const unsigned magnitude = (unsigned)(value < 0 ? -value : value);
    assert(magnitude < sizeof magnitudes / sizeof *magnitudes);
    if (!magnitude)
        return (MeshNumberInput){0};
    return (MeshNumberInput){.numerator = {value < 0 ? -1 : 1, 1, &magnitudes[magnitude]}};
}

static MeshValue *rational_scalar(MeshContext *ctx, int numerator, int denominator)
{
    MeshNumberInput input = small_integer(numerator);
    input.denominator = small_integer(denominator).numerator;
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "scalar.rational@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static void check_scalar_text(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(text.size == strlen(expected) && !memcmp(text.data, expected, text.size));
    mesh_blob_release(ctx, &text);
}

static void check_field_adapters(void)
{
    const int lo[] = {-1, 2, 0}, hi[] = {3, 5, 4};
    const int matrix[] = {0, -2, 0, 1, 0, 0, 0, 0, 1}, bias[] = {6, -1, 2};
    MeshNumberInput lower[3], upper[3];
    MeshAffine3Input transform_input = {.domain = MESH_DOMAIN_Q};
    for (size_t i = 0; i < 3; ++i) {
        lower[i] = small_integer(lo[i]);
        upper[i] = small_integer(hi[i]);
        transform_input.bias[i] = small_integer(bias[i]);
    }
    for (size_t i = 0; i < 9; ++i) transform_input.matrix[i] = small_integer(matrix[i]);
    const MeshBoxInput box_input = {MESH_DOMAIN_Q, 3, lower, upper};
    MeshContext *ctx = NULL, *other = NULL;
    MeshValue *box = NULL, *transform = NULL, *result = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    assert(mesh_fields_box(ctx, &box_input, &box) == MESH_OK);
    assert(mesh_fields_box(other, &box_input, &foreign) == MESH_OK);
    assert(mesh_fields_affine3(ctx, &transform_input, &transform) == MESH_OK);
    MeshValue *unchanged = box;
    assert(mesh_fields_transform_box(ctx, transform, foreign, NULL, &unchanged) == MESH_INVALID && unchanged == box);
    assert(mesh_fields_transform_box(ctx, transform, box, NULL, &result) == MESH_OK);
    const MeshValue *corners[] = {result};
    for (size_t row = 0; row < 3; ++row) {
        int64_t min = INT64_MAX, max = INT64_MIN;
        for (unsigned corner = 0; corner < 8; ++corner) {
            int64_t ordinate = bias[row];
            for (size_t col = 0; col < 3; ++col)
                ordinate += matrix[row * 3 + col] * ((corner >> col) & 1u ? hi[col] : lo[col]);
            if (ordinate < min) min = ordinate;
            if (ordinate > max) max = ordinate;
        }
        for (size_t side = 0; side < 2; ++side) {
            const MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = row},
                                       {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = side != 0}};
            const MeshRequest endpoint = {"bounds.endpoint", attrs, 2};
            MeshValue *value = NULL;
            assert(mesh_call(ctx, &endpoint, corners, 1, NULL, &value) == MESH_OK);
            check_scalar(ctx, value, side ? max : min);
            mesh_value_release(value);
        }
    }
    mesh_value_release(result);
    mesh_value_release(foreign);
    mesh_value_release(transform);
    mesh_value_release(box);
    assert(mesh_context_destroy(other) == MESH_OK);

    const MeshNumberInput breaks[] = {small_integer(0), small_integer(1), small_integer(2)};
    const MeshPolynomialTermInput first = {0, small_integer(1)};
    const MeshPolynomialTermInput second[] = {{0, small_integer(5)}, {1, small_integer(-2)}};
    const MeshUnivariateInput cells[] = {{MESH_DOMAIN_Q, 1, &first}, {MESH_DOMAIN_Q, 2, second}};
    const MeshPiecewisePolynomialInput piecewise = {MESH_DOMAIN_Q, 2, breaks, cells};
    MeshValue *field = NULL, *coordinate = rational_scalar(ctx, 3, 2);
    assert(mesh_fields_piecewise(ctx, &piecewise, &field) == MESH_OK);
    assert(mesh_fields_evaluate_piecewise(ctx, field, coordinate, NULL, &result) == MESH_OK);
    check_scalar(ctx, result, 5 - 3);
    mesh_value_release(result);
    mesh_value_release(coordinate);
    mesh_value_release(field);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_simulation_adapters(void)
{
    const uint64_t labels[] = {17, 81}, shape[] = {2, 3}, starts[] = {0, 0};
    const int64_t offsets[] = {-1, 0, 1};
    const MeshNumberInput one = small_integer(1), two = small_integer(2), four = small_integer(4);
    const MeshNumberInput taps[] = {small_integer(-1), two, small_integer(-1)};
    const MeshGridKernelAxis axes[] = {{labels[0], 2, 3, offsets, taps, one},
                                      {labels[1], 3, 3, offsets, taps, one}};
    const MeshGridKernelInput stencil = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, axes};
    const int64_t factors[] = {1, 2, 0, 3, 1};
    const MeshCpI64Input cp = {labels, shape, 2, 1, factors, 5};
    const int64_t dense[] = {0, 3, 1, 0, 6, 2};
    int64_t expected[6];
    for (size_t i = 0; i < 6; ++i) {
        expected[i] = 4 * dense[i] - dense[(i + 3) % 6];
        if (i % 3) expected[i] -= dense[i - 1];
        if (i % 3 < 2) expected[i] -= dense[i + 1];
    }
    MeshContext *ctx = NULL;
    MeshValue *op = NULL, *source = NULL, *acted = NULL, *tile = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_simulation_stencil(ctx, &stencil, &op) == MESH_OK);
    assert(mesh_vector_factors(ctx, &cp, &source) == MESH_OK);
    assert(mesh_simulation_apply(ctx, op, source, NULL, &acted) == MESH_OK);
    assert(mesh_fields_tile(ctx, acted, starts, shape, 2, NULL, &tile) == MESH_OK);
    check_vector(ctx, tile, expected, 6);
    mesh_value_release(tile);
    mesh_value_release(acted);
    mesh_value_release(source);
    mesh_value_release(op);

    const MeshRankOneFamilyInput model = {MESH_DOMAIN_Q, 1, 1, &two, &one, &one, &one, one};
    const MeshNumericVectorInput identity = {MESH_DOMAIN_Q, 1, NULL, &one};
    const MeshNumberInput half = {.numerator = one.numerator, .denominator = two.numerator};
    const MeshWoodburyInput woodbury = {MESH_DOMAIN_Q, 1, 1, &two, &one, &one, &two, &four, &half, &two};
    MeshValue *family = NULL, *response = NULL, *matrix = NULL, *energy = NULL, *value = NULL, *updated = NULL;
    assert(mesh_simulation_family(ctx, &model, &family) == MESH_OK);
    assert(mesh_simulation_solve(ctx, family, NULL, &response) == MESH_OK);
    assert(mesh_vector_dense(ctx, &identity, &matrix) == MESH_OK);
    assert(mesh_simulation_observe(ctx, response, matrix, NULL, &energy) == MESH_OK);
    const uint64_t positive = 1, bad_configuration = 2;
    assert(mesh_simulation_response_at(ctx, energy, &positive, 1, NULL, &value) == MESH_OK);
    check_scalar_text(ctx, value, "1/4"); /* (2 + 1 + 1) x = 1. */
    mesh_value_release(value);
    mesh_value_release(energy);
    assert(mesh_simulation_energy(ctx, response, matrix, NULL, &energy) == MESH_OK);
    MeshValue *unchanged = response;
    assert(mesh_simulation_response_at(ctx, response, &bad_configuration, 1, NULL, &unchanged) == MESH_INVALID &&
           unchanged == response);
    assert(mesh_simulation_extrema(ctx, energy, NULL, NULL, &unchanged) == MESH_INVALID && unchanged == response);
    assert(mesh_simulation_extrema(ctx, energy, "max", NULL, &value) == MESH_OK);
    check_scalar_text(ctx, value, "1/4"); /* The larger magnitude is 1/2. */
    mesh_value_release(value);
    assert(mesh_simulation_woodbury(ctx, &woodbury, &updated) == MESH_OK);
    assert(mesh_simulation_solve_updated(ctx, updated, NULL, &value) == MESH_OK);
    const int64_t solution = 1; /* (2 + 1*2*1) x = 4. */
    check_vector(ctx, value, &solution, 1);
    mesh_value_release(value);
    mesh_value_release(updated);
    mesh_value_release(energy);
    mesh_value_release(matrix);
    mesh_value_release(response);
    mesh_value_release(family);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_integer_adapters(void)
{
    const MeshIntegerAffine inner_input = {2, -1}, outer_input = {3, 1}, reference_input = {6, -2};
    const MeshIntegerAffine stages[] = {inner_input, outer_input};
    const MeshModularAffineInput modular = {4, stages, 2}, modular_reference = {4, &reference_input, 1};
    const MeshDyadicTermInput sixteen = {4, small_integer(1).numerator};
    const MeshDyadicCountInput dyadic = {1, &sixteen};
    const uint64_t labels[] = {71, 2}, output_label = 9, row = 3, bias = 1;
    const MeshAffineGF2Input affine = {1, 2, labels, &output_label, &row, &bias};
    MeshContext *ctx = NULL;
    MeshValue *outer = NULL, *reference = NULL, *product = NULL, *comparison = NULL, *count = NULL;
    MeshValue *expected_count = NULL, *agrees = NULL, *first = NULL, *second = NULL, *map = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_int_affine(ctx, &outer_input, &outer) == MESH_OK);
    assert(mesh_int_affine(ctx, &inner_input, &product) == MESH_OK);
    assert(mesh_int_affine(ctx, &reference_input, &reference) == MESH_OK);
    MeshValue *inner = product;
    assert(mesh_int_compose(ctx, outer, product, NULL, &product) == MESH_OK);
    mesh_value_release(inner);
    assert(mesh_int_compare_affine(ctx, product, reference, 4, NULL, &comparison) == MESH_OK);
    assert(mesh_tuple_get(ctx, comparison, 0, &count) == MESH_OK);
    mesh_value_release(comparison);
    comparison = NULL;
    assert(mesh_int_dyadic_count(ctx, &dyadic, &expected_count) == MESH_OK);
    assert(mesh_int_compare_counts(ctx, count, expected_count, NULL, &agrees) == MESH_OK);
    check_scalar(ctx, agrees, 0);
    check_scalar(ctx, count, 16); /* 3(2x−1)+1 = 6x−2 over all 16 residues. */
    mesh_value_release(agrees);
    mesh_value_release(expected_count);
    mesh_value_release(count);
    assert(mesh_int_modular_affine(ctx, &modular, &first) == MESH_OK);
    assert(mesh_int_modular_affine(ctx, &modular_reference, &second) == MESH_OK);
    assert(mesh_int_compare_modular(ctx, first, second, NULL, &comparison) == MESH_OK);
    assert(mesh_tuple_get(ctx, comparison, 0, &count) == MESH_OK);
    check_scalar(ctx, count, 16);
    mesh_value_release(count);
    mesh_value_release(comparison);
    mesh_value_release(second);
    mesh_value_release(first);
    mesh_value_release(product);
    mesh_value_release(reference);
    mesh_value_release(outer);

    assert(mesh_int_binary_affine(ctx, &affine, &map) == MESH_OK);
    for (uint64_t x = 0; x < 4; ++x) {
        const uint64_t bits[] = {x & 1u, x >> 1}, expected = bits[0] ^ bits[1] ^ 1u;
        MeshValue *vector = NULL;
        MeshBlob actual = {0};
        assert(mesh_int_evaluate_bits(ctx, map, bits, 2, NULL, &vector) == MESH_OK);
        assert(mesh_value_export(ctx, vector, "array/row-major-u64", NULL, 0, &actual) == MESH_OK);
        assert(actual.size == sizeof expected && !memcmp(actual.data, &expected, actual.size));
        mesh_blob_release(ctx, &actual);
        mesh_value_release(vector);
    }
    mesh_value_release(map);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_adapter_null_arguments(MeshWorkPolicy policy)
{
    MeshContextConfigV2 config = {.version = MESH_CONTEXT_CONFIG_V2_VERSION,
                                  .config = mesh_config_default(),
                                  .work_model = MESH_WORK_MODEL_V2,
                                  .work_policy = policy,
                                  .work_limit = 100000};
    const int64_t number = 42;
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.i64@1", &number, sizeof number, &value) == MESH_OK);
    config.work_limit = mesh_context_usage(ctx).charged_work;
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    assert(mesh_context_create_v2(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.i64@1", &number, sizeof number, &value) == MESH_OK);
    int64_t decoded = 0;
    assert(mesh_value_get_i64(ctx, value, &decoded) == MESH_BUDGET);
    const MeshWorkDiagnosticV2 prior = mesh_context_work_diagnostic_v2(ctx);
    assert(prior.code == MESH_BUDGET && prior.resource == MESH_RESOURCE_WORK && prior.available_work == 0);

    MeshValue *result = value;
    const MeshIntegerAffine affine = {1, 0};
    assert(mesh_int_compose(ctx, value, NULL, NULL, &result) == MESH_INVALID);
    assert(mesh_int_compose(ctx, value, value, NULL, NULL) == MESH_INVALID);
    assert(mesh_graph_reachable(ctx, NULL, 0, NULL, &result) == MESH_INVALID);
    assert(mesh_fields_tile(ctx, NULL, NULL, NULL, 0, NULL, &result) == MESH_INVALID);
    assert(mesh_int_affine(ctx, NULL, &result) == MESH_INVALID);
    assert(mesh_int_affine(ctx, &affine, NULL) == MESH_INVALID);

    const MeshWorkDiagnosticV2 after = mesh_context_work_diagnostic_v2(ctx);
    assert(after.code == prior.code && after.resource == prior.resource && after.phase == prior.phase);
    assert(after.requested == prior.requested && after.remaining == prior.remaining);
    assert(mesh_context_diagnostic(ctx).code == MESH_BUDGET);
    assert(result == value && mesh_context_usage(ctx).charged_work == config.work_limit);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_probability_adapters(void)
{
    const uint64_t labels[] = {5, 9};
    const size_t arities[] = {2, 2}, eliminate[] = {0, 1};
    const MeshNumberInput weights[] = {small_integer(1), small_integer(3), small_integer(2), small_integer(4)};
    const MeshNumberInput indicator[] = {small_integer(0), small_integer(1)};
    const MeshFactorInput table = {3, 4, weights}, reward = {2, 2, indicator};
    const MeshFactorGraphInput model = {MESH_DOMAIN_Q, 2, 1, 2, labels, arities, eliminate, &table},
                               partial = {MESH_DOMAIN_Q, 2, 1, 1, labels, arities, eliminate, &table},
                               observable = {MESH_DOMAIN_Q, 2, 1, 2, labels, arities, eliminate, &reward};
    MeshContext *ctx = NULL;
    MeshValue *factors = NULL, *incomplete = NULL, *observation = NULL, *total = NULL, *normal = NULL, *marginal = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_probability_factors(ctx, &model, &factors) == MESH_OK);
    assert(mesh_probability_factors(ctx, &partial, &incomplete) == MESH_OK);
    assert(mesh_probability_factors(ctx, &observable, &observation) == MESH_OK);
    assert(mesh_probability_total(ctx, factors, NULL, &total) == MESH_OK);
    check_scalar(ctx, total, 1 + 3 + 2 + 4);
    mesh_value_release(total);
    assert(mesh_probability_expectation(ctx, factors, observation, NULL, &total) == MESH_OK);
    check_scalar_text(ctx, total, "7/10");
    mesh_value_release(total);
    assert(mesh_probability_normalize(ctx, factors, NULL, &normal) == MESH_OK);
    assert(mesh_probability_total(ctx, normal, NULL, &total) == MESH_OK);
    check_scalar(ctx, total, 1);
    mesh_value_release(total);
    assert(mesh_probability_marginal(ctx, incomplete, NULL, &marginal) == MESH_OK);
    MeshAxisGroup retained;
    assert(mesh_value_axis_group(marginal, "domain", 0, &retained) == MESH_OK && retained.id_base == labels[1]);
    const MeshValue *args[] = {marginal};
    const int64_t expected[] = {3, 7}; /* Sum each column over the first axis. */
    for (uint64_t coordinate = 0; coordinate < 2; ++coordinate) {
        const MeshAttr point = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&coordinate, 1}};
        const MeshRequest request = {"function.evaluate", &point, 1};
        assert(mesh_call(ctx, &request, args, 1, NULL, &total) == MESH_OK);
        check_scalar(ctx, total, expected[coordinate]);
        mesh_value_release(total);
    }
    mesh_value_release(marginal);
    mesh_value_release(normal);
    mesh_value_release(observation);
    mesh_value_release(incomplete);
    mesh_value_release(factors);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_probability_fraction(MeshContext *ctx, MeshValue *value, bool enclosed,
                                       int64_t low, int64_t high, int64_t denominator)
{
    if (enclosed) {
        MeshInterval interval;
        assert(mesh_value_get_interval(ctx, value, &interval) == MESH_OK);
        assert(isfinite(interval.lower) && isfinite(interval.upper));
        assert(interval.lower <= (double)low / denominator && interval.upper >= (double)high / denominator);
        const double max_width = low == high ? 1e-12 : (double)(high - low) / denominator + 0.5;
        assert(interval.upper - interval.lower < max_width);
    } else {
        assert(low == high && denominator > 0);
        int64_t gcd = denominator, remainder = low < 0 ? -low : low;
        while (remainder) {
            const int64_t next = gcd % remainder;
            gcd = remainder;
            remainder = next;
        }
        char expected[64];
        if (denominator == gcd) snprintf(expected, sizeof expected, "%" PRId64, low / gcd);
        else snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, low / gcd, denominator / gcd);
        check_scalar_text(ctx, value, expected);
    }
    mesh_value_release(value);
}

static void check_probability_vector(MeshContext *ctx, MeshValue *vector, const MeshPolicy *policy,
                                     const int64_t *low, const int64_t *high, size_t n, int64_t denominator)
{
    const MeshValue *args[] = {vector};
    for (size_t i = 0; i < n; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(vector, "domain", i, &axis) == MESH_OK && axis.id_base == i && axis.count == 1);
        const MeshAttr point = {"index", MESH_ATTR_U64, {.u64 = i}};
        const MeshRequest entry = {"vector.entry", &point, 1};
        MeshValue *scalar = NULL;
        assert(mesh_call(ctx, &entry, args, 1, policy, &scalar) == MESH_OK);
        check_probability_fraction(ctx, scalar, policy->precision == MESH_PRECISION_ENCLOSED, low[i], high[i], denominator);
    }
    mesh_value_release(vector);
}

static void check_probability_failure(const MeshContext *ctx, MeshAccounting before,
                                      const MeshValue *expected, const MeshValue *actual)
{
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(actual == expected && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
}

static const uint64_t markov_initial[] = {2, 1, 1}, markov_initial_den[] = {4, 4, 4};
static const uint64_t markov_transitions[] = {2, 1, 1, 0, 3, 1, 1, 1, 2},
                      markov_transition_den[] = {4, 4, 4, 4, 4, 4, 4, 4, 4};
static const MeshMarkovRationalInput markov_input = {3, markov_initial, markov_initial_den,
                                                    markov_transitions, markov_transition_den};
static const uint64_t reward_nums[] = {2, 1, 1}, reward_dens[] = {1, 2, 4}, reward_negative[] = {1, 0, 1};
static const MeshBernoulliGroup pgf_groups[] = {{2, 1, 4}, {1, 1, 1}, {1, 3, 4}};
static const MeshBernoulliPgfInput pgf_input = {3, pgf_groups};

static void check_markov_adapters(bool enclosed)
{
    MeshConfig config = mesh_config_default();
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshApiStatus (*build)(MeshContext *, const MeshMarkovRationalInput *, MeshValue **) =
        enclosed ? mesh_probability_markov_enclosed : mesh_probability_markov;
    const char *format = enclosed ? "distribution.markov@1/enclosed-input" : "distribution.markov@1";
    MeshValue *chain = NULL, *raw = NULL;
    assert(build(ctx, &markov_input, &chain) == MESH_OK);
    assert(mesh_value_import(ctx, format, &markov_input, sizeof markov_input, &raw) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    const uint64_t indices[] = {2, 0};
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 2}};
    const MeshAttr conditioned[] = {steps, {"indices", MESH_ATTR_U64_LIST, {.u64_list = {indices, 2}}}};
    const MeshAttr reward[] = {steps, {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {reward_nums, 3}}},
                              {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {reward_dens, 3}}},
                              {"negative", MESH_ATTR_U64_LIST, {.u64_list = {reward_negative, 3}}}};
    const MeshRequest evolve = {"distribution.evolve", &steps, 1}, condition = {"distribution.condition", conditioned, 2},
                      signed_reward = {"distribution.expectation", reward, 4},
                      positive_reward = {"distribution.expectation", reward, 3};
    const MeshValue *args[] = {raw};
    /* Two ordinary row-vector multiplications give (15,28,21)/64. */
    int64_t distribution[] = {2, 1, 1};
    for (unsigned step = 0; step < 2; ++step) {
        int64_t next[3] = {0};
        for (size_t row = 0; row < 3; ++row)
            for (size_t column = 0; column < 3; ++column)
                next[column] += distribution[row] * (int64_t)markov_transitions[3 * row + column];
        memcpy(distribution, next, sizeof next);
    }
    const int64_t selected[] = {distribution[0], 0, distribution[2]};
    const int64_t mass = selected[0] + selected[2];
    MeshValue *result = NULL;
    assert(mesh_probability_markov_evolve(ctx, chain, 2, &policy, &result) == MESH_OK);
    check_probability_vector(ctx, result, &policy, distribution, distribution, 3, 64);
    assert(mesh_call(ctx, &evolve, args, 1, &policy, &result) == MESH_OK);
    check_probability_vector(ctx, result, &policy, distribution, distribution, 3, 64);
    assert(mesh_probability_markov_condition(ctx, chain, 2, indices, 2, &policy, &result) == MESH_OK);
    check_probability_vector(ctx, result, &policy, selected, selected, 3, mass);
    assert(mesh_call(ctx, &condition, args, 1, &policy, &result) == MESH_OK);
    check_probability_vector(ctx, result, &policy, selected, selected, 3, mass);

    const int64_t signed_sum = -8 * distribution[0] + 2 * distribution[1] - distribution[2];
    const int64_t positive_sum = 8 * distribution[0] + 2 * distribution[1] + distribution[2];
    assert(mesh_probability_markov_expectation(ctx, chain, 2, reward_nums, reward_dens,
                                               reward_negative, 3, &policy, &result) == MESH_OK);
    check_probability_fraction(ctx, result, enclosed, signed_sum, signed_sum, 256);
    assert(mesh_call(ctx, &signed_reward, args, 1, &policy, &result) == MESH_OK);
    check_probability_fraction(ctx, result, enclosed, signed_sum, signed_sum, 256);
    assert(mesh_probability_markov_expectation(ctx, chain, 2, reward_nums, reward_dens,
                                               NULL, 3, &policy, &result) == MESH_OK);
    check_probability_fraction(ctx, result, enclosed, positive_sum, positive_sum, 256);
    assert(mesh_call(ctx, &positive_reward, args, 1, &policy, &result) == MESH_OK);
    check_probability_fraction(ctx, result, enclosed, positive_sum, positive_sum, 256);

    const MeshAccounting before = mesh_context_usage(ctx), foreign_before = mesh_context_usage(foreign);
    MeshValue *unchanged = chain;
    const uint64_t duplicate[] = {2, 2}, invalid_den[] = {1, 2, 0};
    assert(mesh_probability_markov_condition(ctx, chain, 2, duplicate, 2, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_markov_expectation(ctx, chain, 2, reward_nums, invalid_den,
                                               reward_negative, 3, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_markov_evolve(foreign, chain, 2, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_markov_condition(foreign, chain, 2, indices, 2, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_markov_expectation(foreign, chain, 2, reward_nums, reward_dens,
                                               reward_negative, 3, &policy, &unchanged) == MESH_INVALID);
    uint64_t bad_rows[9];
    memcpy(bad_rows, markov_transitions, sizeof bad_rows);
    ++bad_rows[8];
    MeshMarkovRationalInput malformed = markov_input;
    malformed.transition_numerators = bad_rows;
    assert(build(ctx, &malformed, &unchanged) == MESH_INVALID);
    if (enclosed)
        assert(mesh_probability_markov_evolve(ctx, chain, 2, NULL, &unchanged) == MESH_GUARANTEE);
    check_probability_failure(ctx, before, chain, unchanged);
    check_probability_failure(foreign, foreign_before, chain, unchanged);
    if (!enclosed) {
        MeshContext *bounded = NULL;
        MeshValue *limited = NULL;
        config.budget.max_coefficient_bits = 8;
        assert(mesh_context_create(&config, &bounded) == MESH_OK);
        assert(mesh_probability_markov(bounded, &markov_input, &limited) == MESH_OK);
        const MeshAccounting limited_before = mesh_context_usage(bounded);
        unchanged = limited;
        assert(mesh_probability_markov_expectation(bounded, limited, 2, reward_nums, reward_dens,
                                                   reward_negative, 3, &policy, &unchanged) == MESH_BUDGET);
        check_probability_failure(bounded, limited_before, limited, unchanged);
        mesh_value_release(limited);
        assert(mesh_context_destroy(bounded) == MESH_OK);
    }
    mesh_value_release(raw);
    mesh_value_release(chain);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void check_pgf_adapters(bool enclosed)
{
    const MeshBernoulliIntervalGroup groups[] = {{2, {0.25, 0.25}}, {1, {1, 1}}, {1, {0.5, 0.75}}};
    const MeshBernoulliIntervalPgfInput interval_input = {3, groups};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshValue *pgf = NULL, *raw = NULL, *value = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    if (enclosed) {
        assert(mesh_probability_pgf_interval(ctx, &interval_input, &pgf) == MESH_OK);
        assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1/interval-input", &interval_input,
                                 sizeof interval_input, &raw) == MESH_OK);
    } else {
        assert(mesh_probability_pgf(ctx, &pgf_input, &pgf) == MESH_OK);
        assert(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &pgf_input, sizeof pgf_input, &raw) == MESH_OK);
    }
    /* Enumerate the three random trials with denominator 4^3. The fixed
     * success shifts every output by one. Only the last probability varies. */
    int64_t pmf[2][5] = {{0}}, means[2] = {0}, variance[2] = {0}, cdf[2] = {0};
    for (unsigned corner = 0; corner < 2; ++corner) {
        const unsigned probabilities[] = {1, 1, enclosed && !corner ? 2 : 3};
        int64_t second = 0;
        for (unsigned point = 0; point < 8; ++point) {
            int64_t weight = 1, count = 1;
            for (unsigned i = 0; i < 3; ++i) {
                const bool success = (point >> i) & 1;
                weight *= success ? probabilities[i] : 4 - probabilities[i];
                count += success;
            }
            pmf[corner][count] += weight;
            means[corner] += count * weight;
            second += count * count * weight;
            if (count <= 3) cdf[corner] += weight;
        }
        variance[corner] = second * 64 - means[corner] * means[corner];
    }
    int64_t low[4], high[4];
    for (size_t i = 0; i < 4; ++i) {
        low[i] = pmf[0][i] < pmf[1][i] ? pmf[0][i] : pmf[1][i];
        high[i] = pmf[0][i] > pmf[1][i] ? pmf[0][i] : pmf[1][i];
    }
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *args[] = {raw};
    const MeshAttr k = {"k", MESH_ATTR_U64, {.u64 = 3}};
    const MeshRequest prefix = {"distribution.prefix_pmf", &k, 1}, cumulative = {"distribution.cdf_prefix", &k, 1},
                      moments = {.operation_id = "distribution.moments12"};
    assert(mesh_probability_pgf_prefix_pmf(ctx, pgf, 3, &policy, &value) == MESH_OK);
    check_probability_vector(ctx, value, &policy, low, high, 4, 64);
    assert(mesh_call(ctx, &prefix, args, 1, &policy, &value) == MESH_OK);
    check_probability_vector(ctx, value, &policy, low, high, 4, 64);
    assert(mesh_probability_pgf_cdf_prefix(ctx, pgf, 3, &policy, &value) == MESH_OK);
    check_probability_fraction(ctx, value, enclosed, cdf[1], cdf[0], 64);
    assert(mesh_call(ctx, &cumulative, args, 1, &policy, &value) == MESH_OK);
    check_probability_fraction(ctx, value, enclosed, cdf[1], cdf[0], 64);
    for (unsigned routed = 0; routed < 2; ++routed) {
        const MeshApiStatus status = routed ? mesh_call(ctx, &moments, args, 1, &policy, &value)
                                            : mesh_probability_moments(ctx, pgf, &policy, &value);
        assert(status == MESH_OK);
        MeshValue *mean = NULL, *population_variance = NULL;
        assert(mesh_tuple_get(ctx, value, 0, &mean) == MESH_OK);
        assert(mesh_tuple_get(ctx, value, 1, &population_variance) == MESH_OK);
        mesh_value_release(value);
        check_probability_fraction(ctx, mean, enclosed, means[0], means[1], 64);
        check_probability_fraction(ctx, population_variance, enclosed, variance[1], variance[0], 4096);
    }

    MeshValue *unchanged = pgf;
    const MeshAccounting before = mesh_context_usage(ctx), foreign_before = mesh_context_usage(foreign);
    assert(mesh_probability_pgf_prefix_pmf(ctx, pgf, UINT64_MAX, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_pgf_prefix_pmf(foreign, pgf, 3, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_pgf_cdf_prefix(foreign, pgf, 3, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_moments(foreign, pgf, &policy, &unchanged) == MESH_INVALID);
    if (enclosed) {
        const MeshBernoulliIntervalGroup group = {1, {0.5, 1.25}};
        const MeshBernoulliIntervalPgfInput malformed = {1, &group};
        assert(mesh_probability_pgf_interval(ctx, &malformed, &unchanged) == MESH_INVALID);
        assert(mesh_probability_pgf_cdf_prefix(ctx, pgf, 3, NULL, &unchanged) == MESH_GUARANTEE);
    } else {
        const MeshBernoulliGroup group = {1, 3, 2};
        const MeshBernoulliPgfInput malformed = {1, &group};
        assert(mesh_probability_pgf(ctx, &malformed, &unchanged) == MESH_INVALID);
    }
    check_probability_failure(ctx, before, pgf, unchanged);
    check_probability_failure(foreign, foreign_before, pgf, unchanged);
    mesh_value_release(raw);
    mesh_value_release(pgf);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void check_factor_observable_adapter(bool enclosed)
{
    const uint64_t ids[] = {5, 9};
    const size_t arities[] = {2, 2}, order[] = {0, 1};
    MeshNumberInput weights[] = {small_integer(1), small_integer(3), small_integer(2), small_integer(4)};
    MeshNumberInput rewards[] = {small_integer(-4), small_integer(1)};
    MeshDomain domain = MESH_DOMAIN_Q;
    if (enclosed) {
        domain = MESH_DOMAIN_INTERVAL;
        weights[0].interval = (MeshInterval){1, 1};
        weights[1].interval = (MeshInterval){3, 3};
        weights[2].interval = (MeshInterval){2, 2};
        weights[3].interval = (MeshInterval){4, 4};
        rewards[0].interval = (MeshInterval){-4, -3};
        rewards[1].interval = (MeshInterval){1, 1};
    }
    const MeshFactorInput table = {3, 4, weights}, score = {2, 2, rewards};
    const MeshFactorGraphInput model = {domain, 2, 1, 2, ids, arities, order, &table},
                               observable = {domain, 2, 1, 2, ids, arities, order, &score};
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshValue *factor = NULL, *reward = NULL, *raw = NULL, *result = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    assert(mesh_probability_factors(ctx, &model, &factor) == MESH_OK);
    assert(mesh_probability_factor_observable(ctx, &observable, &reward) == MESH_OK);
    assert(mesh_value_import(ctx, "factor.graph@1/observable-input", &observable, sizeof observable, &raw) == MESH_OK);
    /* The second-axis marginal is (3,7), so (-4 * 3 + 7) / 10 is -1/2.
     * The upper reward endpoint -3 gives (-3 * 3 + 7) / 10. */
    const int64_t low = -4 * 3 + 7, high = (enclosed ? -3 : -4) * 3 + 7;
    MeshPolicy policy = mesh_policy_default();
    if (enclosed) policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest expectation = {.operation_id = "distribution.expectation"};
    const MeshValue *args[] = {factor, raw};
    assert(mesh_probability_expectation(ctx, factor, reward, &policy, &result) == MESH_OK);
    check_probability_fraction(ctx, result, enclosed, low, high, 10);
    assert(mesh_call(ctx, &expectation, args, 2, &policy, &result) == MESH_OK);
    check_probability_fraction(ctx, result, enclosed, low, high, 10);
    MeshValue *unchanged = reward;
    const MeshAccounting before = mesh_context_usage(ctx), foreign_before = mesh_context_usage(foreign);
    assert(mesh_probability_factors(ctx, &observable, &unchanged) == MESH_INVALID);
    assert(mesh_probability_expectation(ctx, reward, reward, &policy, &unchanged) == MESH_NO_ROUTE);
    assert(mesh_probability_expectation(foreign, factor, reward, &policy, &unchanged) == MESH_INVALID);
    const MeshFactorInput two_factors[] = {score, score};
    MeshFactorGraphInput malformed = observable;
    malformed.factor_count = 2;
    malformed.factors = two_factors;
    assert(mesh_probability_factor_observable(ctx, &malformed, &unchanged) == MESH_UNSUPPORTED);
    check_probability_failure(ctx, before, reward, unchanged);
    check_probability_failure(foreign, foreign_before, reward, unchanged);
    mesh_value_release(raw);
    mesh_value_release(reward);
    mesh_value_release(factor);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void check_probability_output_caps(void)
{
    const char *expected[] = {"-85/256", "61/64"};
    for (size_t operation = 0; operation < 2; ++operation) {
        const size_t bytes = strlen(expected[operation]);
        for (size_t cap = bytes - 1; cap <= bytes; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.work_units = 1000000000;
            config.budget.output_bytes = cap;
            MeshContext *ctx = NULL;
            MeshValue *input = NULL, *scalar = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            if (operation == 0) {
                assert(mesh_probability_markov(ctx, &markov_input, &input) == MESH_OK);
                assert(mesh_probability_markov_expectation(ctx, input, 2, reward_nums, reward_dens,
                                                           reward_negative, 3, NULL, &scalar) == MESH_OK);
            } else {
                assert(mesh_probability_pgf(ctx, &pgf_input, &input) == MESH_OK);
                assert(mesh_probability_pgf_cdf_prefix(ctx, input, 3, NULL, &scalar) == MESH_OK);
            }
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(before.emitted_bytes == 0);
            if (cap == bytes) {
                check_scalar_text(ctx, scalar, expected[operation]);
                assert(mesh_context_usage(ctx).emitted_bytes == bytes);
                assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
            } else {
                MeshBlob unchanged = {0};
                assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0, &unchanged) == MESH_BUDGET);
                assert(!unchanged.data && !unchanged.size && !unchanged._owned);
                const MeshAccounting after = mesh_context_usage(ctx);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            }
            mesh_value_release(scalar);
            mesh_value_release(input);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

static void check_weighted_summary_adapter(MeshDomain domain)
{
    const int64_t original[] = {-3, 2, 1, -2, 4, 3, 6, -5};
    const uint64_t weights[] = {1, 3, 2, 0}, repeats[] = {2, 1, 2, 5};
    const int64_t scale = domain == MESH_DOMAIN_Z ? 1 : 2;
    int64_t rows[8], total = 0, first[2] = {0}, second[4] = {0};
    memcpy(rows, original, sizeof rows);
    for (size_t group = 0; group < 4; ++group) {
        const int64_t *sample = original + 2 * group;
        for (uint64_t copy = 0; copy < repeats[group]; ++copy) {
            const int64_t weight = (int64_t)weights[group];
            total += weight;
            for (size_t i = 0; i < 2; ++i) {
                first[i] += weight * sample[i];
                for (size_t j = 0; j < 2; ++j) second[2 * i + j] += weight * sample[i] * sample[j];
            }
        }
    }
    for (size_t i = 0; i < 4; ++i) second[i] = second[i] * total - first[i / 2] * first[i % 2];
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL, *foreign = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *left = NULL, *right = NULL, *raw_left = NULL, *raw_right = NULL, *wrong = NULL, *zero = NULL;
    if (domain == MESH_DOMAIN_Z) {
        const char *format = "stats.weighted_summary@1";
        const MeshStatsInput a = {2, 2, rows, weights, repeats}, b = {2, 2, rows + 4, weights + 2, repeats + 2},
                             narrow = {1, 1, rows, weights, repeats}, empty = {2, 1, rows + 6, weights + 3, repeats + 3};
        assert(mesh_probability_weighted_summary(ctx, &a, &left) == MESH_OK);
        assert(mesh_probability_weighted_summary(ctx, &b, &right) == MESH_OK);
        assert(mesh_probability_weighted_summary(ctx, &narrow, &wrong) == MESH_OK);
        assert(mesh_probability_weighted_summary(ctx, &empty, &zero) == MESH_OK);
        assert(mesh_value_import(ctx, format, &a, sizeof a, &raw_left) == MESH_OK);
        assert(mesh_value_import(ctx, format, &b, sizeof b, &raw_right) == MESH_OK);
        rows[0] = 99;
        const MeshStatsInput malformed = {2, 2, NULL, weights, repeats};
        MeshValue *unchanged = left;
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_probability_weighted_summary(ctx, &malformed, &unchanged) == MESH_INVALID);
        check_probability_failure(ctx, before, left, unchanged);
    } else {
        const char *format = "stats.weighted_summary@1/numeric-input";
        MeshNumberInput entries[8], numeric_weights[4];
        for (size_t i = 0; i < 8; ++i) {
            entries[i] = small_integer((int)rows[i]);
            entries[i].denominator = small_integer(2).numerator;
            if (domain == MESH_DOMAIN_INTERVAL) {
                const double value = rows[i] / 2.0;
                entries[i].interval = (MeshInterval){value, value};
            }
        }
        for (size_t i = 0; i < 4; ++i) {
            numeric_weights[i] = small_integer((int)weights[i]);
            numeric_weights[i].interval = (MeshInterval){(double)weights[i], (double)weights[i]};
        }
        const MeshNumericStatsInput a = {domain, 2, 2, entries, numeric_weights, repeats},
                                    b = {domain, 2, 2, entries + 4, numeric_weights + 2, repeats + 2},
                                    narrow = {domain, 1, 1, entries, numeric_weights, repeats},
                                    empty = {domain, 2, 1, entries + 6, numeric_weights + 3, repeats + 3};
        assert(mesh_probability_weighted_summary_numeric(ctx, &a, &left) == MESH_OK);
        assert(mesh_probability_weighted_summary_numeric(ctx, &b, &right) == MESH_OK);
        assert(mesh_probability_weighted_summary_numeric(ctx, &narrow, &wrong) == MESH_OK);
        assert(mesh_probability_weighted_summary_numeric(ctx, &empty, &zero) == MESH_OK);
        assert(mesh_value_import(ctx, format, &a, sizeof a, &raw_left) == MESH_OK);
        assert(mesh_value_import(ctx, format, &b, sizeof b, &raw_right) == MESH_OK);
        numeric_weights[0] = small_integer(-1);
        numeric_weights[0].interval = (MeshInterval){-1, -1};
        MeshValue *unchanged = left;
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_probability_weighted_summary_numeric(ctx, &a, &unchanged) == MESH_INVALID);
        check_probability_failure(ctx, before, left, unchanged);
    }
    const MeshRequest merge = {.operation_id = "stats.merge"}, moments = {.operation_id = "distribution.moments12"};
    const MeshValue *raw[] = {raw_left, raw_right};
    MeshValue *summary = NULL, *raw_summary = NULL;
    assert(mesh_probability_merge_summaries(ctx, left, right, &policy, &summary) == MESH_OK);
    assert(mesh_call(ctx, &merge, raw, 2, &policy, &raw_summary) == MESH_OK);
    MeshValue *unchanged = summary;
    const MeshAccounting before = mesh_context_usage(ctx), foreign_before = mesh_context_usage(foreign);
    assert(mesh_probability_merge_summaries(ctx, left, wrong, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_merge_summaries(foreign, left, right, &policy, &unchanged) == MESH_INVALID);
    assert(mesh_probability_moments(ctx, zero, &policy, &unchanged) == MESH_INVALID);
    check_probability_failure(ctx, before, summary, unchanged);
    check_probability_failure(foreign, foreign_before, summary, unchanged);
    mesh_value_release(raw_right);
    mesh_value_release(raw_left);
    mesh_value_release(zero);
    mesh_value_release(wrong);
    mesh_value_release(right);
    mesh_value_release(left);
    const MeshValue *args[] = {raw_summary};
    for (unsigned routed = 0; routed < 2; ++routed) {
        MeshValue *output = NULL, *mean = NULL, *covariance = NULL;
        const MeshApiStatus status = routed ? mesh_call(ctx, &moments, args, 1, &policy, &output)
                                            : mesh_probability_moments(ctx, summary, &policy, &output);
        assert(status == MESH_OK);
        assert(mesh_tuple_get(ctx, output, 0, &mean) == MESH_OK && mesh_tuple_get(ctx, output, 1, &covariance) == MESH_OK);
        mesh_value_release(output);
        check_probability_vector(ctx, mean, &policy, first, first, 2, scale * total);
        check_probability_vector(ctx, covariance, &policy, second, second, 4, scale * scale * total * total);
    }
    mesh_value_release(raw_summary);
    mesh_value_release(summary);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

enum { STENCIL_ROWS = 2, STENCIL_COLS = 4, STENCIL_CELLS = STENCIL_ROWS * STENCIL_COLS };
static const int64_t stencil_offsets[2][4] = {{0, 1, -1}, {-3, 0, 1, 2}};
static const int stencil_weights[2][4] = {{1, 2, -3}, {2, -1, -2, 3}};
static const size_t stencil_taps[] = {3, 4};

static void dense_stencil_action(MeshGridBoundary boundary, const int64_t input[STENCIL_CELLS],
                                 int64_t result[STENCIL_CELLS])
{
    const int lengths[] = {STENCIL_ROWS, STENCIL_COLS};
    for (int i = 0; i < STENCIL_CELLS; ++i) {
        result[i] = 0;
        for (size_t axis = 0; axis < 2; ++axis)
            for (size_t tap = 0; tap < stencil_taps[axis]; ++tap) {
                int from[] = {i / STENCIL_COLS, i % STENCIL_COLS};
                from[axis] += (int)stencil_offsets[axis][tap];
                if (boundary == MESH_BOUNDARY_PERIODIC)
                    from[axis] = ((from[axis] % lengths[axis]) + lengths[axis]) % lengths[axis];
                else if (from[axis] < 0 || from[axis] >= lengths[axis])
                    continue;
                result[i] += stencil_weights[axis][tap] * input[from[0] * STENCIL_COLS + from[1]];
            }
    }
}

static void stencil_export(MeshContext *ctx, const MeshValue *field, const int64_t expected[STENCIL_CELLS], bool short_cap)
{
    const MeshAttr span[] = {{"offset", MESH_ATTR_U64, {.u64 = 0}}, {"length", MESH_ATTR_U64, {.u64 = STENCIL_CELLS}}};
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshBlob blob = {0};
    const MeshApiStatus status = mesh_value_export(ctx, field, "array/row-major-i64", span, 2, &blob);
    if (short_cap) {
        assert(status == MESH_BUDGET && !blob.size && !blob.data && !blob._owned);
        assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
    } else {
        const size_t bytes = STENCIL_CELLS * sizeof *expected;
        assert(status == MESH_OK && blob.size == bytes && !memcmp(blob.data, expected, bytes));
        mesh_blob_release(ctx, &blob);
        assert(mesh_context_usage(ctx).emitted_bytes - before.emitted_bytes == bytes);
    }
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
}

static void check_rectangular_stencil_adapter(MeshGridBoundary boundary, size_t cap)
{
    const uint64_t labels[] = {12, 400}, reordered[] = {400, 12}, shape[] = {STENCIL_ROWS, STENCIL_COLS};
    MeshNumberInput taps[2][4];
    for (size_t a = 0; a < 2; ++a)
        for (size_t t = 0; t < stencil_taps[a]; ++t) taps[a][t] = small_integer(stencil_weights[a][t]);
    MeshGridKernelAxis axes[] = {{labels[0], shape[0], stencil_taps[0], stencil_offsets[0], taps[0], small_integer(1)},
                                 {labels[1], shape[1], stencil_taps[1], stencil_offsets[1], taps[1], small_integer(2)}};
    const MeshGridKernelInput spec = {MESH_DOMAIN_Q, boundary, 2, axes};
    const int64_t factors[] = {-2, 3, 1, -1, 0, 2, 1, 2, -2, 0, 1, -2};
    MeshNumberInput cells[12];
    for (size_t i = 0; i < 12; ++i) cells[i] = small_integer((int)factors[i]);
    const MeshCpInput rank2 = {MESH_DOMAIN_Q, labels, shape, 2, 2, cells, 12},
                      rank1 = {MESH_DOMAIN_Q, labels, shape, 2, 1, cells, 6},
                      wrong = {MESH_DOMAIN_Q, reordered, shape, 2, 1, cells, 6};
    int64_t product[STENCIL_CELLS], single[STENCIL_CELLS], expected[STENCIL_CELLS], single_result[STENCIL_CELLS];
    for (size_t row = 0; row < STENCIL_ROWS; ++row)
        for (size_t column = 0; column < STENCIL_COLS; ++column) {
            const size_t i = row * STENCIL_COLS + column;
            single[i] = factors[row] * factors[STENCIL_ROWS + column];
            product[i] = single[i] + factors[6 + row] * factors[6 + STENCIL_ROWS + column];
        }
    dense_stencil_action(boundary, product, expected);
    dense_stencil_action(boundary, single, single_result);
    int64_t inner = 0, norm = 0;
    for (size_t i = 0; i < STENCIL_CELLS; ++i) {
        inner += single[i] * single_result[i];
        norm += single[i] * single[i];
    }
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    if (cap) config.budget.output_bytes = cap;
    MeshContext *ctx = NULL;
    MeshValue *stencil = NULL, *function = NULL, *acted = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_simulation_stencil(ctx, &spec, &stencil) == MESH_OK);
    assert(mesh_tensor_cp(ctx, &rank2, &function) == MESH_OK);
    assert(mesh_simulation_apply(ctx, stencil, function, NULL, &acted) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(acted, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == labels[i] && axis.arity == shape[i] && axis.count == 1);
    }
    stencil_export(ctx, acted, expected, cap && cap < sizeof expected);
    mesh_value_release(acted);
    if (!cap) {
        MeshValue *raw_stencil = NULL, *raw_cp = NULL, *rayleigh_cp = NULL, *invalid_axes = NULL;
        assert(mesh_value_import(ctx, "linear.grid_stencil@1", &spec, sizeof spec, &raw_stencil) == MESH_OK);
        assert(mesh_value_import(ctx, "function.cp@1", &rank2, sizeof rank2, &raw_cp) == MESH_OK);
        assert(mesh_tensor_cp(ctx, &rank1, &rayleigh_cp) == MESH_OK);
        assert(mesh_tensor_cp(ctx, &wrong, &invalid_axes) == MESH_OK);
        const MeshValue *args[] = {raw_stencil, raw_cp}, *rayleigh_args[] = {raw_stencil, rayleigh_cp};
        const MeshRequest apply = {.operation_id = "linear.apply"}, rayleigh = {.operation_id = "linear.rayleigh"};
        assert(mesh_call(ctx, &apply, args, 2, NULL, &acted) == MESH_OK);
        stencil_export(ctx, acted, expected, false);
        mesh_value_release(acted);
        MeshValue *scalar = NULL;
        assert(mesh_simulation_rayleigh(ctx, stencil, rayleigh_cp, NULL, &scalar) == MESH_OK);
        check_probability_fraction(ctx, scalar, false, inner, inner, norm);
        assert(mesh_call(ctx, &rayleigh, rayleigh_args, 2, NULL, &scalar) == MESH_OK);
        check_probability_fraction(ctx, scalar, false, inner, inner, norm);

        MeshContext *foreign = NULL;
        assert(mesh_context_create(NULL, &foreign) == MESH_OK);
        MeshValue *unchanged = stencil;
        const MeshAccounting before = mesh_context_usage(ctx), foreign_before = mesh_context_usage(foreign);
        axes[1].spacing = small_integer(-1);
        assert(mesh_simulation_stencil(ctx, &spec, &unchanged) == MESH_GUARANTEE);
        axes[1].spacing = small_integer(2);
        axes[1].axis_id = axes[0].axis_id;
        assert(mesh_simulation_stencil(ctx, &spec, &unchanged) == MESH_INVALID);
        assert(mesh_simulation_apply(ctx, stencil, invalid_axes, NULL, &unchanged) == MESH_INVALID);
        assert(mesh_simulation_rayleigh(ctx, stencil, function, NULL, &unchanged) == MESH_INVALID);
        assert(mesh_simulation_apply(foreign, stencil, function, NULL, &unchanged) == MESH_INVALID);
        assert(mesh_simulation_rayleigh(foreign, stencil, rayleigh_cp, NULL, &unchanged) == MESH_INVALID);
        check_probability_failure(ctx, before, stencil, unchanged);
        check_probability_failure(foreign, foreign_before, stencil, unchanged);
        assert(mesh_context_destroy(foreign) == MESH_OK);
        mesh_value_release(invalid_axes);
        mesh_value_release(rayleigh_cp);
        mesh_value_release(raw_cp);
        mesh_value_release(raw_stencil);
    }
    mesh_value_release(function);
    mesh_value_release(stencil);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_layered_simulation_adapter(MeshDomain domain)
{
    enum { NODES = 4, VARIABLES = 3, POINTS = 1 << VARIABLES };
    static const struct {size_t row, col, variable; int numerator;} arcs[] = {
        {0, 1, 0, 1}, {0, 1, 0, -2}, {0, 2, 1, 2}, {0, 3, 2, -1}, {1, 3, 0, 3}, {2, 3, 2, 1},
    };
    const int64_t forcing_numerators[] = {2, -1, 0, 3};
    const uint64_t probabilities[] = {1, 1, 3}, denominators[] = {2, 4, 4};
    uint64_t layers[] = {0, 1, 1, 2};
    MeshNumberInput forcing[NODES];
    MeshNilpotentEdgeInput edges[sizeof arcs / sizeof *arcs];
    const int64_t scale = domain == MESH_DOMAIN_Q ? 2 : 1;
    for (size_t i = 0; i < NODES; ++i) {
        forcing[i] = small_integer((int)forcing_numerators[i]);
        if (scale == 2 && forcing_numerators[i]) forcing[i].denominator = small_integer(2).numerator;
    }
    for (size_t i = 0; i < sizeof arcs / sizeof *arcs; ++i) {
        edges[i] = (MeshNilpotentEdgeInput){arcs[i].row, arcs[i].col, arcs[i].variable, small_integer(arcs[i].numerator)};
        if (scale == 2) edges[i].coefficient.denominator = small_integer(2).numerator;
    }
    const MeshNilpotentFamilyInput model = {domain, NODES, VARIABLES, 2, layers, forcing, edges, sizeof arcs / sizeof *arcs};
    int64_t table[POINTS][NODES], weighted[NODES] = {0};
    for (uint64_t point = 0; point < POINTS; ++point) {
        int64_t matrix[NODES][NODES] = {{0}}, mass = 1;
        for (size_t i = 0; i < sizeof arcs / sizeof *arcs; ++i)
            if ((point >> arcs[i].variable) & 1) matrix[arcs[i].row][arcs[i].col] += arcs[i].numerator;
        for (size_t i = 0; i < VARIABLES; ++i)
            mass *= (int64_t)(((point >> i) & 1) ? probabilities[i] : denominators[i] - probabilities[i]);
        /* Solve the dense triangular system directly on each assignment.
         * Both edges on the 0→1→3 path inspect the same binary parameter. */
        for (size_t row = NODES; row-- > 0;) {
            table[point][row] = forcing_numerators[row] * scale * scale;
            for (size_t col = row + 1; col < NODES; ++col) {
                const int64_t product = matrix[row][col] * table[point][col];
                assert(product % scale == 0);
                table[point][row] += product / scale;
            }
            weighted[row] += mass * table[point][row];
        }
    }

    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshValue *family = NULL, *raw_family = NULL, *response = NULL, *raw_response = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK && mesh_context_create(NULL, &foreign) == MESH_OK);
    assert(mesh_simulation_layered(ctx, &model, &family) == MESH_OK);
    assert(mesh_value_import(ctx, "system.nilpotent_family@1", &model, sizeof model, &raw_family) == MESH_OK);
    layers[3] = layers[2];
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshValue *raw[] = {raw_family};
    assert(mesh_simulation_solve(ctx, family, NULL, &response) == MESH_OK);
    assert(mesh_call(ctx, &solve, raw, 1, NULL, &raw_response) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx), foreign_before = mesh_context_usage(foreign);
    MeshValue *unchanged = response;
    const uint64_t bad_point[] = {0, 2, 1}, bad_denominators[] = {2, 0, 4};
    assert(mesh_simulation_layered(ctx, &model, &unchanged) == MESH_INVALID);
    assert(mesh_simulation_layered_at(ctx, response, bad_point, VARIABLES, NULL, &unchanged) == MESH_INVALID);
    assert(mesh_simulation_layered_expectation(ctx, response, probabilities, bad_denominators,
                                               VARIABLES, NULL, &unchanged) == MESH_INVALID);
    assert(mesh_simulation_solve(foreign, family, NULL, &unchanged) == MESH_INVALID);
    assert(mesh_simulation_layered_at(foreign, response, bad_point, VARIABLES, NULL, &unchanged) == MESH_INVALID);
    assert(mesh_simulation_layered_expectation(foreign, response, probabilities, denominators,
                                               VARIABLES, NULL, &unchanged) == MESH_INVALID);
    check_probability_failure(ctx, before, response, unchanged);
    check_probability_failure(foreign, foreign_before, response, unchanged);
    mesh_value_release(raw_family);
    mesh_value_release(family);

    const MeshPolicy policy = mesh_policy_default();
    const MeshValue *inputs[] = {raw_response};
    const int64_t denominator = scale * scale * scale;
    for (uint64_t p = 0; p < POINTS; ++p) {
        const uint64_t point[] = {p & 1, (p >> 1) & 1, (p >> 2) & 1};
        const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, VARIABLES}}};
        const MeshRequest evaluation = {"function.evaluate", &indices, 1};
        MeshValue *result = NULL;
        assert(mesh_simulation_layered_at(ctx, response, point, VARIABLES, &policy, &result) == MESH_OK);
        check_probability_vector(ctx, result, &policy, table[p], table[p], NODES, denominator);
        assert(mesh_call(ctx, &evaluation, inputs, 1, &policy, &result) == MESH_OK);
        check_probability_vector(ctx, result, &policy, table[p], table[p], NODES, denominator);
    }
    const MeshAttr attrs[] = {{"numerators", MESH_ATTR_U64_LIST, {.u64_list = {probabilities, VARIABLES}}},
                              {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, VARIABLES}}}};
    const MeshRequest expectation = {"distribution.expectation", attrs, 2};
    MeshValue *result = NULL;
    assert(mesh_simulation_layered_expectation(ctx, response, probabilities, denominators,
                                               VARIABLES, &policy, &result) == MESH_OK);
    check_probability_vector(ctx, result, &policy, weighted, weighted, NODES, denominator * 32);
    assert(mesh_call(ctx, &expectation, inputs, 1, &policy, &result) == MESH_OK);
    check_probability_vector(ctx, result, &policy, weighted, weighted, NODES, denominator * 32);
    mesh_value_release(raw_response);
    mesh_value_release(response);
    assert(mesh_context_destroy(foreign) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void check_symbolic_adapters(void)
{
    const uint64_t axes[] = {2, 5}, supports[] = {0, 3}, character = 2;
    const MeshNumberInput coefficients[] = {small_integer(1), small_integer(3)}, two = small_integer(2);
    const MeshSymbolicInput polynomial = {2, 2, axes, supports, coefficients, MESH_DOMAIN_Z},
                            spectrum = {2, 1, axes, &character, &two, MESH_DOMAIN_Z};
    MeshContext *ctx = NULL;
    MeshValue *p = NULL, *w = NULL, *explicit_walsh = NULL, *partial = NULL, *entry = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_symbolic_boolean_polynomial(ctx, &polynomial, &p) == MESH_OK);
    assert(mesh_symbolic_walsh(ctx, &spectrum, &explicit_walsh) == MESH_OK);
    assert(mesh_symbolic_to_walsh(ctx, p, NULL, &w) == MESH_OK);
    assert(mesh_symbolic_partial(ctx, p, axes[0], NULL, &partial) == MESH_OK);
    for (uint64_t i = 0; i < 4; ++i) {
        const uint64_t bits[] = {i >> 1, i & 1u};
        const MeshValue *functions[] = {p, w, explicit_walsh, partial};
        const int64_t polynomial_at = 1 + 3 * (int64_t)(bits[0] * bits[1]);
        const int64_t values[] = {polynomial_at, polynomial_at, bits[1] ? -2 : 2, 3 * (int64_t)bits[1]};
        for (size_t f = 0; f < 4; ++f) {
            assert(mesh_symbolic_evaluate_bits(ctx, functions[f], bits, 2, NULL, &entry) == MESH_OK);
            check_scalar(ctx, entry, values[f]);
            mesh_value_release(entry);
        }
    }
    mesh_value_release(partial);
    mesh_value_release(explicit_walsh);
    mesh_value_release(w);
    mesh_value_release(p);
    const MeshPolynomialTermInput term = {1, two};
    const MeshUnivariateInput univariate = {MESH_DOMAIN_Z, 1, &term};
    MeshValue *lower = rational_scalar(ctx, 0, 1), *upper = rational_scalar(ctx, 2, 1);
    assert(mesh_symbolic_polynomial(ctx, &univariate, &p) == MESH_OK);
    assert(mesh_symbolic_definite_integral(ctx, p, lower, upper, NULL, &entry) == MESH_OK);
    check_scalar(ctx, entry, 4); /* Integral of 2x from 0 to 2. */
    mesh_value_release(entry);
    mesh_value_release(upper);
    mesh_value_release(lower);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_graph_adapters(void)
{
    const MeshNumericDagEdge edges[] = {{0, 1, small_integer(2)}, {0, 2, small_integer(1)}, {1, 2, small_integer(3)}};
    const size_t source = 0, sink = 2;
    const MeshNumericDagInput graph = {MESH_DOMAIN_NAT, 3, 3, 1, 1, edges, &source, &sink};
    const MeshNumberInput zero = small_integer(0), one = small_integer(1);
    const MeshNumberInput starts[] = {one, zero}, ends[] = {zero, one},
                          transitions[] = {one, zero, zero, one, zero, one, one, zero};
    const MeshWeightedAutomatonInput automaton = {MESH_DOMAIN_NAT, 2, 2, starts, ends, transitions};
    const uint64_t word[] = {1, 0, 1, 1};
    MeshContext *ctx = NULL;
    MeshValue *dag = NULL, *dfa = NULL, *total = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_graph_dag(ctx, &graph, &dag) == MESH_OK);
    assert(mesh_graph_path_total(ctx, dag, NULL, &total) == MESH_OK);
    check_scalar(ctx, total, 2 * 3 + 1);
    mesh_value_release(total);
    assert(mesh_graph_automaton(ctx, &automaton, &dfa) == MESH_OK);
    assert(mesh_graph_evaluate_word(ctx, dfa, word, 4, NULL, &total) == MESH_OK);
    check_scalar(ctx, total, 1); /* Three ones give odd parity. */
    mesh_value_release(total);
    MeshValue *unchanged = dfa;
    assert(mesh_graph_evaluate_word(ctx, dfa, NULL, 1, NULL, &unchanged) == MESH_INVALID && unchanged == dfa);
    assert(mesh_graph_total_length(ctx, dfa, 4, NULL, &total) == MESH_OK);
    int64_t odd_total = 0;
    for (unsigned bits = 0; bits < 16; ++bits)
        odd_total += (bits ^ (bits >> 1) ^ (bits >> 2) ^ (bits >> 3)) & 1u;
    check_scalar(ctx, total, odd_total);
    mesh_value_release(total);
    mesh_value_release(dfa);
    mesh_value_release(dag);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_i64_cp_import(void)
{
    int64_t terms[] = {-4, 2};
    const MeshCpI64Input input = {NULL, NULL, 0, 2, terms, 2};
    const MeshCpInput other_schema = {.domain = MESH_DOMAIN_Q};
    const char *selector = "function.cp@1/i64-input";
    MeshContext *ctx = NULL;
    MeshValue *cp = NULL, *sum = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, selector, &input, sizeof input, &cp) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(cp, &info) == MESH_OK);
    assert(strcmp(info.format_id, "function.cp@1") == 0);
    assert(info.domain == MESH_DOMAIN_Z && info.guarantee == MESH_PRECISION_EXACT);
    terms[0] = 10;
    assert(mesh_vector_sum(ctx, cp, NULL, &sum) == MESH_OK);
    check_scalar(ctx, sum, -4 + 2);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *unchanged = cp;
    assert(mesh_value_import(ctx, selector, &input, sizeof input - 1, &unchanged) == MESH_INVALID);
    assert(mesh_value_import(ctx, selector, &other_schema, sizeof other_schema, &unchanged) == MESH_INVALID);
    assert(unchanged == cp && mesh_context_usage(ctx).live_bytes == before.live_bytes);
    mesh_value_release(sum);
    mesh_value_release(cp);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_operator_adapters(void)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput u[] = {{.numerator = {1, 1, &two}}, {.numerator = {-1, 1, &one}}},
                          v[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &one}},
                                 {.numerator = {1, 1, &two}}},
                          x[] = {{.numerator = {1, 1, &one}}, {.numerator = {-1, 1, &two}},
                                 {.numerator = {1, 1, &four}}};
    const MeshLowRankInput matrix = {MESH_DOMAIN_Z, 2, 3, 1, u, v, 2, 3};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Z, 3, NULL, x};
    const int64_t expected[] = {6 - 4 + 16, -3 + 2 - 8};
    MeshContext *ctx = NULL, *other_ctx = NULL;
    MeshValue *op = NULL, *point = NULL, *result = NULL, *foreign = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &other_ctx) == MESH_OK);
    assert(mesh_learning_low_rank(ctx, &matrix, &op) == MESH_OK);
    assert(mesh_vector_dense(ctx, &input, &point) == MESH_OK);
    assert(mesh_vector_dense(other_ctx, &input, &foreign) == MESH_OK);
    assert(mesh_learning_apply(ctx, op, point, NULL, &result) == MESH_OK);
    check_vector(ctx, result, expected, 2);
    mesh_value_release(result);
    assert(mesh_vector_apply(ctx, op, point, NULL, &result) == MESH_OK);
    check_vector(ctx, result, expected, 2);
    const MeshValue *observed[] = {result};
    const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest entry = {"vector.entry", &index, 1};
    const MeshRequest sum = {.operation_id = "function.sum"};
    MeshValue *scalar = NULL;
    assert(mesh_call_specialist(ctx, "mesh.vector.entry.v1", &entry, observed, 1, NULL, &scalar) == MESH_OK);
    check_scalar(ctx, scalar, expected[1]);
    mesh_value_release(scalar);
    MeshPolicy dense = mesh_policy_default();
    dense.allow_dense = true;
    dense.compact_only = false;
    assert(mesh_call_specialist(ctx, "mesh.vector.sum.v1", &sum, observed, 1, &dense, &scalar) == MESH_OK);
    check_scalar(ctx, scalar, expected[0] + expected[1]);
    mesh_value_release(scalar);
    puts("registration_oracle mesh.vector.entry.v1 inputs=3 domain=3 case=signed-operator-component checks=1");
    puts("registration_oracle mesh.vector.sum.v1 inputs=3 domain=3 case=signed-operator-vector-sum checks=1");
    MeshValue *unchanged = result;
    assert(mesh_vector_apply(ctx, op, foreign, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == result);
    MeshPolicy wrong_result = mesh_policy_default();
    wrong_result.result_format = "scalar.bigint@1";
    assert(mesh_learning_apply(ctx, op, point, &wrong_result, &unchanged) == MESH_NO_ROUTE);
    assert(unchanged == result);
    mesh_value_release(result);
    mesh_value_release(foreign);
    mesh_value_release(point);
    mesh_value_release(op);
    assert(mesh_context_destroy(other_ctx) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_tensor_adapters(void)
{
    const uint64_t axes[] = {10, 20}, shape[] = {2, 2}, ranks[] = {1, 1, 1}, coordinate = 1;
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput factors[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}},
                                      {.numerator = {1, 1, &three}}, {.numerator = {1, 1, &four}}};
    const MeshCpInput cp = {MESH_DOMAIN_Z, axes, shape, 2, 1, factors, 4};
    const MeshTtInput tt = {MESH_DOMAIN_Z, axes, shape, ranks, 2, factors, 4};
    MeshContext *ctx = NULL;
    MeshValue *product = NULL, *train = NULL, *column = NULL, *row = NULL, *sum = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_tensor_cp(ctx, &cp, &product) == MESH_OK);
    assert(mesh_tensor_tt(ctx, &tt, &train) == MESH_OK);
    assert(mesh_vector_condition(ctx, product, &axes[1], &coordinate, 1, NULL, &column) == MESH_OK);
    assert(mesh_tensor_slice(ctx, train, &axes[0], &coordinate, 1, NULL, &row) == MESH_OK);
    /* The represented grid is [[3,4],[6,8]]. */
    assert(mesh_tensor_sum(ctx, column, NULL, &sum) == MESH_OK);
    check_scalar(ctx, sum, 4 + 8);
    mesh_value_release(sum);
    assert(mesh_tensor_sum(ctx, row, NULL, &sum) == MESH_OK);
    check_scalar(ctx, sum, 6 + 8);
    MeshValue *unchanged = sum;
    assert(mesh_tensor_slice(ctx, train, &axes[0], NULL, 1, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == sum);
    mesh_value_release(sum);
    mesh_value_release(row);
    mesh_value_release(column);
    mesh_value_release(train);
    mesh_value_release(product);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_learning_adapters(void)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput x[] = {{.numerator = {1, 1, &two}}, {.numerator = {1, 1, &three}}},
                          direction[] = {{.numerator = {1, 1, &one}}, {.numerator = {-1, 1, &one}}};
    const MeshNumericVectorInput point_input = {MESH_DOMAIN_Q, 2, NULL, x},
                                 tangent_input = {MESH_DOMAIN_Q, 2, NULL, direction};
    const MeshExpressionNode nodes[] = {{.op = MESH_EXPR_INPUT, .slot = 0},
                                        {.op = MESH_EXPR_INPUT, .slot = 1},
                                        {.op = MESH_EXPR_MULTIPLY, .left = 0, .right = 1},
                                        {.op = MESH_EXPR_POWER, .left = 0, .exponent = 2},
                                        {.op = MESH_EXPR_ADD, .left = 2, .right = 3}};
    const MeshExpressionInput input = {MESH_DOMAIN_Q, 2, 5, 4, NULL, nodes};
    const MeshNumberInput three_q = {.numerator = {1, 1, &three}};
    const int64_t gradient[] = {7, 2}, scaled_gradient[] = {21, 6};
    MeshContext *ctx = NULL;
    MeshValue *expression = NULL, *point = NULL, *tangent = NULL, *seed = NULL;
    MeshValue *value = NULL, *pair = NULL, *slope = NULL, *adjoints = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_learning_expression(ctx, &input, &expression) == MESH_OK);
    assert(mesh_vector_dense(ctx, &point_input, &point) == MESH_OK);
    assert(mesh_vector_dense(ctx, &tangent_input, &tangent) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.rational@1", &three_q, sizeof three_q, &seed) == MESH_OK);
    /* f(x,y) = xy+x^2 at (2,3) has gradient (y+2x, x) = (7,2). */
    assert(mesh_learning_evaluate(ctx, expression, point, NULL, &value) == MESH_OK);
    check_scalar(ctx, value, 10);
    assert(mesh_learning_gradient(ctx, expression, point, NULL, &adjoints) == MESH_OK);
    check_vector(ctx, adjoints, gradient, 2);
    mesh_value_release(adjoints);
    assert(mesh_learning_vjp(ctx, expression, point, seed, NULL, &adjoints) == MESH_OK);
    check_vector(ctx, adjoints, scaled_gradient, 2);
    assert(mesh_learning_directional_derivative(ctx, expression, point, tangent, NULL, &pair) == MESH_OK);
    assert(mesh_tuple_get(ctx, pair, 1, &slope) == MESH_OK);
    check_scalar(ctx, slope, 7 - 2);
    mesh_value_release(slope);
    mesh_value_release(pair);
    mesh_value_release(adjoints);
    mesh_value_release(value);
    mesh_value_release(seed);
    mesh_value_release(tangent);
    mesh_value_release(point);
    mesh_value_release(expression);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    check_i64_cp_import();
    check_field_adapters();
    check_simulation_adapters();
    check_integer_adapters();
    check_adapter_null_arguments(MESH_WORK_GUARANTEED);
    check_adapter_null_arguments(MESH_WORK_INCREMENTAL);
    check_probability_adapters();
    for (unsigned enclosed = 0; enclosed < 2; ++enclosed) {
        check_markov_adapters(enclosed);
        check_pgf_adapters(enclosed);
        check_factor_observable_adapter(enclosed);
    }
    check_probability_output_caps();
    check_weighted_summary_adapter(MESH_DOMAIN_Z);
    check_weighted_summary_adapter(MESH_DOMAIN_Q);
    check_weighted_summary_adapter(MESH_DOMAIN_INTERVAL);
    check_rectangular_stencil_adapter(MESH_BOUNDARY_ZERO, 0);
    check_rectangular_stencil_adapter(MESH_BOUNDARY_PERIODIC, 0);
    check_rectangular_stencil_adapter(MESH_BOUNDARY_ZERO, STENCIL_CELLS * sizeof(int64_t) - 1);
    check_rectangular_stencil_adapter(MESH_BOUNDARY_ZERO, STENCIL_CELLS * sizeof(int64_t));
    check_layered_simulation_adapter(MESH_DOMAIN_Z);
    check_layered_simulation_adapter(MESH_DOMAIN_Q);
    check_symbolic_adapters();
    check_graph_adapters();
    check_operator_adapters();
    check_tensor_adapters();
    check_learning_adapters();
    const uint64_t ids[] = {0, 1}, shape[] = {2, 2};
    const int64_t a[] = {1, 2, 3, 4}, b[] = {1, 1, 1, 1};
    const MeshCpI64Input x = {ids, shape, 2, 1, a, 4}, y = {ids, shape, 2, 1, b, 4};
    const MeshGroupedBernoulli group = {3, 2, 0.25};
    const MeshGroupedBernoulliInput groups = {1, &group, 1};
    MeshContext *c = NULL;
    MeshValue *vx = NULL, *vy = NULL, *dot = NULL, *g = NULL, *m = NULL, *mean = NULL, *variance = NULL;
    MeshValue *sentinel = (MeshValue *)(uintptr_t)1;
    MeshPolicy policy = mesh_policy_default();
    MeshInterval mu, var;
    int64_t result;
    assert(mesh_context_create(NULL, &c) == MESH_OK);
    assert(mesh_vector_factors(c, &x, &vx) == MESH_OK);
    assert(mesh_vector_factors(c, &y, &vy) == MESH_OK);
    assert(mesh_vector_dot(c, vx, vy, NULL, &dot) == MESH_OK);
    assert(mesh_value_get_i64(c, dot, &result) == MESH_OK && result == 21);
    assert(mesh_vector_dot(c, vx, NULL, NULL, &sentinel) == MESH_INVALID && sentinel == (MeshValue *)(uintptr_t)1);
    assert(mesh_vector_factors(c, NULL, &sentinel) == MESH_INVALID && sentinel == (MeshValue *)(uintptr_t)1);
    assert(mesh_probability_groups(c, &groups, &g) == MESH_OK);
    policy.precision = MESH_PRECISION_ENCLOSED;
    assert(mesh_probability_moments(c, g, &policy, &m) == MESH_OK);
    assert(mesh_tuple_get(c, m, 0, &mean) == MESH_OK);
    assert(mesh_tuple_get(c, m, 1, &variance) == MESH_OK);
    assert(mesh_value_get_interval(c, mean, &mu) == MESH_OK && mu.lower <= 2.5 && mu.upper >= 2.5);
    assert(mesh_value_get_interval(c, variance, &var) == MESH_OK && var.lower <= 2.25 && var.upper >= 2.25);
    mesh_value_release(variance); mesh_value_release(mean); mesh_value_release(m); mesh_value_release(g);
    mesh_value_release(dot); mesh_value_release(vy); mesh_value_release(vx);
    assert(mesh_context_destroy(c) == MESH_OK);
    puts("adapter tests passed");
    return 0;
}
