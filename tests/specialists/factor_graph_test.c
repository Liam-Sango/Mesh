#include <mesh/mesh.h>
#include <mesh/formats/structured_discrete.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static MeshValue *call(MeshContext *c, MeshValue *v, const char *op,
                       MeshAttr *a, size_t n)
{
    MeshRequest r = {op, a, n};
    const MeshValue *in[] = {v};
    MeshValue *o = NULL;
    assert(mesh_call(c, &r, in, 1, NULL, &o) == MESH_OK);
    return o;
}
static void text(MeshContext *c, MeshValue *v, const char *want)
{
    MeshBlob b = {0};
    assert(mesh_value_export(c, v, "text/canonical", NULL, 0, &b) == MESH_OK);
    assert(!strcmp(b.data, want));
    mesh_blob_release(c, &b);
    mesh_value_release(v);
}
static void check_f05(MeshContext *c, MeshValue *f, MeshValue *h)
{
    MeshGraph *g = NULL;
    MeshNodeId inputs[2], normalized, result;
    MeshPlan *plan = NULL;
    MeshBlob explain = {0};
    assert(mesh_graph_create(c, &g) == MESH_OK);
    assert(mesh_graph_input(g, 0, &inputs[0]) == MESH_OK);
    assert(mesh_graph_input(g, 1, &inputs[1]) == MESH_OK);
    MeshRequest nr = {"distribution.normalize", NULL, 0},
                er = {"distribution.expectation", NULL, 0};
    assert(mesh_graph_add(g, &nr, &inputs[0], 1, &normalized) == MESH_OK);
    MeshNodeId args[] = {normalized, inputs[1]};
    assert(mesh_graph_add(g, &er, args, 2, &result) == MESH_OK);
    assert(mesh_graph_set_outputs(g, &result, 1) == MESH_OK);
    const MeshValue *in[] = {f, h};
    for (int disabled = 0; disabled < 2; disabled++) {
        MeshPolicy policy = mesh_policy_default();
        policy.disable_fusion = disabled != 0;
        MeshValue *value = NULL;
        assert(mesh_plan_compile(c, g, in, 2, &policy, &plan) == MESH_OK);
        assert(mesh_plan_explain(c, plan, &explain) == MESH_OK);
        assert((strstr(explain.data, "fusion=F05") != NULL) == !disabled);
        assert(mesh_plan_run(c, plan, in, 2, &value, 1) == MESH_OK);
        text(c, value, "5/7");
        mesh_blob_release(c, &explain);
        mesh_plan_release(plan);
    }
    mesh_graph_release(g);
}

static void check_packed_factor_graph(void)
{
    const uint64_t axis = 17, point = 1;
    const size_t arity = 2, order = 0;
    const uint32_t two = 2, three = 3;
    const MeshNumberInput weights[] = {{.numerator = {1, 1, &two}}, {.numerator = {1, 1, &three}}};
    const MeshFactorInput factor = {1, 2, weights};
    const MeshFactorGraphInput input = {MESH_DOMAIN_Q, 1, 1, 1, &axis, &arity, &order, &factor};
    MeshAttr where = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&point, 1}};
    const MeshConfig config = mesh_config_default();
    MeshContext *ctx = NULL;
    MeshValue *graph = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const size_t baseline = mesh_context_usage(ctx).live_bytes;

    /* One elimination index requires padding before the factor on strict ILP32. */
    assert(mesh_value_import(ctx, "factor.graph@1", &input, sizeof input, &graph) == MESH_OK);
    text(ctx, call(ctx, graph, "function.evaluate", &where, 1), "3");
    MeshValue *normalized = call(ctx, graph, "distribution.normalize", NULL, 0);
    text(ctx, call(ctx, normalized, "function.evaluate", &where, 1), "3/5");
    mesh_value_release(normalized);

    /* The marginal has one scalar factor and empty axis and order regions. */
    MeshValue *marginal = call(ctx, graph, "function.marginal", NULL, 0);
    where.as.u64_list.data = NULL;
    where.as.u64_list.length = 0;
    text(ctx, call(ctx, marginal, "function.evaluate", &where, 1), "5");
    mesh_value_release(marginal);
    mesh_value_release(graph);

    /* A graph with no factor or entry region still eliminates its lone axis. */
    const MeshFactorGraphInput empty = {MESH_DOMAIN_Q, 1, 0, 1, &axis, &arity, &order, NULL};
    assert(mesh_value_import(ctx, "factor.graph@1", &empty, sizeof empty, &graph) == MESH_OK);
    text(ctx, call(ctx, graph, "function.sum", NULL, 0), "2");
    mesh_value_release(graph);
    assert(mesh_context_usage(ctx).live_bytes == baseline);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_elimination_fill_limit(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_terms = 32;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint64_t ids[] = {10, 20, 30, 40, 50, 60};
    const size_t arities[] = {2, 2, 2, 2, 2, 2};
    const size_t center_first[] = {0, 1, 2, 3, 4, 5};
    const size_t leaves_first[] = {1, 2, 3, 4, 5, 0};
    const uint32_t one = 1;
    const MeshNumberInput entries[4] = {
        [0] = {.numerator = {1, 1, &one}}, [3] = {.numerator = {1, 1, &one}},
    };
    const MeshFactorInput factors[] = {{3, 4, entries}, {5, 4, entries}, {9, 4, entries},
                                       {17, 4, entries}, {33, 4, entries}};
    MeshFactorGraphInput star = {MESH_DOMAIN_BOOL, 6, 5, 6, ids, arities, center_first, factors};
    MeshValue *value = NULL;
    const MeshAccounting before = mesh_context_usage(ctx);
    /* Eliminating the center first joins all six axes into one 64-entry table. */
    assert(mesh_value_import(ctx, "factor.graph@1", &star, sizeof star, &value) == MESH_BUDGET);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(!value && after.live_bytes == before.live_bytes && after.charged_work > before.charged_work);
    /* Each leaf only touches the center. Either common bit is a valid assignment. */
    star.elimination_order = leaves_first;
    assert(mesh_value_import(ctx, "factor.graph@1", &star, sizeof star, &value) == MESH_OK);
    text(ctx, call(ctx, value, "function.sum", NULL, 0), "1");
    MeshValue *witness = call(ctx, value, "constraints.witness", NULL, 0);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == 6 * sizeof(uint64_t));
    const uint64_t *bits = blob.data;
    assert(bits[0] <= 1);
    for (size_t i = 1; i < 6; ++i) assert(bits[i] == bits[0]);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(witness);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_probability_budget(void)
{
    const uint64_t axis[] = {9};
    const size_t shape[] = {2}, order[] = {0};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput weights[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}},
    };
    const MeshNumberInput observable[2] = {[0] = {.numerator = {1, 1, &one}}};
    const MeshFactorInput weight_factor = {1, 2, weights}, observable_factor = {1, 2, observable};
    const MeshFactorGraphInput weight_schema = {MESH_DOMAIN_Q, 1, 1, 1, axis, shape, order, &weight_factor};
    const MeshFactorGraphInput observable_schema = {MESH_DOMAIN_Q, 1, 1, 0, axis, shape, NULL, &observable_factor};
    const MeshRequest request = {.operation_id = "distribution.expectation"};
    for (size_t cap = 11; cap <= 12; ++cap) {
        MeshConfig config = mesh_config_default();
        config.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *w = NULL, *o = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "factor.graph@1", &weight_schema, sizeof weight_schema, &w) == MESH_OK);
        assert(mesh_value_import(ctx, "factor.graph@1/observable-input", &observable_schema,
                                 sizeof observable_schema, &o) == MESH_OK);
        const MeshValue *inputs[] = {w, o};
        MeshValue *answer = NULL;
        const MeshApiStatus status = mesh_call_specialist(ctx, "S33.factor_graph.expectation.v1", &request, inputs, 2, NULL, &answer);
        if (cap == 11) {
            assert(status == MESH_BUDGET && !answer);
        } else {
            assert(status == MESH_OK);
            text(ctx, answer, "3/5"); /* (1/2) / (1/2 + 1/3) */
        }
        mesh_value_release(o);
        mesh_value_release(w);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("registration_oracle S33.factor_graph.expectation.v1 inputs=4,4 domain=4 case=coefficient-cap-expectation checks=1\n");
}

