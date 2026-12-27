#include <mesh/formats/simulation.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *invoke(MeshContext *ctx, const char *id, const MeshAttr *attr, const MeshValue *a,
                         const MeshValue *b)
{
    const MeshRequest request = {id, attr, attr ? 1u : 0u};
    const MeshValue *args[] = {a, b};
    MeshValue *out = NULL;
    MeshApiStatus status = mesh_call(ctx, &request, args, b ? 2 : 1, NULL, &out);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s)\n", id, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    return out;
}

static void scalar(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &blob) == MESH_OK);
    if (strcmp(blob.data, expected))
        fprintf(stderr, "expected %s; got %s\n", expected, (const char *)blob.data);
    assert(!strcmp(blob.data, expected));
    mesh_blob_release(ctx, &blob);
}

static void evaluate(MeshContext *ctx, const MeshValue *response, uint64_t bit, const char *expected)
{
    const MeshAttr configuration = {
        .key = "configuration", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
    const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshValue *vector = invoke(ctx, "function.evaluate", &configuration, response, NULL);
    MeshValue *answer = invoke(ctx, "vector.entry", &index, vector, NULL);
    scalar(ctx, answer, expected);
    mesh_value_release(answer);
    mesh_value_release(vector);
}

static void check_rank_one(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, base = {.numerator = {1, 1, &two}};
    const MeshRankOneFamilyInput model = {MESH_DOMAIN_Q, 1, 1, &base, &unit, &unit, &unit, unit};
    MeshValue *family = NULL, *vector = NULL;
    assert(mesh_value_import(ctx, "system.rank1_family@1", &model, sizeof model, &family) == MESH_OK);
    const MeshNumericVectorInput operand = {MESH_DOMAIN_Q, 1, NULL, &unit};
    assert(mesh_value_import(ctx, "vector.number@1", &operand, sizeof operand, &vector) == MESH_OK);
    MeshValue *response = invoke(ctx, "system.solve_family", NULL, family, NULL);
    evaluate(ctx, response, 0, "1/2");
    evaluate(ctx, response, 1, "1/4");

    MeshValue *observed = invoke(ctx, "system.observe", NULL, response, vector);
    const MeshAttr both = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "both"};
    MeshValue *range = invoke(ctx, "function.extrema", &both, observed, NULL);
    const char *ends[] = {"1/4", "1/2"};
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *value = NULL;
        assert(mesh_tuple_get(ctx, range, i, &value) == MESH_OK);
        scalar(ctx, value, ends[i]);
        mesh_value_release(value);
    }

    MeshValue *energy = invoke(ctx, "system.energy", NULL, response, vector);
    const MeshAttr maximum = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "max_with_witness"};
    MeshValue *optimum = invoke(ctx, "function.extrema", &maximum, energy, NULL);
    MeshValue *best = NULL, *witness = NULL;
    assert(mesh_tuple_get(ctx, optimum, 0, &best) == MESH_OK);
    scalar(ctx, best, "1/4");
    assert(mesh_tuple_get(ctx, optimum, 1, &witness) == MESH_OK);
    MeshBlob configuration = {0};
    assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &configuration) == MESH_OK);
    assert(configuration.size == sizeof(uint64_t) && *(const uint64_t *)configuration.data == 0);
    mesh_blob_release(ctx, &configuration);

    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshValue *derivative = invoke(ctx, "calculus.sensitivity", &axis, response, NULL);
    evaluate(ctx, derivative, 0, "1/4");
    evaluate(ctx, derivative, 1, "-1/16");
    mesh_value_release(derivative);
    mesh_value_release(witness);
    mesh_value_release(best);
    mesh_value_release(optimum);
    mesh_value_release(energy);
    mesh_value_release(range);
    mesh_value_release(observed);
    mesh_value_release(response);
    mesh_value_release(vector);
    mesh_value_release(family);
}

static void check_enclosed_rank_one(MeshContext *ctx)
{
    const MeshNumberInput unit = { .interval = { 1, 1 } };
    MeshNumberInput base = { .interval = { 2, 2 } };
    const MeshRankOneFamilyInput spec = {
        MESH_DOMAIN_INTERVAL, 1, 1, &base, &unit, &unit, &unit, unit,
    };
    MeshValue *family = NULL;
    assert(mesh_value_import(ctx, "system.rank1_family@1", &spec, sizeof spec, &family) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *input[] = { family };
    const MeshRequest solve = { .operation_id = "system.solve_family" };
    MeshValue *response = NULL;
    assert(mesh_call(ctx, &solve, input, 1, &policy, &response) == MESH_OK);
    const uint64_t one = 1;
    const MeshAttr configuration = { .key = "configuration", .kind = MESH_ATTR_U64_LIST,
                                    .as.u64_list = { &one, 1 } };
    const MeshAttr at = { .key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0 };
    const MeshRequest evaluate = { "function.evaluate", &configuration, 1 }, get = { "vector.entry", &at, 1 };
    const MeshValue *args[] = { response };
    MeshValue *vector = NULL, *value = NULL;
    assert(mesh_call(ctx, &evaluate, args, 1, &policy, &vector) == MESH_OK);
    const MeshValue *vector_args[] = { vector };
    assert(mesh_call(ctx, &get, vector_args, 1, &policy, &value) == MESH_OK);
    MeshInterval enclosure;
    assert(mesh_value_get_interval(ctx, value, &enclosure) == MESH_OK);
    assert(enclosure.lower <= 0.25 && enclosure.upper >= 0.25);
    mesh_value_release(value);
    mesh_value_release(vector);
    mesh_value_release(response);
    mesh_value_release(family);

    base.interval = (MeshInterval){ -1, 1 };
    assert(mesh_value_import(ctx, "system.rank1_family@1", &spec, sizeof spec, &family) == MESH_OK);
    const MeshValue *uncertain[] = { family };
    MeshValue *untouched = family;
    assert(mesh_call(ctx, &solve, uncertain, 1, &policy, &untouched) == MESH_GUARANTEE);
    assert(untouched == family);
    mesh_value_release(family);
}

static void check_psd_energy(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput zero = {0}, a = { .numerator = { 1, 1, &one } },
                          b = { .numerator = { 1, 1, &two } }, c = { .numerator = { 1, 1, &three } },
                          d = { .numerator = { 1, 1, &four } };
    const MeshNumberInput base[] = { c, a, b }, direction[] = { a, zero }, forcing[] = { a, a },
                          psd[] = { d, b, b, a };
    const MeshRankOneFamilyInput spec = { MESH_DOMAIN_Q, 2, 1, base, direction, forcing, &a, a };
    const MeshNumericVectorInput matrix = { MESH_DOMAIN_Q, 4, NULL, psd };
    MeshValue *family = NULL, *metric = NULL;
    assert(mesh_value_import(ctx, "system.rank1_family@1", &spec, sizeof spec, &family) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &matrix, sizeof matrix, &metric) == MESH_OK);
    MeshValue *response = invoke(ctx, "system.solve_family", NULL, family, NULL);
    MeshValue *energy = invoke(ctx, "system.energy", NULL, response, metric);
    const MeshAttr maximum = { .key = "mode", .kind = MESH_ATTR_STRING, .as.string = "max" };
    MeshValue *value = invoke(ctx, "function.extrema", &maximum, energy, NULL);
    /* The dense solves give (1/5,2/5) and (1/9,4/9). The PSD form is
     * (2x+y)^2, so the maximum is (4/5)^2. */
    scalar(ctx, value, "16/25");
    mesh_value_release(value);
    mesh_value_release(energy);
    mesh_value_release(response);
    mesh_value_release(metric);
    mesh_value_release(family);
}