static void check_import_failure_preserves_value(void)
{
    const uint64_t axis[] = {7};
    const size_t arity[] = {2}, order[] = {0};
    const uint32_t one = 1, wide[] = {1, 0, 1};
    MeshNumberInput coefficients[] = {
        {.numerator = {1, 3, wide}},
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &one}},
    };
    const MeshFactorInput factor = {1, 2, coefficients};
    const MeshFactorGraphInput input = {MESH_DOMAIN_Q, 1, 1, 1, axis, arity, order, &factor};
    MeshContext *ctx = NULL;
    MeshValue *retained = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "factor.graph@1", &input, sizeof input, &retained) == MESH_OK);
    /* The bad second entry fails after the new graph has allocated limbs
       for the first entry. The caller's old graph remains valid. */
    coefficients[1].denominator.sign = -1;
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result = retained;
    assert(mesh_value_import(ctx, "factor.graph@1", &input, sizeof input, &result) == MESH_INVALID);
    assert(result == retained);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.charged_work > before.charged_work);
    text(ctx, call(ctx, retained, "function.sum", NULL, 0), "18446744073709551618");
    mesh_value_release(retained);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus factor_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                 const MeshValue *const *in, size_t count, const MeshPolicy *policy, MeshValue **out)
{
    return pin ? mesh_call_specialist(ctx, pin, request, in, count, policy, out)
               : mesh_call(ctx, request, in, count, policy, out);
}

static MeshNumberInput fraction(int numerator, uint32_t *magnitude, const uint32_t *denominator)
{
    *magnitude = (uint32_t)(numerator < 0 ? -numerator : numerator);
    return (MeshNumberInput){.numerator = {numerator < 0 ? -1 : numerator > 0, numerator ? 1u : 0u,
                                           numerator ? magnitude : NULL},
                             .denominator = {1, 1, denominator}};
}

static void rational(MeshContext *ctx, MeshValue *result, int64_t numerator, int64_t denominator)
{
    int64_t a = denominator, b = numerator < 0 ? -numerator : numerator;
    while (b) {
        const int64_t rem = a % b;
        a = b;
        b = rem;
    }
    numerator /= a;
    denominator /= a;
    char expected[64];
    if (denominator == 1) snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, numerator, denominator);
    text(ctx, result, expected);
}

enum { PROBABILITY_AXES = 4, PROBABILITY_ROWS = 24, PROBABILITY_CORNERS = 4 };
static const uint64_t probability_ids[] = {16, UINT64_MAX, 2, 67};
static const size_t probability_shape[] = {2, 3, 2, 2};
static const int probability_left[] = {1, 0, 2, 5, 3, 2}, probability_right[] = {2, 1, 7, 3, 2, 4};
static const int probability_observable[] = {-2, 3};

typedef struct {
    uint32_t magnitudes[15];
    MeshNumberInput entries[15];
    MeshFactorInput factors[3];
    MeshFactorInput observable;
} ProbabilityStorage;

static void probability_storage(ProbabilityStorage *storage, MeshDomain domain)
{
    static const uint32_t one = 1, two = 2, four = 4;
    for (size_t i = 0; i < 6; ++i) {
        if (domain == MESH_DOMAIN_Q) {
            storage->entries[i] = fraction(probability_left[i], &storage->magnitudes[i], &two);
            storage->entries[6 + i] = fraction(probability_right[i], &storage->magnitudes[6 + i], &four);
        } else {
            const double left = probability_left[i] / 2.0, right = probability_right[i] / 4.0;
            storage->entries[i] = (MeshNumberInput){.interval = {left, left}};
            storage->entries[6 + i] = (MeshNumberInput){.interval = {right, right}};
        }
    }
    if (domain == MESH_DOMAIN_Q) {
        storage->entries[12] = fraction(3, &storage->magnitudes[12], &two);
        for (size_t i = 0; i < 2; ++i)
            storage->entries[13 + i] = fraction(probability_observable[i], &storage->magnitudes[13 + i], &one);
    } else {
        storage->entries[2].interval.upper += 0.5;
        storage->entries[7].interval.lower -= 0.25;
        storage->entries[12] = (MeshNumberInput){.interval = {1.5, 1.5}};
        for (size_t i = 0; i < 2; ++i)
            storage->entries[13 + i] = (MeshNumberInput){.interval = {probability_observable[i], probability_observable[i]}};
    }
    storage->factors[0] = (MeshFactorInput){3, 6, storage->entries};
    storage->factors[1] = (MeshFactorInput){6, 6, storage->entries + 6};
    storage->factors[2] = (MeshFactorInput){0, 1, storage->entries + 12};
    storage->observable = (MeshFactorInput){1, 2, storage->entries + 13};
}

static void probability_point(size_t i, uint64_t point[PROBABILITY_AXES])
{
    point[0] = i / 12;
    point[1] = (i / 4) % 3;
    point[2] = (i / 2) % 2;
    point[3] = i % 2;
}

typedef struct {
    int64_t points[PROBABILITY_ROWS], marginal[4], total, weighted;
} ProbabilityOracle;