static void check_interaction(MeshContext *ctx)
{
    const uint32_t one = 1;
    const MeshNumberInput z = {0}, c = {.numerator = {1, 1, &one}};
    const uint64_t layers[] = {0, 1, 2};
    const MeshNumberInput forcing[] = {z, z, c};
    /* Use a support beyond the first machine word. */
    const MeshNilpotentEdgeInput edges[] = {{0, 1, 0, c}, {0, 2, 70, c}, {1, 2, 1, c}};
    const MeshNilpotentFamilyInput spec = {MESH_DOMAIN_Z, 3, 71, 2, layers, forcing, edges, 3};
    MeshValue *family = NULL;
    assert(mesh_value_import(ctx, "system.nilpotent_family@1", &spec, sizeof spec, &family) == MESH_OK);
    MeshValue *response = invoke(ctx, "system.solve_family", NULL, family, NULL);
    uint64_t point[71] = {0};
    const MeshAttr x = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 71}};
    const MeshAttr i = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    for (uint64_t bits = 0; bits < 8; ++bits) {
        point[0] = bits & 1;
        point[1] = (bits >> 1) & 1;
        point[70] = (bits >> 2) & 1;
        MeshValue *value = invoke(ctx, "function.evaluate", &x, response, NULL);
        MeshValue *y = invoke(ctx, "vector.entry", &i, value, NULL);
        /* Independent solution of the explicit triangular equations. */
        const uint64_t y2 = 1, y1 = point[1] * y2, y0 = point[0] * y1 + point[70] * y2;
        int64_t got;
        assert(mesh_value_get_i64(ctx, y, &got) == MESH_OK && got == (int64_t)y0);
        mesh_value_release(y);
        mesh_value_release(value);
    }
    uint64_t ns[71], ds[71];
    for (size_t j = 0; j < 71; ++j) {
        ns[j] = 1;
        ds[j] = 2;
    }
    const MeshAttr probability[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ns, 71}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ds, 71}},
    };
    const MeshRequest expectation = {"distribution.expectation", probability, 2};
    const MeshValue *args[] = {response};
    MeshValue *mean = NULL;
    assert(mesh_call(ctx, &expectation, args, 1, NULL, &mean) == MESH_OK);
    MeshValue *mean0 = invoke(ctx, "vector.entry", &i, mean, NULL);
    scalar(ctx, mean0, "3/4");
    mesh_value_release(mean0);
    mesh_value_release(mean);
    mesh_value_release(response);
    mesh_value_release(family);
}

static MeshValue *sim_import(MeshContext *ctx, const char *format, const void *input, size_t size)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, size, &value) == MESH_OK);
    return value;
}

static MeshValue *sim_call(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                           const MeshValue *const *args, size_t count, const MeshPolicy *policy)
{
    MeshValue *value = NULL;
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, args, count, policy, &value);
    if (status != MESH_OK)
        fprintf(stderr, "%s: %s (%s), work=%zu\n", implementation, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    assert(status == MESH_OK);
    return value;
}

typedef struct {
    const char *pin;
    MeshDomain left, right, result;
    bool binary;
} SimulationOracle;

static SimulationOracle sim_oracle(const char *pin, const MeshValue *left, const MeshValue *right, const MeshValue *result)
{
    MeshValueInfo input, output;
    assert(mesh_value_describe(left, &input) == MESH_OK);
    assert(mesh_value_describe(result, &output) == MESH_OK);
    SimulationOracle evidence = {.pin = pin, .left = input.domain, .result = output.domain, .binary = right != NULL};
    if (right) {
        assert(mesh_value_describe(right, &input) == MESH_OK);
        evidence.right = input.domain;
    }
    return evidence;
}

static void sim_receipt(SimulationOracle evidence, const char *oracle, size_t checks)
{
    assert(evidence.pin && checks);
    if (evidence.binary)
        printf("registration_oracle %s inputs=%d,%d domain=%d case=%s checks=%zu\n",
               evidence.pin, (int)evidence.left, (int)evidence.right, (int)evidence.result, oracle, checks);
    else
        printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n",
               evidence.pin, (int)evidence.left, (int)evidence.result, oracle, checks);
}

static void sim_rejected(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                         const MeshValue *const *args, size_t count, const MeshPolicy *policy,
                         MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *value = sentinel;
    const MeshAccounting prior = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, args, count, policy, &value);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation, mesh_status_string(expected), mesh_status_string(status));
    assert(status == expected && value == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == prior.live_bytes && after.emitted_bytes == prior.emitted_bytes);
}

static void sim_bad_import(MeshContext *ctx, const char *format, const void *input, size_t size,
                           MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *value = sentinel;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_value_import(ctx, format, input, size, &value) == expected);
    assert(value == sentinel && mesh_context_usage(ctx).live_bytes == live);
}

static MeshValue *one_operand(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                              MeshValue *input, const MeshPolicy *policy)
{
    const MeshValue *args[] = {input};
    return sim_call(ctx, implementation, request, args, 1, policy);
}

static MeshValue *vector_item(MeshContext *ctx, MeshValue *vector, uint64_t index, const MeshPolicy *policy)
{
    const MeshAttr item = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = index};
    const MeshRequest request = {"vector.entry", &item, 1};
    const MeshValue *args[] = {vector};
    MeshValue *value = NULL;
    assert(mesh_call(ctx, &request, args, 1, policy, &value) == MESH_OK);
    return value;
}

static void exact_fraction(MeshContext *ctx, MeshValue *value, int64_t num, int64_t den)
{
    int64_t a = num < 0 ? -num : num, b = den;
    while (b) {
        const int64_t mod = a % b;
        a = b;
        b = mod;
    }
    num /= a;
    den /= a;
    char expected[64];
    if (den == 1)
        snprintf(expected, sizeof expected, "%" PRId64, num);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, num, den);
    scalar(ctx, value, expected);
    mesh_value_release(value);
}

static int64_t rank_parameter(const uint64_t *configuration)
{
    return 2 + (configuration[0] ? 1 : -1) - (configuration[1] ? 2 : -2);
}