static void probability_oracle(size_t corner, ProbabilityOracle *out)
{
    *out = (ProbabilityOracle){0};
    for (size_t i = 0; i < PROBABILITY_ROWS; ++i) {
        uint64_t p[PROBABILITY_AXES];
        probability_point(i, p);
        const size_t l = p[0] * 3 + p[1], r = p[1] * 2 + p[2];
        const int left = probability_left[l] + (l == 2 && (corner & 1));
        const int right = probability_right[r] - (r == 1 && (corner & 2));
        const int64_t weight = INT64_C(3) * left * right; /* All products have denominator 16. */
        out->points[i] = weight;
        out->marginal[2 * p[0] + p[3]] += weight;
        out->total += weight;
        out->weighted += weight * probability_observable[p[0]];
    }
}

static void check_factor_axis(MeshValue *value, size_t i, uint64_t id, uint64_t arity)
{
    MeshAxisGroup axis;
    assert(mesh_value_axis_group(value, "domain", i, &axis) == MESH_OK);
    assert(axis.id_base == id && axis.count == 1 && axis.arity == arity);
}

static void check_interval_coefficient_cap(void)
{
    ProbabilityStorage storage;
    probability_storage(&storage, MESH_DOMAIN_INTERVAL);
    const MeshFactorGraphInput schema = {MESH_DOMAIN_INTERVAL, PROBABILITY_AXES, 3, 0, probability_ids,
                                        probability_shape, NULL, storage.factors};
    for (size_t cap = 63; cap <= 64; ++cap) {
        MeshConfig cfg = mesh_config_default();
        cfg.budget.max_coefficient_bits = cap;
        MeshContext *ctx = NULL;
        MeshValue *value = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        const MeshApiStatus status = mesh_value_import(ctx, "factor.graph@1", &schema, sizeof schema, &value);
        if (cap == 63) {
            assert(status == MESH_BUDGET && value == NULL);
        } else {
            MeshValueInfo info;
            assert(status == MESH_OK);
            assert(mesh_value_describe(value, &info) == MESH_OK && info.coefficient_bits_upper == 64);
            mesh_value_release(value);
        }
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_probability_number(MeshContext *ctx, MeshDomain domain, MeshValue *value,
                                     const int64_t numerator[PROBABILITY_CORNERS],
                                     const int64_t denominator[PROBABILITY_CORNERS])
{
    if (domain == MESH_DOMAIN_Q) {
        rational(ctx, value, numerator[0], denominator[0]);
    } else {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, value, &actual) == MESH_OK);
        assert(isfinite(actual.lower) && isfinite(actual.upper));
        for (size_t i = 0; i < PROBABILITY_CORNERS; ++i) {
            /* These oracle integers fit binary64 exactly. FMA tests the sign
             * of each cross-product residual without rounding the fraction. */
            assert(denominator[i] > 0);
            assert(fma(actual.lower, (double)denominator[i], -(double)numerator[i]) <= 0);
            assert(fma(actual.upper, (double)denominator[i], -(double)numerator[i]) >= 0);
        }
        mesh_value_release(value);
    }
}

static void check_probability_oracles(MeshDomain domain)
{
    const size_t all_orders[][PROBABILITY_AXES] = {{1, 2, 0, 3}, {3, 0, 2, 1}};
    const size_t partial_orders[][2] = {{1, 2}, {2, 1}};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    ProbabilityStorage storage;
    probability_storage(&storage, domain);
    ProbabilityOracle oracle[PROBABILITY_CORNERS];
    int64_t mass[PROBABILITY_CORNERS], weights[PROBABILITY_CORNERS], sixteens[PROBABILITY_CORNERS];
    for (size_t i = 0; i < PROBABILITY_CORNERS; ++i) {
        probability_oracle(i, &oracle[i]);
        mass[i] = oracle[i].total;
        weights[i] = oracle[i].weighted;
        sixteens[i] = 16;
    }
    const MeshFactorGraphInput observable_schema = {domain, PROBABILITY_AXES, 1, 0, probability_ids,
                                                   probability_shape, NULL, &storage.observable};
    MeshValue *observable = NULL;
    assert(mesh_value_import(ctx, "factor.graph@1/observable-input", &observable_schema,
                             sizeof observable_schema, &observable) == MESH_OK);
    const MeshRequest normalize = {.operation_id = "distribution.normalize"}, sum = {.operation_id = "function.sum"},
                      marginalize = {.operation_id = "function.marginal"},
                      expectation = {.operation_id = "distribution.expectation"},
                      unit_expectation = {.operation_id = "distribution.expectation_unit_mass"};
    for (size_t mode = 0; mode < 2; ++mode) {
        const char *sum_pin = mode ? NULL : "S33.factor_graph.sum.v1";
        const char *normalize_pin = mode ? NULL : "S33.factor_graph.normalize.v1";
        const char *expectation_pin = mode ? NULL : "S33.factor_graph.expectation.v1";
        const char *unit_pin = mode ? NULL : "S33.factor_graph.expectation_unit_mass.v1";
        const char *marginal_pin = mode ? NULL : "S33.factor_graph.marginal.v1";
        const MeshFactorGraphInput full_schema = {domain, PROBABILITY_AXES, 3, PROBABILITY_AXES, probability_ids,
                                                  probability_shape, all_orders[mode], storage.factors};
        const MeshFactorGraphInput partial_schema = {domain, PROBABILITY_AXES, 3, 2, probability_ids, probability_shape,
                                                     partial_orders[mode], storage.factors};
        MeshValue *full = NULL, *partial = NULL, *marginal = NULL, *normalized = NULL, *result = NULL;
        assert(mesh_value_import(ctx, "factor.graph@1", &full_schema, sizeof full_schema, &full) == MESH_OK);
        assert(mesh_value_import(ctx, "factor.graph@1", &partial_schema, sizeof partial_schema, &partial) == MESH_OK);
        const MeshValue *in[] = {full, observable}, *part[] = {partial};
        assert(factor_call(ctx, sum_pin, &sum, in, 1, &policy, &result) == MESH_OK);
        check_probability_number(ctx, domain, result, mass, sixteens);
        assert(factor_call(ctx, normalize_pin, &normalize, in, 1, &policy, &normalized) == MESH_OK);
        assert(factor_call(ctx, expectation_pin, &expectation, in, 2, &policy, &result) == MESH_OK);
        check_probability_number(ctx, domain, result, weights, mass);
        assert(factor_call(ctx, marginal_pin, &marginalize, part, 1, &policy, &marginal) == MESH_OK);
        const MeshValue *certified[] = {normalized, observable};
        assert(factor_call(ctx, unit_pin, &unit_expectation, certified, 2, &policy, &result) == MESH_OK);
        check_probability_number(ctx, domain, result, weights, mass);
        const MeshValue *prob[] = {normalized}, *marg[] = {marginal};
        uint64_t point[PROBABILITY_AXES];
        MeshAttr where = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PROBABILITY_AXES}};
        const MeshRequest evaluate = {"function.evaluate", &where, 1};
        const char *evaluate_pin = mode ? NULL : "S33.factor_graph.evaluate.v1";
        const int64_t one[] = {1, 1, 1, 1};
        assert(factor_call(ctx, sum_pin, &sum, prob, 1, &policy, &result) == MESH_OK);
        check_probability_number(ctx, domain, result, one, one);
        for (size_t i = 0; i < PROBABILITY_ROWS; ++i) {
            probability_point(i, point);
            int64_t numerator[PROBABILITY_CORNERS];
            for (size_t j = 0; j < PROBABILITY_CORNERS; ++j) numerator[j] = oracle[j].points[i];
            assert(factor_call(ctx, evaluate_pin, &evaluate, prob, 1, &policy, &result) == MESH_OK);
            check_probability_number(ctx, domain, result, numerator, mass);
        }
        for (size_t i = 0; i < PROBABILITY_AXES; ++i) {
            check_factor_axis(full, i, probability_ids[i], probability_shape[i]);
            check_factor_axis(normalized, i, probability_ids[i], probability_shape[i]);
        }
        check_factor_axis(marginal, 0, probability_ids[0], probability_shape[0]);
        check_factor_axis(marginal, 1, probability_ids[3], probability_shape[3]);
        where.as.u64_list.length = 2;
        for (size_t i = 0; i < 4; ++i) {
            point[0] = i / 2;
            point[1] = i % 2;
            int64_t numerator[PROBABILITY_CORNERS];
            for (size_t j = 0; j < PROBABILITY_CORNERS; ++j) numerator[j] = oracle[j].marginal[i];
            assert(factor_call(ctx, evaluate_pin, &evaluate, marg, 1, &policy, &result) == MESH_OK);
            check_probability_number(ctx, domain, result, numerator, sixteens);
        }
        mesh_value_release(marginal);
        mesh_value_release(normalized);
        mesh_value_release(partial);
        mesh_value_release(full);
    }
    mesh_value_release(observable);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    const int d = domain;
    printf("registration_oracle S33.factor_graph.sum.v1 inputs=%d domain=%d case=corner-total-and-unit-mass checks=2\n", d, d);
    printf("registration_oracle S33.factor_graph.normalize.v1 inputs=%d domain=%d case=corner-normalized-weights checks=%d\n",
           d, d, PROBABILITY_ROWS + 1);
    printf("registration_oracle S33.factor_graph.expectation.v1 inputs=%d,%d domain=%d case=corner-signed-expectation checks=1\n", d, d, d);
    printf("registration_oracle S33.factor_graph.expectation_unit_mass.v1 inputs=%d,%d domain=%d case=corner-certified-expectation checks=1\n",
           d, d, d);
    printf("registration_oracle S33.factor_graph.marginal.v1 inputs=%d domain=%d case=corner-marginal-weights checks=4\n", d, d);
    printf("registration_oracle S33.factor_graph.evaluate.v1 inputs=%d domain=%d case=corner-point-evaluation checks=%d\n",
           d, d, PROBABILITY_ROWS + 4);
}

typedef struct { size_t calls, fail_at, live; } FactorAllocator;

static void *factor_alloc(void *user, size_t bytes)
{
    FactorAllocator *a = user;
    if (++a->calls == a->fail_at) return NULL;
    void *p = malloc(bytes);
    if (p) ++a->live;
    return p;
}

static void factor_free(void *user, void *p)
{
    FactorAllocator *a = user;
    if (p) {
        assert(a->live);
        --a->live;
        free(p);
    }
}

static void *factor_realloc(void *user, void *p, size_t bytes)
{
    FactorAllocator *a = user;
    if (!p) return factor_alloc(user, bytes);
    if (++a->calls == a->fail_at) return NULL;
    if (bytes) return realloc(p, bytes);
    factor_free(user, p);
    return NULL;
}

static size_t factor_faults(MeshContext *ctx, FactorAllocator *allocator, const char *pin, const MeshRequest *request,
                             const MeshValue *const *inputs, size_t count, const MeshPolicy *policy)
{
    const size_t start = allocator->calls;
    MeshValue *value = NULL;
    assert(factor_call(ctx, pin, request, inputs, count, policy, &value) == MESH_OK);
    const size_t allocations = allocator->calls - start;
    assert(allocations);
    mesh_value_release(value);
    for (size_t fault = 1; fault <= allocations; ++fault) {
        const MeshAccounting before = mesh_context_usage(ctx);
        const size_t live = allocator->live;
        allocator->fail_at = allocator->calls + fault;
        value = (MeshValue *)inputs[0];
        const MeshApiStatus status = factor_call(ctx, pin, request, inputs, count, policy, &value);
        allocator->fail_at = 0;
        if (status != MESH_NOMEM)
            fprintf(stderr, "%s at failure %zu/%zu: %s (%s)\n", request->operation_id, fault, allocations,
                    mesh_status_string(status), mesh_context_diagnostic(ctx).message);
        assert(status == MESH_NOMEM && value == inputs[0] && allocator->live == live);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes &&
               after.charged_work >= before.charged_work);
    }
    return allocations;
}

enum { INFEASIBLE = 1000 };
static const int bool_left[] = {1, 0, 0, 0, 1, 1}, bool_right[] = {0, 1, 1, 1, 0, 0};
static const int min_left[] = {INFEASIBLE, -4, 2, 4, -1, 3}, min_right[] = {2, -3, -1, 0, 1, INFEASIBLE};

static int witness_cost(bool minimum, const uint64_t *p)
{
    const size_t l = p[0] * 3 + p[1], r = p[1] * 2 + p[2];
    if (!minimum) return bool_left[l] && bool_right[r] ? 0 : INFEASIBLE;
    return min_left[l] == INFEASIBLE || min_right[r] == INFEASIBLE ? INFEASIBLE : min_left[l] + min_right[r];
}