static void dense_rank_one_oracle(void)
{
    enum { configurations = 8, components = 2 };
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}},
                          neg = {.numerator = {-1, 1, &one}}, double_unit = {.numerator = {1, 1, &two}},
                          negtwo = {.numerator = {-1, 1, &two}};
    MeshNumberInput base[] = {{.numerator = {1, 1, &four}}, unit, {.numerator = {1, 1, &three}}};
    MeshNumberInput direction[] = {unit, neg}, forcing[] = {double_unit, unit}, weights[] = {unit, negtwo, zero};
    const MeshNumberInput observation[] = {double_unit, neg}, matrix[] = {double_unit, unit, unit, double_unit};
    const MeshNumberInput rational_observation[] = {
        {.numerator = double_unit.numerator, .denominator = {1, 1, &three}},
        {.numerator = neg.numerator, .denominator = {1, 1, &three}},
    };
    const MeshRankOneFamilyInput spec = {MESH_DOMAIN_Q, 2, 3, base, direction, forcing, weights, double_unit};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Z, 2, NULL, observation},
                                 rational_row = {MESH_DOMAIN_Q, 2, NULL, rational_observation},
                                 form = {MESH_DOMAIN_Q, 4, NULL, matrix};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *family = sim_import(ctx, "system.rank1_family@1", &spec, sizeof spec);
    MeshValue *ell = sim_import(ctx, "vector.number@1", &row, sizeof row);
    MeshValue *ell_q = sim_import(ctx, "vector.number@1", &rational_row, sizeof rational_row);
    MeshValue *metric = sim_import(ctx, "vector.number@1", &form, sizeof form);
    base[0] = zero;
    direction[0] = zero;
    forcing[1] = zero;
    weights[0] = zero;
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshRequest energy = {.operation_id = "system.energy"};
    MeshValue *response = one_operand(ctx, "S27.solve.v1", &solve, family, NULL);
    const SimulationOracle solve_oracle = sim_oracle("S27.solve.v1", family, NULL, response);
    mesh_value_release(family);
    const MeshValue *observation_args[] = {response, ell}, *rational_args[] = {response, ell_q},
                    *energy_args[] = {response, metric};
    MeshValue *observed = sim_call(ctx, "S27.observe.v1", &observe, observation_args, 2, NULL);
    MeshValue *observed_q = sim_call(ctx, "S27.observe.v1", &observe, rational_args, 2, NULL);
    MeshValue *quadratic = sim_call(ctx, "S27.energy.v1", &energy, energy_args, 2, NULL);
    const SimulationOracle observe_oracle = sim_oracle("S27.observe.v1", response, ell, observed);
    const SimulationOracle observe_q_oracle = sim_oracle("S27.observe.v1", response, ell_q, observed_q);
    const SimulationOracle energy_oracle = sim_oracle("S27.energy.v1", response, metric, quadratic);
    mesh_value_release(ell);
    mesh_value_release(ell_q);
    mesh_value_release(metric);
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0};
    const MeshRequest sensitivity = {"calculus.sensitivity", &axis, 1};
    MeshValue *derivative = one_operand(ctx, "S27.sensitivity.v1", &sensitivity, response, NULL);
    int64_t low_num = 0, low_den = 0, high_num = 0, high_den = 0, max_energy = 0, max_den = 0;
    for (uint64_t bits = 0; bits < configurations; ++bits) {
        const uint64_t point[] = {bits & 1, (bits >> 1) & 1, (bits >> 2) & 1};
        const int64_t t = rank_parameter(point);
        /* Dense determinant and Cramer's rule for [[4+t,1-t],[1-t,3+t]]. */
        const int64_t determinant = (4 + t) * (3 + t) - (1 - t) * (1 - t);
        const int64_t x = 2 * (3 + t) - (1 - t), y = (4 + t) - 2 * (1 - t);
        const int64_t scalar_num = 2 * x - y, energy_num = 2 * (x * x + x * y + y * y);
        const int64_t squared = determinant * determinant;
        const MeshAttr signs = {.key = "configuration", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
        const MeshRequest evaluate = {"function.evaluate", &signs, 1};
        MeshValue *vector = one_operand(ctx, "S27.response.evaluate.v1", &evaluate, response, NULL);
        exact_fraction(ctx, vector_item(ctx, vector, 0, NULL), x, determinant);
        exact_fraction(ctx, vector_item(ctx, vector, 1, NULL), y, determinant);
        mesh_value_release(vector);
        vector = one_operand(ctx, "S27.response.evaluate.v1", &evaluate, derivative, NULL);
        const int64_t sign = point[0] ? 1 : -1;
        exact_fraction(ctx, vector_item(ctx, vector, 0, NULL), sign * (3 * determinant - 9 * x), squared);
        exact_fraction(ctx, vector_item(ctx, vector, 1, NULL), sign * (3 * determinant - 9 * y), squared);
        if (bits + 1 == configurations)
            sim_receipt(sim_oracle("S27.response.evaluate.v1", derivative, NULL, vector),
                        "dense-cramer-responses", 2 * configurations * components);
        mesh_value_release(vector);
        exact_fraction(ctx, one_operand(ctx, "S27.observation.evaluate.v1", &evaluate, observed, NULL),
                       scalar_num, determinant);
        exact_fraction(ctx, one_operand(ctx, "S27.observation.evaluate.v1", &evaluate, observed_q, NULL),
                       scalar_num, 3 * determinant);
        MeshValue *energy_at = one_operand(ctx, "S27.observation.evaluate.v1", &evaluate, quadratic, NULL);
        const SimulationOracle eval_oracle = sim_oracle("S27.observation.evaluate.v1", quadratic, NULL, energy_at);
        exact_fraction(ctx, energy_at, energy_num, squared);
        if (bits + 1 == configurations)
            sim_receipt(eval_oracle, "dense-cramer-observations", 3 * configurations);
        if (!low_den || scalar_num * low_den < low_num * determinant) {
            low_num = scalar_num;
            low_den = determinant;
        }
        if (!high_den || scalar_num * high_den > high_num * determinant) {
            high_num = scalar_num;
            high_den = determinant;
        }
        if (!max_den || energy_num * max_den > max_energy * squared) {
            max_energy = energy_num;
            max_den = squared;
        }
    }
    sim_receipt(solve_oracle, "dense-cramer-solve", configurations * components);
    sim_receipt(observe_oracle, "dense-cramer-observe", configurations);
    sim_receipt(observe_q_oracle, "dense-cramer-observe", configurations);
    sim_receipt(energy_oracle, "dense-cramer-energy", configurations);
    sim_receipt(sim_oracle("S27.sensitivity.v1", response, NULL, derivative),
                "dense-cramer-sensitivity", configurations * components);
    MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "both"};
    const MeshRequest extrema = {"function.extrema", &mode, 1};
    MeshValue *bounds = one_operand(ctx, "S27.extrema.v1", &extrema, observed, NULL), *part = NULL;
    assert(mesh_tuple_get(ctx, bounds, 0, &part) == MESH_OK);
    exact_fraction(ctx, part, low_num, low_den);
    assert(mesh_tuple_get(ctx, bounds, 1, &part) == MESH_OK);
    exact_fraction(ctx, part, high_num, high_den);
    mesh_value_release(bounds);
    mode.as.string = "max_with_witness";
    bounds = one_operand(ctx, "S27.extrema.v1", &extrema, quadratic, NULL);
    assert(mesh_tuple_get(ctx, bounds, 0, &part) == MESH_OK);
    exact_fraction(ctx, part, max_energy, max_den);
    assert(mesh_tuple_get(ctx, bounds, 1, &part) == MESH_OK);
    MeshBlob witness = {0};
    assert(mesh_value_export(ctx, part, "array/row-major-u64", NULL, 0, &witness) == MESH_OK);
    const uint64_t *bits = witness.data;
    assert(witness.size == 3 * sizeof *bits && bits[0] <= 1 && bits[1] <= 1 && bits[2] <= 1);
    const int64_t t = rank_parameter(bits), x = 5 + 3 * t, y = 2 + 3 * t, determinant = 11 + 9 * t;
    assert(2 * (x * x + x * y + y * y) * max_den == max_energy * determinant * determinant);
    sim_receipt(sim_oracle("S27.extrema.v1", quadratic, NULL, bounds), "dense-cramer-extrema", 4);
    mesh_blob_release(ctx, &witness);
    mesh_value_release(part);
    mesh_value_release(bounds);
    mesh_value_release(derivative);
    mesh_value_release(quadratic);
    mesh_value_release(observed_q);
    mesh_value_release(observed);
    mesh_value_release(response);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshInterval enclosure(MeshContext *ctx, MeshValue *value)
{
    MeshInterval bound;
    assert(mesh_value_get_interval(ctx, value, &bound) == MESH_OK);
    mesh_value_release(value);
    return bound;
}