static size_t check_witness_oracle(MeshDomain domain)
{
    const bool minimum = domain == MESH_DOMAIN_MINPLUS;
    const size_t orders[][PROBABILITY_AXES] = {{1, 0, 2, 3}, {0, 3, 2, 1}};
    const uint32_t one = 1;
    uint32_t magnitude[13];
    MeshNumberInput entries[13];
    for (size_t i = 0; i < 6; ++i) {
        const int left = minimum ? min_left[i] : bool_left[i], right = minimum ? min_right[i] : bool_right[i];
        entries[i] = left == INFEASIBLE ? (MeshNumberInput){.positive_infinity = true} : fraction(left, &magnitude[i], &one);
        entries[6 + i] = right == INFEASIBLE ? (MeshNumberInput){.positive_infinity = true} :
                                                fraction(right, &magnitude[6 + i], &one);
        if (!minimum) {
            entries[i].denominator = (MeshIntegerInput){0};
            entries[6 + i].denominator = (MeshIntegerInput){0};
        }
    }
    entries[12] = minimum ? (MeshNumberInput){.positive_infinity = true} : (MeshNumberInput){0};
    const MeshFactorInput factors[] = {{3, 6, entries}, {6, 6, entries + 6}, {0, 1, entries + 12}};
    const MeshRequest witness = {.operation_id = "constraints.witness"}, sum = {.operation_id = "function.sum"};
    FactorAllocator allocator = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){&allocator, factor_alloc, factor_realloc, factor_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    size_t faults = 0;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshFactorGraphInput data = {domain, PROBABILITY_AXES, 2, PROBABILITY_AXES, probability_ids,
                                      probability_shape, orders[mode], factors};
        MeshValue *value = NULL, *result = NULL;
        assert(mesh_value_import(ctx, "factor.graph@1", &data, sizeof data, &value) == MESH_OK);
        const MeshValue *in[] = {value};
        const char *pin = mode ? NULL : "S33.factor_graph.witness.v1";
        int best = INFEASIBLE;
        size_t best_tie = SIZE_MAX;
        uint64_t expected[PROBABILITY_AXES];
        for (size_t i = 0; i < PROBABILITY_ROWS; ++i) {
            uint64_t p[PROBABILITY_AXES];
            probability_point(i, p);
            const int cost = witness_cost(minimum, p);
            size_t tie = 0;
            for (size_t k = PROBABILITY_AXES; k > 0; --k) {
                const size_t axis = orders[mode][k - 1];
                tie = tie * probability_shape[axis] + p[axis];
            }
            if (cost < best || (cost == best && tie < best_tie)) {
                best = cost;
                best_tie = tie;
                memcpy(expected, p, sizeof expected);
            }
        }
        assert(best < INFEASIBLE);
        assert(factor_call(ctx, pin, &witness, in, 1, NULL, &result) == MESH_OK);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof expected && !memcmp(blob.data, expected, sizeof expected));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(result);
        assert(factor_call(ctx, mode ? NULL : "S33.factor_graph.sum.v1", &sum, in, 1, NULL, &result) == MESH_OK);
        rational(ctx, result, minimum ? best : 1, 1);
        if (!mode) faults += factor_faults(ctx, &allocator, pin, &witness, in, 1, NULL);
        data.factor_count = 3;
        MeshValue *impossible = NULL;
        assert(mesh_value_import(ctx, "factor.graph@1", &data, sizeof data, &impossible) == MESH_OK);
        const MeshValue *bad[] = {impossible};
        result = value;
        assert(factor_call(ctx, pin, &witness, bad, 1, NULL, &result) == MESH_INVALID && result == value);
        mesh_value_release(impossible);
        mesh_value_release(value);
    }
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    const int d = domain;
    printf("registration_oracle S33.factor_graph.witness.v1 inputs=%d domain=1 case=enumerated-witness checks=%d\n",
           d, PROBABILITY_AXES);
    printf("registration_oracle S33.factor_graph.sum.v1 inputs=%d domain=%d case=enumerated-semiring-sum checks=1\n", d, d);
    return faults;
}

static size_t check_probability_failures(MeshDomain domain)
{
    const uint64_t id = 31;
    const size_t arity = 2, eliminate = 0;
    const uint32_t two = 2, three = 3;
    MeshNumberInput weights[] = {{.numerator = {1, 1, &two}, .denominator = {1, 1, &three}},
                                 {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}}};
    if (domain == MESH_DOMAIN_INTERVAL) {
        weights[0] = (MeshNumberInput){.interval = {0.25, 0.5}};
        weights[1] = (MeshNumberInput){.interval = {1.5, 2}};
    }
    const MeshFactorInput entry = {1, 2, weights};
    MeshFactorGraphInput data = {domain, 1, 1, 1, &id, &arity, &eliminate, &entry};
    FactorAllocator allocator = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.allocator = (MeshAllocator){&allocator, factor_alloc, factor_realloc, factor_free};
    MeshContext *ctx = NULL;
    MeshValue *full = NULL, *partial = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "factor.graph@1", &data, sizeof data, &full) == MESH_OK);
    data.elimination_count = 0;
    assert(mesh_value_import(ctx, "factor.graph@1/observable-input", &data, sizeof data, &partial) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest marginal = {.operation_id = "function.marginal"},
                      normalization = {.operation_id = "distribution.normalize"},
                      expectation = {.operation_id = "distribution.expectation"},
                      certified = {.operation_id = "distribution.expectation_unit_mass"};
    const MeshValue *in[] = {full, partial};
    size_t faults = factor_faults(ctx, &allocator, "S33.factor_graph.marginal.v1", &marginal, in, 1, &policy);
    faults += factor_faults(ctx, &allocator, "S33.factor_graph.normalize.v1", &normalization, in, 1, &policy);
    faults += factor_faults(ctx, &allocator, "S33.factor_graph.expectation.v1", &expectation, in, 2, &policy);
    MeshValue *normalized = NULL;
    assert(factor_call(ctx, "S33.factor_graph.normalize.v1", &normalization, in, 1, &policy, &normalized) == MESH_OK);
    const MeshValue *probability[] = {normalized, partial};
    faults += factor_faults(ctx, &allocator, "S33.factor_graph.expectation_unit_mass.v1", &certified,
                            probability, 2, &policy);
    mesh_value_release(normalized);
    mesh_value_release(partial);
    mesh_value_release(full);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return faults;
}

static MeshApiStatus probability_trial(const MeshConfig *cfg, size_t operation)
{
    ProbabilityStorage storage;
    probability_storage(&storage, MESH_DOMAIN_INTERVAL);
    const size_t order[] = {1, 2, 0, 3};
    const MeshFactorGraphInput full_data = {MESH_DOMAIN_INTERVAL, PROBABILITY_AXES, 3, operation ? 4u : 2u,
                                           probability_ids, probability_shape, order, storage.factors};
    const MeshFactorGraphInput obs_data = {MESH_DOMAIN_INTERVAL, PROBABILITY_AXES, 1, 0, probability_ids,
                                          probability_shape, NULL, &storage.observable};
    const MeshRequest requests[] = {{.operation_id = "function.marginal"}, {.operation_id = "distribution.normalize"},
                                    {.operation_id = "distribution.expectation"},
                                    {.operation_id = "distribution.expectation_unit_mass"}};
    MeshContext *ctx = NULL;
    MeshValue *graph = NULL, *obs = NULL, *normalized = NULL;
    MeshApiStatus status = mesh_context_create(cfg, &ctx);
    if (status != MESH_OK) return status;
    status = mesh_value_import(ctx, "factor.graph@1", &full_data, sizeof full_data, &graph);
    if (status == MESH_OK && operation >= 2)
        status = mesh_value_import(ctx, "factor.graph@1/observable-input", &obs_data, sizeof obs_data, &obs);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    if (status == MESH_OK && operation == 3) {
        const MeshValue *raw[] = {graph};
        status = mesh_call_specialist(ctx, "S33", &requests[1], raw, 1, &policy, &normalized);
    }
    if (status == MESH_OK) {
        const MeshValue *in[] = {normalized ? normalized : graph, obs};
        MeshValue *result = graph;
        const MeshAccounting before = mesh_context_usage(ctx);
        status = mesh_call_specialist(ctx, "S33", &requests[operation], in, operation >= 2 ? 2 : 1, &policy, &result);
        if (status == MESH_OK) {
            mesh_value_release(result);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == graph && after.live_bytes == before.live_bytes &&
                   after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(normalized);
    mesh_value_release(obs);
    mesh_value_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_probability_limits(void)
{
    for (size_t operation = 0; operation < 4; ++operation) {
        for (size_t live = 0; live < 2; ++live) {
            MeshConfig cfg = mesh_config_default();
            size_t *cap = live ? &cfg.budget.live_bytes : &cfg.budget.work_units;
            size_t low = 0, high = *cap;
            assert(probability_trial(&cfg, operation) == MESH_OK);
            while (high - low > 1) {
                *cap = low + (high - low) / 2;
                const MeshApiStatus status = probability_trial(&cfg, operation);
                assert(status == MESH_OK || status == MESH_BUDGET);
                if (status == MESH_OK) high = *cap;
                else low = *cap;
            }
            *cap = high;
            assert(probability_trial(&cfg, operation) == MESH_OK);
            *cap = low;
            assert(probability_trial(&cfg, operation) == MESH_BUDGET);
        }
    }
}

static void check_marginal_table_limit(void)
{
    const uint64_t ids[] = {50, 2, 3, 4, 5};
    const size_t arities[] = {2, 2, 2, 2, 2}, order[] = {0};
    const MeshFactorGraphInput data = {MESH_DOMAIN_NAT, 5, 0, 1, ids, arities, order, NULL};
    const MeshRequest marginalize = {.operation_id = "function.marginal"};
    for (size_t cap = 15; cap <= 16; ++cap) {
        MeshConfig cfg = mesh_config_default();
        cfg.budget.max_terms = cap;
        MeshContext *ctx = NULL;
        MeshValue *graph = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "factor.graph@1", &data, sizeof data, &graph) == MESH_OK);
        const MeshValue *in[] = {graph};
        MeshValue *result = graph;
        const MeshAccounting before = mesh_context_usage(ctx);
        const MeshApiStatus status = mesh_call_specialist(ctx, "S33.factor_graph.marginal.v1", &marginalize,
                                                         in, 1, NULL, &result);
        if (cap == 15) {
            assert(status == MESH_BUDGET && result == graph && mesh_context_usage(ctx).live_bytes == before.live_bytes);
        } else {
            assert(status == MESH_OK);
            const uint64_t point[] = {0, 0, 1, 1};
            MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 4}};
            text(ctx, call(ctx, result, "function.evaluate", &attr, 1), "2");
            mesh_value_release(result);
        }
        mesh_value_release(graph);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

static void check_factor_guards(void)
{
    ProbabilityStorage storage;
    probability_storage(&storage, MESH_DOMAIN_INTERVAL);
    const size_t order[] = {1, 2, 0, 3}, duplicate[] = {1, 2, 0, 1}, wrong_shape[] = {2, 3, 3, 2};
    const MeshFactorGraphInput data = {MESH_DOMAIN_INTERVAL, PROBABILITY_AXES, 3, PROBABILITY_AXES, probability_ids,
                                      probability_shape, order, storage.factors};
    MeshContext *ctx = NULL, *foreign = NULL;
    MeshValue *graph = NULL, *observable = NULL, *other = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    assert(mesh_value_import(ctx, "factor.graph@1", &data, sizeof data, &graph) == MESH_OK);
    MeshFactorGraphInput malformed = data;
    malformed.elimination_order = duplicate;
    MeshValue *result = graph;
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_value_import(ctx, "factor.graph@1", &malformed, sizeof malformed, &result) == MESH_INVALID && result == graph);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.charged_work > before.charged_work + 256);
    const MeshFactorInput uncovered = {8, 2, storage.observable.entries};
    MeshFactorGraphInput obs = {MESH_DOMAIN_INTERVAL, PROBABILITY_AXES, 1, 0, probability_ids, probability_shape, NULL,
                                &uncovered};
    assert(mesh_value_import(ctx, "factor.graph@1/observable-input", &obs, sizeof obs, &observable) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest expectation = {.operation_id = "distribution.expectation"};
    const MeshValue *in[] = {graph, observable};
    assert(factor_call(ctx, "S33", &expectation, in, 2, &policy, &result) == MESH_UNSUPPORTED && result == graph);
    mesh_value_release(observable);
    obs.arities = wrong_shape;
    obs.factors = &storage.observable;
    assert(mesh_value_import(ctx, "factor.graph@1/observable-input", &obs, sizeof obs, &observable) == MESH_OK);
    in[1] = observable;
    assert(factor_call(ctx, "S33", &expectation, in, 2, &policy, &result) == MESH_INVALID && result == graph);
    mesh_value_release(observable);
    obs.arities = probability_shape;
    assert(mesh_value_import(foreign, "factor.graph@1/observable-input", &obs, sizeof obs, &other) == MESH_OK);
    in[1] = other;
    assert(factor_call(ctx, "S33", &expectation, in, 2, &policy, &result) == MESH_INVALID && result == graph);
    const MeshRequest normalize = {.operation_id = "distribution.normalize"};
    assert(factor_call(ctx, "S33", &normalize, in, 1, NULL, &result) == MESH_GUARANTEE && result == graph);
    mesh_value_release(other);
    mesh_value_release(graph);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void)
{
    check_import_failure_preserves_value();
    check_elimination_fill_limit();
    check_packed_factor_graph();
    check_probability_budget();
    check_interval_coefficient_cap();
    check_probability_oracles(MESH_DOMAIN_Q);
    check_probability_oracles(MESH_DOMAIN_INTERVAL);
    const size_t witness_faults = check_witness_oracle(MESH_DOMAIN_BOOL) + check_witness_oracle(MESH_DOMAIN_MINPLUS);
    const size_t probability_faults = check_probability_failures(MESH_DOMAIN_Q) +
                                      check_probability_failures(MESH_DOMAIN_INTERVAL);
    check_probability_limits();
    check_marginal_table_limit();
    check_factor_guards();
    printf("Factor graphs passed %zu witness and %zu probability allocation failures.\n", witness_faults, probability_faults);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    uint32_t u[] = {1, 2, 3, 4};
    MeshNumberInput a[4] = {0}, b[2] = {0};
    for (size_t i = 0; i < 4; i++)
        a[i].numerator = (MeshIntegerInput){1, 1, &u[i]};
    b[0] = a[1];
    b[1] = a[0];
    uint64_t ids[] = {10, 20};
    size_t arity[] = {2, 2}, all[] = {1, 0}, partial[] = {1};
    MeshFactorInput fs[] = {{3, 4, a}, {2, 2, b}};
    MeshFactorGraphInput x = {MESH_DOMAIN_NAT, 2, 2, 2, ids, arity, all, fs};
    MeshValue *v = NULL;
    assert(mesh_value_import(c, "factor.graph@1", &x, sizeof x, &v) == MESH_OK);
    text(c, call(c, v, "function.sum", NULL, 0), "14");
    const MeshRequest sum = {.operation_id = "function.sum"};
    const MeshValue *natural[] = {v};
    MeshValue *total = NULL;
    assert(factor_call(c, "S33.factor_graph.sum.v1", &sum, natural, 1, NULL, &total) == MESH_OK);
    text(c, total, "14");
    mesh_value_release(v);
    x.elimination_count = 1;
    x.elimination_order = partial;
    assert(mesh_value_import(c, "factor.graph@1", &x, sizeof x, &v) == MESH_OK);
    uint64_t coord[] = {0};
    MeshAttr attr = {
        .key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {coord, 1}};
    const MeshRequest retain = {.operation_id = "function.marginal"}, evaluate = {"function.evaluate", &attr, 1};
    const char *expected[] = {"4", "10"};
    natural[0] = v;
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshValue *marginal = NULL;
        assert(factor_call(c, mode ? NULL : "S33.factor_graph.marginal.v1", &retain, natural, 1, NULL, &marginal) == MESH_OK);
        check_factor_axis(marginal, 0, ids[0], arity[0]);
        const MeshValue *args[] = {marginal};
        for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
            MeshValue *point_value = NULL;
            coord[0] = i;
            assert(factor_call(c, mode ? NULL : "S33.factor_graph.evaluate.v1", &evaluate, args, 1, NULL, &point_value) == MESH_OK);
            text(c, point_value, expected[i]);
        }
        mesh_value_release(marginal);
    }
    mesh_value_release(v);
    printf("registration_oracle S33.factor_graph.sum.v1 inputs=1 domain=1 case=natural-factor-product-total checks=1\n");
    printf("registration_oracle S33.factor_graph.marginal.v1 inputs=1 domain=1 case=natural-marginal-table checks=2\n");
    printf("registration_oracle S33.factor_graph.evaluate.v1 inputs=1 domain=1 case=natural-marginal-points checks=2\n");
    x.elimination_count = 2;
    x.elimination_order = all;
    x.domain = MESH_DOMAIN_BOOL;
    MeshNumberInput vals[4] = {0};
    vals[2] = a[0];
    vals[3] = a[0];
    MeshFactorInput fb = {3, 4, vals};
    x.factor_count = 1;
    x.factors = &fb;
    assert(mesh_value_import(c, "factor.graph@1", &x, sizeof x, &v) == MESH_OK);
    MeshValue *w = call(c, v, "constraints.witness", NULL, 0);
    MeshBlob blob = {0};
    assert(mesh_value_export(c, w, "array/row-major-u64", NULL, 0, &blob) ==
           MESH_OK);
    const uint64_t *q = blob.data;
    assert(blob.size == 16 && q[0] == 1 && q[1] == 0);
    mesh_blob_release(c, &blob);
    mesh_value_release(w);
    mesh_value_release(v);
    x.domain = MESH_DOMAIN_MINPLUS;
    MeshNumberInput costs[4] = {0};
    costs[0] = a[3];
    costs[1] = a[1];
    costs[2] = a[0];
    costs[3] = a[2];
    fb.entries = costs;
    assert(mesh_value_import(c, "factor.graph@1", &x, sizeof x, &v) == MESH_OK);
    w = call(c, v, "constraints.witness", NULL, 0);
    assert(mesh_value_export(c, w, "array/row-major-u64", NULL, 0, &blob) ==
           MESH_OK);
    q = blob.data;
    assert(blob.size == 16 && q[0] == 1 && q[1] == 0);
    mesh_blob_release(c, &blob);
    mesh_value_release(w);
    mesh_value_release(v);
    x.domain = MESH_DOMAIN_Q;
    x.factor_count = 2;
    x.factors = fs;
    assert(mesh_value_import(c, "factor.graph@1", &x, sizeof x, &v) == MESH_OK);
    MeshValue *normalized = call(c, v, "distribution.normalize", NULL, 0);
    uint64_t xy[] = {0, 0};
    MeshAttr point = {
        .key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {xy, 2}};
    text(c, call(c, normalized, "function.evaluate", &point, 1), "1/7");
    mesh_value_release(normalized);
    MeshNumberInput obsvals[2] = {0};
    obsvals[1] = a[0];
    MeshFactorInput obsfactor = {1, 2, obsvals};
    MeshFactorGraphInput obs = {MESH_DOMAIN_Q, 2,     1,   2,
                                ids,           arity, all, &obsfactor};
    MeshValue *h = NULL, *expect = NULL;
    assert(mesh_value_import(c, "factor.graph@1", &obs, sizeof obs, &h) ==
           MESH_OK);
    MeshRequest er = {"distribution.expectation", NULL, 0};
    const MeshValue *ins[] = {v, h};
    assert(mesh_call(c, &er, ins, 2, NULL, &expect) == MESH_OK);
    text(c, expect, "5/7");
    check_f05(c, v, h);
    mesh_value_release(h);
    uint64_t wrongids[] = {10, 21};
    obs.axis_ids = wrongids;
    assert(mesh_value_import(c, "factor.graph@1", &obs, sizeof obs, &h) ==
           MESH_OK);
    ins[1] = h;
    expect = NULL;
    assert(mesh_call(c, &er, ins, 2, NULL, &expect) == MESH_INVALID);
    mesh_value_release(h);
    mesh_value_release(v);
    uint64_t oneid[] = {7};
    size_t oneaxis[] = {2}, oneorder[] = {0};
    MeshNumberInput weights[] = {a[0], a[0]}, signedvals[] = {a[0], a[0]};
    signedvals[0].numerator.sign = -1;
    MeshFactorInput wf = {1, 2, weights}, of = {1, 2, signedvals};
    MeshFactorGraphInput wg = {MESH_DOMAIN_Q, 1,       1,        1,
                               oneid,         oneaxis, oneorder, &wf},
                         og = {MESH_DOMAIN_Q, 1,       1,        1,
                               oneid,         oneaxis, oneorder, &of};
    assert(mesh_value_import(c, "factor.graph@1", &wg, sizeof wg, &v) ==
           MESH_OK);
    assert(mesh_value_import(c, "factor.graph@1/observable-input", &og,
                             sizeof og, &h) == MESH_OK);
    const MeshValue *signedin[] = {v, h};
    expect = NULL;
    assert(mesh_call(c, &er, signedin, 2, NULL, &expect) == MESH_OK);
    text(c, expect, "0");
    MeshRequest rejected = {"distribution.normalize", NULL, 0};
    const MeshValue *signedweight[] = {h};
    normalized = NULL;
    assert(mesh_call(c, &rejected, signedweight, 1, NULL, &normalized) !=
           MESH_OK);
    mesh_value_release(h);
    mesh_value_release(v);
    MeshNumberInput iw[2] = {0}, io[2] = {0};
    iw[0].interval = iw[1].interval = (MeshInterval){1, 1};
    io[0].interval = (MeshInterval){-1, -1};
    io[1].interval = (MeshInterval){1, 1};
    wf.entries = iw;
    of.entries = io;
    wg.domain = og.domain = MESH_DOMAIN_INTERVAL;
    assert(mesh_value_import(c, "factor.graph@1", &wg, sizeof wg, &v) ==
           MESH_OK);
    assert(mesh_value_import(c, "factor.graph@1/observable-input", &og,
                             sizeof og, &h) == MESH_OK);
    const MeshValue *intervalin[] = {v, h};
    MeshPolicy intervalpolicy = mesh_policy_default();
    intervalpolicy.precision = MESH_PRECISION_ENCLOSED;
    expect = NULL;
    assert(mesh_call(c, &er, intervalin, 2, &intervalpolicy, &expect) ==
           MESH_OK);
    MeshInterval bound;
    assert(mesh_value_get_interval(c, expect, &bound) == MESH_OK &&
           bound.lower <= 0 && bound.upper >= 0);
    mesh_value_release(expect);
    mesh_value_release(h);
    mesh_value_release(v);
    MeshNumberInput zeros[2] = {0};
    MeshFactorInput zf = {1, 2, zeros};
    MeshFactorGraphInput zg = {MESH_DOMAIN_Q, 2, 1, 2, ids, arity, all, &zf};
    assert(mesh_value_import(c, "factor.graph@1", &zg, sizeof zg, &v) ==
           MESH_OK);
    MeshRequest nr = {"distribution.normalize", NULL, 0};
    const MeshValue *zin[] = {v};
    normalized = NULL;
    assert(mesh_call(c, &nr, zin, 1, NULL, &normalized) == MESH_INVALID);
    mesh_value_release(v);
    MeshNumberInput ivals[2] = {0};
    ivals[0].interval = (MeshInterval){1, 1};
    ivals[1].interval = (MeshInterval){2, 2};
    zf.entries = ivals;
    zg.domain = MESH_DOMAIN_INTERVAL;
    assert(mesh_value_import(c, "factor.graph@1", &zg, sizeof zg, &v) ==
           MESH_OK);
    zin[0] = v;
    MeshPolicy pol = mesh_policy_default();
    pol.precision = MESH_PRECISION_ENCLOSED;
    normalized = NULL;
    assert(mesh_call(c, &nr, zin, 1, &pol, &normalized) == MESH_OK);
    mesh_value_release(normalized);
    mesh_value_release(v);
    ivals[0].interval = (MeshInterval){0, 1};
    ivals[1].interval = (MeshInterval){0, 1};
    assert(mesh_value_import(c, "factor.graph@1", &zg, sizeof zg, &v) ==
           MESH_OK);
    zin[0] = v;
    assert(mesh_call(c, &nr, zin, 1, &pol, &normalized) == MESH_GUARANTEE);
    mesh_value_release(v);
    assert(mesh_context_destroy(c) == MESH_OK);
    cfg.budget.max_terms = 6;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    uint64_t ids3[] = {0, 1, 2};
    size_t order3[] = {1, 0, 2}, sizes3[] = {4, 3, 4};
    cfg.budget.max_terms = 24;
    assert(mesh_context_destroy(c) == MESH_OK);
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    MeshNumberInput twelve[12];
    for (size_t i = 0; i < 12; i++)
        twelve[i] = a[0];
    MeshFactorInput wide[] = {{3, 12, twelve}, {6, 12, twelve}};
    /* Both input tables fit the cap, but eliminating axis 1 requires 48 cells.
     */
    MeshFactorGraphInput big = {MESH_DOMAIN_NAT, 3,      2,   3, ids3,
                                sizes3,          order3, wide};
    assert(mesh_value_import(c, "factor.graph@1", &big, sizeof big, &v) ==
           MESH_BUDGET);
    assert(mesh_context_destroy(c) == MESH_OK);
    cfg.budget.max_terms = 24;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    uint64_t sixids[] = {0, 1, 2, 3, 4, 5};
    size_t sixarity[] = {2, 2, 2, 2, 2, 2};
    MeshFactorInput units[6];
    MeshNumberInput ones[] = {a[0], a[0]};
    for (size_t i = 0; i < 6; i++)
        units[i] = (MeshFactorInput){UINT64_C(1) << i, 2, ones};
    MeshFactorGraphInput compact = {MESH_DOMAIN_NAT, 6,        6,    0,
                                    sixids,          sixarity, NULL, units};
    assert(mesh_value_import(c, "factor.graph@1", &compact, sizeof compact,
                             &v) == MESH_OK);
    uint64_t pt[] = {0, 1, 0, 1, 0, 1};
    MeshAttr ca = {
        .key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pt, 6}};
    text(c, call(c, v, "function.evaluate", &ca, 1), "1");
    MeshRequest mr = {"function.marginal", NULL, 0};
    const MeshValue *vi[] = {v};
    MeshValue *marginal = NULL;
    assert(mesh_call(c, &mr, vi, 1, NULL, &marginal) != MESH_OK);
    mesh_value_release(v);
    assert(mesh_context_destroy(c) == MESH_OK);
    return 0;
}