static void encloses(MeshInterval bounds, long double exact)
{
    assert(bounds.lower <= exact && exact <= bounds.upper);
}

static void enclosed_dense_rank_one(void)
{
    enum { configurations = 2, corner_count = 32 };
    const double d = 1.0 / 4096.0;
    const MeshNumberInput unit = {.interval = {1, 1}}, base = {.interval = {2, 2 + d}},
                          forcing = {.interval = {1, 1 + d}}, weight = {.interval = {0.5, 0.5 + d}},
                          row = {.interval = {-2, -2 + d}}, metric = {.interval = {1.5, 1.5 + d}};
    const MeshRankOneFamilyInput spec = {MESH_DOMAIN_INTERVAL, 1, 1, &base, &unit, &forcing, &weight, unit};
    const MeshNumericVectorInput observe_vector = {MESH_DOMAIN_INTERVAL, 1, NULL, &row},
                                 energy_vector = {MESH_DOMAIN_INTERVAL, 1, NULL, &metric};
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshRequest energy = {.operation_id = "system.energy"};
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0};
    const MeshRequest sensitivity = {"calculus.sensitivity", &axis, 1};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *family = sim_import(ctx, "system.rank1_family@1", &spec, sizeof spec);
    MeshValue *observation = sim_import(ctx, "vector.number@1", &observe_vector, sizeof observe_vector);
    MeshValue *form = sim_import(ctx, "vector.number@1", &energy_vector, sizeof energy_vector);
    MeshValue *response = one_operand(ctx, "S27.solve.v1", &solve, family, &policy);
    const MeshValue *observe_args[] = {response, observation}, *energy_args[] = {response, form};
    MeshValue *dot = sim_call(ctx, "S27.observe.v1", &observe, observe_args, 2, &policy);
    MeshValue *quadratic = sim_call(ctx, "S27.energy.v1", &energy, energy_args, 2, &policy);
    MeshValue *derivative = one_operand(ctx, "S27.sensitivity.v1", &sensitivity, response, &policy);
    MeshInterval results[configurations][4];
    SimulationOracle response_eval = {0}, observation_eval = {0};
    for (uint64_t bit = 0; bit < configurations; ++bit) {
        const MeshAttr cfg = {.key = "configuration", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
        const MeshRequest evaluate = {"function.evaluate", &cfg, 1};
        MeshValue *v = one_operand(ctx, "S27.response.evaluate.v1", &evaluate, response, &policy);
        results[bit][0] = enclosure(ctx, vector_item(ctx, v, 0, &policy));
        response_eval = sim_oracle("S27.response.evaluate.v1", response, NULL, v);
        mesh_value_release(v);
        v = one_operand(ctx, "S27.response.evaluate.v1", &evaluate, derivative, &policy);
        results[bit][1] = enclosure(ctx, vector_item(ctx, v, 0, &policy));
        mesh_value_release(v);
        MeshValue *dot_at = one_operand(ctx, "S27.observation.evaluate.v1", &evaluate, dot, &policy);
        observation_eval = sim_oracle("S27.observation.evaluate.v1", dot, NULL, dot_at);
        results[bit][2] = enclosure(ctx, dot_at);
        results[bit][3] = enclosure(ctx, one_operand(ctx, "S27.observation.evaluate.v1", &evaluate, quadratic, &policy));
    }
    MeshAttr extreme = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "both"};
    const MeshRequest extrema = {"function.extrema", &extreme, 1};
    MeshValue *pair = one_operand(ctx, "S27.extrema.v1", &extrema, dot, &policy), *item = NULL;
    const SimulationOracle extrema_oracle = sim_oracle("S27.extrema.v1", dot, NULL, pair);
    assert(mesh_tuple_get(ctx, pair, 0, &item) == MESH_OK);
    const MeshInterval minimum = enclosure(ctx, item);
    assert(mesh_tuple_get(ctx, pair, 1, &item) == MESH_OK);
    const MeshInterval maximum = enclosure(ctx, item);
    mesh_value_release(pair);
    extreme.as.string = "max";
    const MeshInterval energy_max = enclosure(ctx, one_operand(ctx, "S27.extrema.v1", &extrema, quadratic, &policy));
    for (unsigned corners = 0; corners < corner_count; ++corners) {
        const long double a = 2 + ((corners & 1) ? d : 0), f = 1 + ((corners & 2) ? d : 0),
                          w = 0.5 + ((corners & 4) ? d : 0), l = -2 + ((corners & 8) ? d : 0),
                          q = 1.5 + ((corners & 16) ? d : 0);
        for (size_t bit = 0; bit < configurations; ++bit) {
            const long double sign = bit ? 1 : -1, effective_matrix = a + 1 + sign * w;
            const long double x = f / effective_matrix;
            encloses(results[bit][0], x);
            encloses(results[bit][1], -sign * x / effective_matrix);
            encloses(results[bit][2], l * x);
            encloses(results[bit][3], q * x * x);
            if (!bit) {
                encloses(minimum, l * x);
                encloses(energy_max, q * x * x);
            } else {
                encloses(maximum, l * x);
            }
        }
    }
    const size_t samples = configurations * corner_count;
    sim_receipt(sim_oracle("S27.solve.v1", family, NULL, response), "interval-corner-solve", samples);
    sim_receipt(sim_oracle("S27.observe.v1", response, observation, dot), "interval-corner-observe", samples);
    sim_receipt(sim_oracle("S27.energy.v1", response, form, quadratic), "interval-corner-energy", samples);
    sim_receipt(sim_oracle("S27.sensitivity.v1", response, NULL, derivative), "interval-corner-sensitivity", samples);
    sim_receipt(response_eval, "interval-corner-responses", 2 * samples);
    sim_receipt(observation_eval, "interval-corner-observations", 2 * samples);
    sim_receipt(extrema_oracle, "interval-corner-extrema", 3 * corner_count);
    const MeshValue *solve_args[] = {family};
    sim_rejected(ctx, "S27.solve.v1", &solve, solve_args, 1, NULL, family, MESH_GUARANTEE);
    const int rounding = fegetround();
    if (rounding != -1 && fesetround(FE_UPWARD) == 0) {
        MeshValue *out = family;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S27.solve.v1", &solve, solve_args, 1, &policy, &out);
        assert(fesetround(rounding) == 0);
        assert((status == MESH_GUARANTEE || status == MESH_NO_ROUTE) && out == family);
    }
    mesh_value_release(derivative);
    mesh_value_release(quadratic);
    mesh_value_release(dot);
    mesh_value_release(response);
    mesh_value_release(form);
    mesh_value_release(observation);
    mesh_value_release(family);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void interval_extrema_guards(void)
{
    const MeshNumberInput unit = {.interval = {1, 1}}, base = {.interval = {2, 2.125}},
                          positive = {.interval = {0.125, 0.125}}, uncertain = {.interval = {-0.25, 0.25}},
                          zero = {.interval = {0, 0}};
    MeshRankOneFamilyInput spec = {MESH_DOMAIN_INTERVAL, 1, 1, &base, &unit, &unit, &uncertain, zero};
    const MeshNumericVectorInput row = {MESH_DOMAIN_INTERVAL, 1, NULL, &unit};
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "both"};
    const MeshRequest extrema = {"function.extrema", &mode, 1};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *ell = sim_import(ctx, "vector.number@1", &row, sizeof row);
    for (size_t variant = 0; variant < 3; ++variant) {
        if (variant == 1) {
            spec.parameter_count = 0;
            spec.weights = NULL;
        } else if (variant == 2) {
            spec.parameter_count = 1;
            spec.weights = &zero;
            spec.offset = positive;
        }
        MeshValue *family = sim_import(ctx, "system.rank1_family@1", &spec, sizeof spec);
        MeshValue *response = one_operand(ctx, "S27.solve.v1", &solve, family, &policy);
        const MeshValue *operands[] = {response, ell};
        MeshValue *observed = sim_call(ctx, "S27.observe.v1", &observe, operands, 2, &policy);
        const MeshValue *args[] = {observed};
        if (!variant) {
            sim_rejected(ctx, "S27.extrema.v1", &extrema, args, 1, &policy, observed, MESH_GUARANTEE);
        } else {
            MeshValue *bounds = one_operand(ctx, "S27.extrema.v1", &extrema, observed, &policy), *item = NULL;
            for (size_t i = 0; i < 2; ++i) {
                assert(mesh_tuple_get(ctx, bounds, i, &item) == MESH_OK);
                const MeshInterval value = enclosure(ctx, item);
                const long double offset = variant == 2 ? 0.125L : 0;
                encloses(value, 1 / (2.125L + offset));
                encloses(value, 1 / (2.0L + offset));
            }
            mesh_value_release(bounds);
        }
        mesh_value_release(observed);
        mesh_value_release(response);
        mesh_value_release(family);
    }
    const MeshRankOneFamilyInput malformed = {.domain = MESH_DOMAIN_INTERVAL, .dimension = 1};
    sim_bad_import(ctx, "system.rank1_family@1", &malformed, sizeof malformed, ell, MESH_INVALID);
    mesh_value_release(ell);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void rank_one_boundary_guards(void)
{
    const uint32_t one = 1, two = 2, eight = 8, fifteen = 15;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, base = {.numerator = {1, 1, &two}},
                          almost = {.numerator = {1, 1, &fifteen}, .denominator = {1, 1, &eight}},
                          negative = {.numerator = {-1, 1, &one}};
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshRequest energy = {.operation_id = "system.energy"};
    for (size_t cap = 127; cap <= 128; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        const MeshRankOneFamilyInput input = {MESH_DOMAIN_Q, 1, 1, &base, &unit, &unit, &unit, unit};
        MeshValue *value = sim_import(ctx, "system.rank1_family@1", &input, sizeof input);
        const MeshValue *args[] = {value};
        if (cap == 127)
            sim_rejected(ctx, "S27.solve.v1", &solve, args, 1, NULL, value, MESH_BUDGET);
        else {
            MeshValue *result = one_operand(ctx, "S27.solve.v1", &solve, value, NULL);
            MeshValueInfo info;
            assert(mesh_value_describe(result, &info) == MESH_OK && info.domain == MESH_DOMAIN_Q);
            mesh_value_release(result);
        }
        mesh_value_release(value);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshRankOneFamilyInput input = {MESH_DOMAIN_Q, 1, 1, &base, &unit, &unit, &almost, zero};
    MeshValue *family = sim_import(ctx, "system.rank1_family@1", &input, sizeof input);
    MeshValue *response = one_operand(ctx, "S27.solve.v1", &solve, family, NULL);
    uint64_t bits[] = {0};
    MeshAttr point = {.key = "configuration", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 1}};
    const MeshRequest evaluate = {"function.evaluate", &point, 1};
    MeshValue *vector = one_operand(ctx, "S27.response.evaluate.v1", &evaluate, response, NULL);
    exact_fraction(ctx, vector_item(ctx, vector, 0, NULL), 8, 1);
    mesh_value_release(vector);
    const MeshValue *args[] = {response};
    bits[0] = 2;
    sim_rejected(ctx, "S27.response.evaluate.v1", &evaluate, args, 1, NULL, response, MESH_INVALID);
    bits[0] = 0;
    point.as.u64_list.length = 0;
    sim_rejected(ctx, "S27.response.evaluate.v1", &evaluate, args, 1, NULL, response, MESH_INVALID);
    point.as.u64_list.length = 1;
    const MeshAttr bad_axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 1};
    const MeshRequest derivative = {"calculus.sensitivity", &bad_axis, 1};
    sim_rejected(ctx, "S27.sensitivity.v1", &derivative, args, 1, NULL, response, MESH_INVALID);

    const uint64_t wrong_label = 42;
    const MeshNumericVectorInput misaligned = {MESH_DOMAIN_Q, 1, &wrong_label, &unit};
    MeshValue *other = sim_import(ctx, "vector.number@1", &misaligned, sizeof misaligned);
    const MeshValue *wrong_basis[] = {response, other};
    sim_rejected(ctx, "S27.observe.v1", &observe, wrong_basis, 2, NULL, response, MESH_INVALID);
    mesh_value_release(other);
    const MeshNumericVectorInput non_psd = {MESH_DOMAIN_Q, 1, NULL, &negative};
    MeshValue *metric = sim_import(ctx, "vector.number@1", &non_psd, sizeof non_psd);
    const MeshValue *energy_args[] = {response, metric};
    MeshValue *observation = sim_call(ctx, "S27.energy.v1", &energy, energy_args, 2, NULL);
    exact_fraction(ctx, one_operand(ctx, "S27.observation.evaluate.v1", &evaluate, observation, NULL), -64, 1);
    const MeshAttr maximum = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "max"};
    const MeshRequest extrema = {"function.extrema", &maximum, 1};
    const MeshValue *nonconvex[] = {observation};
    sim_rejected(ctx, "S27.extrema.v1", &extrema, nonconvex, 1, NULL, observation, MESH_GUARANTEE);
    MeshContext *foreign_ctx = NULL;
    assert(mesh_context_create(NULL, &foreign_ctx) == MESH_OK);
    other = sim_import(foreign_ctx, "vector.number@1", &non_psd, sizeof non_psd);
    const MeshValue *foreign[] = {response, other};
    sim_rejected(ctx, "S27.energy.v1", &energy, foreign, 2, NULL, response, MESH_INVALID);
    mesh_value_release(other);
    assert(mesh_context_destroy(foreign_ctx) == MESH_OK);
    mesh_value_release(metric);
    mesh_value_release(observation);
    mesh_value_release(response);
    mesh_value_release(family);

    input.weights = &base;
    family = sim_import(ctx, "system.rank1_family@1", &input, sizeof input);
    const MeshValue *singular[] = {family};
    sim_rejected(ctx, "S27.solve.v1", &solve, singular, 1, NULL, family, MESH_GUARANTEE);
    mesh_value_release(family);
    input.base_lower = &zero;
    family = sim_import(ctx, "system.rank1_family@1", &input, sizeof input);
    const MeshValue *zero_pivot[] = {family};
    sim_rejected(ctx, "S27.solve.v1", &solve, zero_pivot, 1, NULL, family, MESH_GUARANTEE);
    input.dimension = SIZE_MAX;
    sim_bad_import(ctx, "system.rank1_family@1", &input, sizeof input, family, MESH_BUDGET);
    input = (MeshRankOneFamilyInput){MESH_DOMAIN_Q, 1, 0, &base, &zero, &unit, NULL, zero};
    MeshValue *constant = sim_import(ctx, "system.rank1_family@1", &input, sizeof input);
    response = one_operand(ctx, "S27.solve.v1", &solve, constant, NULL);
    point.as.u64_list.length = 0;
    point.as.u64_list.data = NULL;
    vector = one_operand(ctx, "S27.response.evaluate.v1", &evaluate, response, NULL);
    exact_fraction(ctx, vector_item(ctx, vector, 0, NULL), 1, 2);
    mesh_value_release(vector);
    mesh_value_release(response);
    mesh_value_release(constant);
    mesh_value_release(family);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

typedef struct { size_t row, col, variable; int numerator; } DenseEdge;

static void dense_layered_oracle(MeshDomain domain)
{
    static const DenseEdge arcs[] = {
        {0, 1, 0, 2}, {0, 1, 0, -1}, {0, 2, 2, 3}, {0, 3, 1, -2},
        {1, 2, 0, 1}, {1, 3, 2, 2}, {2, 3, 1, -1},
    };
    enum { n = 4, variables = 3, assignments = 1 << variables, edge_count = sizeof arcs / sizeof arcs[0] };
    const uint32_t two = 2, force_magnitude[] = {1, 2, 3, 4};
    const int64_t forcing_units[] = {1, -2, 3, 4};
    const bool rational = domain == MESH_DOMAIN_Q;
    const MeshIntegerInput denominator = rational ? (MeshIntegerInput){1, 1, &two} : (MeshIntegerInput){0};
    const int64_t divisor = rational ? 2 : 1, scale = rational ? 16 : 1;
    uint64_t layers[] = {0, 1, 2, 3};
    uint32_t magnitudes[edge_count];
    MeshNumberInput forcing[n];
    MeshNilpotentEdgeInput edges[edge_count];
    for (size_t i = 0; i < n; ++i)
        forcing[i] = (MeshNumberInput){.numerator = {i == 1 ? -1 : 1, 1, force_magnitude + i},
                                      .denominator = denominator};
    for (size_t i = 0; i < edge_count; ++i) {
        const int numerator = arcs[i].numerator;
        magnitudes[i] = (uint32_t)(numerator < 0 ? -numerator : numerator);
        edges[i] = (MeshNilpotentEdgeInput){arcs[i].row, arcs[i].col, arcs[i].variable,
                    {.numerator = {numerator < 0 ? -1 : 1, 1, magnitudes + i}, .denominator = denominator}};
    }
    const MeshNilpotentFamilyInput spec = {domain, n, variables, 3, layers, forcing, edges, edge_count};
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *family = sim_import(ctx, "system.nilpotent_family@1", &spec, sizeof spec);
    layers[0] = 3;
    edges[0].col = 3;
    forcing[3] = (MeshNumberInput){0};
    MeshValue *response = one_operand(ctx, "S29.layered.solve.v1", &solve, family, NULL);
    const SimulationOracle solve_oracle = sim_oracle("S29.layered.solve.v1", family, NULL, response);
    mesh_value_release(family);
    const uint64_t probability_n[] = {1, 1, 3}, probability_d[] = {4, 3, 4};
    int64_t means[n] = {0};
    for (uint64_t assignment = 0; assignment < assignments; ++assignment) {
        const uint64_t point[] = {assignment & 1, (assignment >> 1) & 1, (assignment >> 2) & 1};
        int64_t matrix[n][n] = {{0}}, scaled[n];
        for (size_t i = 0; i < edge_count; ++i)
            if (point[arcs[i].variable])
                matrix[arcs[i].row][arcs[i].col] += arcs[i].numerator;
        /* Dense triangular solve of (I - N)x=f. Scaling by 16 makes
         * every intermediate integer for this four-layer half-unit system. */
        for (size_t i = n; i-- > 0;) {
            scaled[i] = (scale / divisor) * forcing_units[i];
            for (size_t j = i + 1; j < n; ++j) {
                const int64_t contribution = matrix[i][j] * scaled[j];
                assert(contribution % divisor == 0);
                scaled[i] += contribution / divisor;
            }
        }
        int64_t mass = 1;
        for (size_t i = 0; i < variables; ++i)
            mass *= point[i] ? probability_n[i] : probability_d[i] - probability_n[i];
        const MeshAttr query = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, variables}};
        const MeshRequest evaluate = {"function.evaluate", &query, 1};
        MeshValue *vector = one_operand(ctx, "S29.layered.evaluate.v1", &evaluate, response, NULL);
        for (size_t i = 0; i < n; ++i) {
            exact_fraction(ctx, vector_item(ctx, vector, i, NULL), scaled[i], scale);
            means[i] += mass * scaled[i];
        }
        if (assignment + 1 == assignments)
            sim_receipt(sim_oracle("S29.layered.evaluate.v1", response, NULL, vector),
                        "dense-triangular-evaluate", n * assignments);
        mesh_value_release(vector);
    }
    sim_receipt(solve_oracle, "dense-triangular-solve", n * assignments);
    if (rational) {
        const MeshAttr probabilities[] = {
            {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {probability_n, variables}},
            {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {probability_d, variables}},
            {.key = "joint", .kind = MESH_ATTR_BOOL, .as.boolean = true},
        };
        MeshRequest expectation = {"distribution.expectation", probabilities, 2};
        MeshValue *mean = one_operand(ctx, "S29.layered.expectation.v1", &expectation, response, NULL);
        for (size_t i = 0; i < n; ++i)
            exact_fraction(ctx, vector_item(ctx, mean, i, NULL), means[i], scale * 4 * 3 * 4);
        sim_receipt(sim_oracle("S29.layered.expectation.v1", response, NULL, mean), "weighted-dense-assignments", n);
        mesh_value_release(mean);
        expectation.attr_count = 3;
        const MeshValue *args[] = {response};
        sim_rejected(ctx, "S29.layered.expectation.v1", &expectation, args, 1, NULL, response, MESH_INVALID);
    }
    mesh_value_release(response);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void layered_guards_and_fill(void)
{
    const uint32_t one = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput force[] = {unit, unit, unit};
    const uint64_t layers[] = {0, 1, 2}, decreasing[] = {1, 0, 2}, equal[] = {0, 0, 2};
    const MeshNilpotentEdgeInput chain[] = {{0, 1, 0, unit}, {1, 2, 1, unit}},
                                 misplaced[] = {{1, 2, 1, unit}, {0, 1, 0, unit}},
                                 wrong_variable[] = {{0, 1, 2, unit}, {1, 2, 1, unit}};
    const MeshNilpotentFamilyInput input = {MESH_DOMAIN_Z, 3, 2, 2, layers, force, chain, 2};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *family = sim_import(ctx, "system.nilpotent_family@1", &input, sizeof input);
    const MeshNilpotentFamilyInput bad[] = {
        {MESH_DOMAIN_Z, 3, 2, 2, decreasing, force, chain, 2},
        {MESH_DOMAIN_Z, 3, 2, 2, equal, force, chain, 2},
        {MESH_DOMAIN_Z, 3, 2, 1, layers, force, chain, 2},
        {MESH_DOMAIN_Z, 3, 2, 2, layers, force, misplaced, 2},
        {MESH_DOMAIN_Z, 3, 2, 2, layers, force, wrong_variable, 2},
        {MESH_DOMAIN_INTERVAL, 3, 2, 2, layers, force, chain, 2},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        sim_bad_import(ctx, "system.nilpotent_family@1", bad + i, sizeof input, family, MESH_INVALID);
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    MeshValue *response = one_operand(ctx, "S29.layered.solve.v1", &solve, family, NULL);
    const uint64_t point[] = {0, 2}, p[] = {1, 1}, zero_denominator[] = {2, 0}, not_probability[] = {2, 3};
    const MeshAttr invalid[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {p, 2}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {zero_denominator, 2}},
    };
    const MeshAttr invalid_indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshRequest evaluate = {"function.evaluate", &invalid_indices, 1};
    const MeshRequest expectation = {"distribution.expectation", invalid, 2};
    const MeshValue *args[] = {response};
    sim_rejected(ctx, "S29.layered.evaluate.v1", &evaluate, args, 1, NULL, response, MESH_INVALID);
    sim_rejected(ctx, "S29.layered.expectation.v1", &expectation, args, 1, NULL, response, MESH_INVALID);
    MeshAttr wrong_p[] = {invalid[0], invalid[1]};
    wrong_p[0].as.u64_list.data = not_probability;
    wrong_p[1].as.u64_list.data = p;
    const MeshRequest impossible = {"distribution.expectation", wrong_p, 2};
    sim_rejected(ctx, "S29.layered.expectation.v1", &impossible, args, 1, NULL, response, MESH_INVALID);
    MeshContext *other = NULL;
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    MeshValue *foreign = sim_import(other, "system.nilpotent_family@1", &input, sizeof input);
    const MeshValue *foreign_args[] = {foreign};
    sim_rejected(ctx, "S29.layered.solve.v1", &solve, foreign_args, 1, NULL, family, MESH_INVALID);
    mesh_value_release(foreign);
    assert(mesh_context_destroy(other) == MESH_OK);
    mesh_value_release(response);
    mesh_value_release(family);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    enum { limit = 16 };
    MeshNilpotentEdgeInput outgoing[limit];
    uint64_t ones[limit];
    for (size_t i = 0; i < limit; ++i) {
        outgoing[i] = (MeshNilpotentEdgeInput){0, 1, i, unit};
        ones[i] = 1;
    }
    for (size_t count = 1; count <= limit; count *= 2) {
        const MeshNilpotentFamilyInput model = {MESH_DOMAIN_Z, 2, count, 1, layers, force, outgoing, count};
        const size_t admitted = 2 * (count + 1);
        for (size_t cap = admitted - 1; cap <= admitted; ++cap) {
            MeshConfig config = mesh_config_default();
            config.budget.max_terms = cap;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            family = sim_import(ctx, "system.nilpotent_family@1", &model, sizeof model);
            const MeshValue *inputs[] = {family};
            if (cap < admitted) {
                sim_rejected(ctx, "S29.layered.solve.v1", &solve, inputs, 1, NULL, family, MESH_BUDGET);
            } else {
                response = one_operand(ctx, "S29.layered.solve.v1", &solve, family, NULL);
                MeshValueInfo info;
                assert(mesh_value_describe(response, &info) == MESH_OK && info.terms_upper == count + 2);
                const MeshAttr full = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ones, count}};
                const MeshRequest query = {"function.evaluate", &full, 1};
                MeshValue *result = one_operand(ctx, "S29.layered.evaluate.v1", &query, response, NULL);
                exact_fraction(ctx, vector_item(ctx, result, 0, NULL), (int64_t)count + 1, 1);
                mesh_value_release(result);
                mesh_value_release(response);
            }
            mesh_value_release(family);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

typedef struct { size_t calls, fail_at, live; } SimulationFault;

static void *simulation_alloc(void *state, size_t bytes)
{
    SimulationFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *ptr = malloc(bytes);
    assert(ptr != NULL);
    ++fault->live;
    return ptr;
}

static void *simulation_realloc(void *state, void *ptr, size_t bytes)
{
    if (!ptr)
        return simulation_alloc(state, bytes);
    SimulationFault *fault = state;
    if (++fault->calls == fault->fail_at)
        return NULL;
    void *updated = realloc(ptr, bytes);
    assert(updated != NULL);
    return updated;
}

static void simulation_free(void *state, void *ptr)
{
    SimulationFault *fault = state;
    assert(ptr != NULL && fault->live > 0);
    --fault->live;
    free(ptr);
}

static size_t sweep_simulation_import(MeshContext *ctx, SimulationFault *fault, const char *format,
                                     const void *input, size_t bytes, MeshValue *sentinel)
{
    const size_t before = fault->calls, live = fault->live;
    MeshValue *baseline = sim_import(ctx, format, input, bytes);
    const size_t count = fault->calls - before;
    mesh_value_release(baseline);
    assert(count > 0 && live == fault->live);
    for (size_t index = 1; index <= count; ++index) {
        fault->fail_at = fault->calls + index;
        const size_t work = mesh_context_usage(ctx).charged_work;
        sim_bad_import(ctx, format, input, bytes, sentinel, MESH_NOMEM);
        assert(fault->live == live && fault->calls >= fault->fail_at && mesh_context_usage(ctx).charged_work > work);
        fault->fail_at = 0;
    }
    return count;
}

typedef struct {
    const char *implementation;
    MeshRequest request;
    MeshValue *first, *second;
} SimulationCase;

static size_t sweep_simulation_call(MeshContext *ctx, SimulationFault *fault, const SimulationCase *test,
                                   const MeshPolicy *policy)
{
    const MeshValue *args[] = {test->first, test->second};
    const size_t operands = test->second ? 2 : 1, before = fault->calls, live = fault->live;
    MeshValue *baseline = sim_call(ctx, test->implementation, &test->request, args, operands, policy);
    const size_t count = fault->calls - before;
    mesh_value_release(baseline);
    assert(count > 0 && live == fault->live);
    for (size_t index = 1; index <= count; ++index) {
        fault->fail_at = fault->calls + index;
        const size_t work = mesh_context_usage(ctx).charged_work;
        sim_rejected(ctx, test->implementation, &test->request, args, operands, policy, test->first, MESH_NOMEM);
        assert(fault->live == live && fault->calls >= fault->fail_at && mesh_context_usage(ctx).charged_work > work);
        fault->fail_at = 0;
    }
    return count;
}

static void simulation_allocation_faults(void)
{
    const uint32_t one = 1, two = 2, large[] = {7, 9, 1};
    const MeshNumberInput exact_unit = {.numerator = {1, 1, &one}}, exact_base = {.numerator = {1, 1, &two}},
                          exact_half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
                          wide = {.numerator = {1, 3, large}, .denominator = {1, 1, &two}},
                          enclosed_unit = {.interval = {1, 1}}, enclosed_base = {.interval = {2, 2}};
    const uint64_t axes[] = {0, 1}, bit = 1, numerator = 1, denominator = 2;
    const MeshNumberInput force[] = {exact_unit, exact_unit};
    const MeshNilpotentEdgeInput edge = {0, 1, 0, exact_half};
    const MeshNilpotentFamilyInput layered = {MESH_DOMAIN_Q, 2, 1, 1, axes, force, &edge, 1};
    const MeshRequest solve = {.operation_id = "system.solve_family"};
    const MeshRequest observe = {.operation_id = "system.observe"};
    const MeshAttr configuration = {.key = "configuration", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
    const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
    const MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64};
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "max_with_witness"};
    const MeshAttr probabilities[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&numerator, 1}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&denominator, 1}},
    };
    MeshPolicy interval = mesh_policy_default();
    interval.precision = MESH_PRECISION_ENCLOSED;
    enum { rank_routes = 7, all_routes = 10 };
    size_t imports = 0, calls = 0;
    for (size_t mode_index = 0; mode_index < 2; ++mode_index) {
        const MeshDomain domain = mode_index ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
        const MeshPolicy *policy = mode_index ? &interval : NULL;
        const MeshNumberInput *unit = mode_index ? &enclosed_unit : &exact_unit,
                              *base = mode_index ? &enclosed_base : &exact_base;
        const MeshRankOneFamilyInput exact = {domain, 1, 1, base, unit, unit, unit, *unit};
        const MeshNumericVectorInput vector_input = {domain, 1, NULL, unit};
        for (size_t i = 0; i < (mode_index ? rank_routes : all_routes); ++i) {
            SimulationFault fault = {0};
            MeshConfig config = mesh_config_default();
            config.budget.work_units = SIZE_MAX;
            config.allocator = (MeshAllocator){&fault, simulation_alloc, simulation_realloc, simulation_free};
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *family = sim_import(ctx, "system.rank1_family@1", &exact, sizeof exact);
            MeshValue *response = one_operand(ctx, "S27.solve.v1", &solve, family, policy);
            MeshValue *vector = sim_import(ctx, "vector.number@1", &vector_input, sizeof vector_input);
            const MeshValue *observe_inputs[] = {response, vector};
            MeshValue *observation = sim_call(ctx, "S27.observe.v1", &observe, observe_inputs, 2, policy);
            MeshValue *layer_family = NULL, *layer_response = NULL;
            if (i >= rank_routes) {
                layer_family = sim_import(ctx, "system.nilpotent_family@1", &layered, sizeof layered);
                layer_response = one_operand(ctx, "S29.layered.solve.v1", &solve, layer_family, NULL);
            }
            const SimulationCase cases[] = {
                {"S27.solve.v1", solve, family, NULL},
                {"S27.response.evaluate.v1", {"function.evaluate", &configuration, 1}, response, NULL},
                {"S27.observation.evaluate.v1", {"function.evaluate", &configuration, 1}, observation, NULL},
                {"S27.observe.v1", observe, response, vector},
                {"S27.energy.v1", {.operation_id = "system.energy"}, response, vector},
                {"S27.extrema.v1", {"function.extrema", &mode, 1}, observation, NULL},
                {"S27.sensitivity.v1", {"calculus.sensitivity", &axis, 1}, response, NULL},
                {"S29.layered.solve.v1", solve, layer_family, NULL},
                {"S29.layered.evaluate.v1", {"function.evaluate", &point, 1}, layer_response, NULL},
                {"S29.layered.expectation.v1", {"distribution.expectation", probabilities, 2}, layer_response, NULL},
            };
            _Static_assert(sizeof cases / sizeof cases[0] == all_routes, "all compiled simulation registrations");
            if (!i) {
                MeshRankOneFamilyInput source = exact;
                if (!mode_index)
                    source.forcing = &wide;
                imports += sweep_simulation_import(ctx, &fault, "system.rank1_family@1", &source, sizeof source, family);
            } else if (i == rank_routes) {
                imports += sweep_simulation_import(ctx, &fault, "system.nilpotent_family@1", &layered, sizeof layered,
                                                   layer_family);
            }
            calls += sweep_simulation_call(ctx, &fault, &cases[i], policy);
            mesh_value_release(layer_response);
            mesh_value_release(layer_family);
            mesh_value_release(observation);
            mesh_value_release(vector);
            mesh_value_release(response);
            mesh_value_release(family);
            assert(mesh_context_destroy(ctx) == MESH_OK && !fault.live);
        }
    }
    printf("S27 and S29 allocation faults passed (%zu import and %zu route allocations).\n", imports, calls);
}

int main(void)
{
    dense_rank_one_oracle();
    enclosed_dense_rank_one();
    interval_extrema_guards();
    rank_one_boundary_guards();
    dense_layered_oracle(MESH_DOMAIN_Q);
    dense_layered_oracle(MESH_DOMAIN_Z);
    layered_guards_and_fill();
    simulation_allocation_faults();
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX / 4;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    check_rank_one(ctx);
    check_psd_energy(ctx);
    check_enclosed_rank_one(ctx);
    check_interaction(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g3 simulation: ok");
}
