#include <mesh/formats/legacy.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static MeshValue *import(MeshContext *c,const char *id,const void *p,size_t n) {
    MeshValue *v=NULL; assert(mesh_value_import(c,id,p,n,&v)==MESH_OK); return v;
}
static MeshValue *call(MeshContext *c,const char *id,const char *op,MeshValue *const *v,size_t n,const MeshAttr *attr,size_t na,MeshPrecision precision) {
    MeshRequest req={op,attr,na}; MeshPolicy policy=mesh_policy_default(); MeshValue *result=NULL; policy.precision=precision;
    assert(mesh_call_specialist(c,id,&req,(const MeshValue *const *)v,n,&policy,&result)==MESH_OK); return result;
}
static void text_is(MeshContext *c, MeshValue *v, const char *expected) {
    MeshBlob blob={0};
    assert(mesh_value_export(c,v,"text/canonical",NULL,0,&blob)==MESH_OK);
    assert(blob.size==strlen(expected));
    assert(memcmp(blob.data,expected,blob.size)==0);
    mesh_blob_release(c,&blob);
}
static void encloses(MeshContext *c,MeshValue *v,double expected) { MeshInterval x; assert(mesh_value_get_interval(c,v,&x)==MESH_OK);assert(x.lower<=expected && expected<=x.upper); }

static void check_dynamics_materialization(uint64_t free_bits, uint64_t steps, const char *expected)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const MeshDynamicsInput dynamics = {free_bits, {0, 1, 2, 3, 4, 5, 6, 7}, 255};
    MeshValue *source = import(ctx, "legacy.dynamics@1", &dynamics, sizeof dynamics);
    const MeshAttr horizon = {"horizon", MESH_ATTR_U64, {.u64 = steps}};
    const MeshRequest summary = {.operation_id = "dynamics.summarize"},
                      count = {"dynamics.event_count", &horizon, 1},
                      materialize = {.operation_id = "count.materialize"};
    MeshGraph *graph = NULL;
    MeshNodeId input, compressed, counted, explicit_count;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &input) == MESH_OK);
    assert(mesh_graph_add(graph, &summary, &input, 1, &compressed) == MESH_OK);
    assert(mesh_graph_add(graph, &count, &compressed, 1, &counted) == MESH_OK);
    assert(mesh_graph_add(graph, &materialize, &counted, 1, &explicit_count) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &explicit_count, 1) == MESH_OK);
    MeshPolicy policy = mesh_policy_default();
    policy.compact_only = false;
    policy.allow_dense = true;
    const MeshValue *args[] = {source};
    MeshPlan *plan = NULL;
    MeshValue *result = NULL;
    const MeshApiStatus admitted = mesh_plan_compile(ctx, graph, args, 1, &policy, &plan);
    if (expected) {
        assert(admitted == MESH_OK);
        const MeshApiStatus status = mesh_plan_run(ctx, plan, args, 1, &result, 1);
        if (status != MESH_OK)
            fprintf(stderr, "S06 materialization returned %s (%s)\n",
                    mesh_status_string(status), mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK);
        text_is(ctx, result, expected);
    } else {
        assert(admitted == MESH_BUDGET && !plan && !result);
        assert(mesh_context_usage(ctx).emitted_bytes == 0);
    }
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_interval(MeshContext *ctx, MeshValue *value, double lower, double upper, double max_width)
{
    MeshInterval bounds;
    assert(mesh_value_get_interval(ctx, value, &bounds) == MESH_OK);
    assert(isfinite(bounds.lower) && isfinite(bounds.upper));
    assert(bounds.lower <= lower && bounds.upper >= upper && bounds.upper - bounds.lower <= max_width);
}

static void check_bernoulli_oracles(MeshContext *ctx)
{
    MeshGroupedBernoulli weighted[] = {{2, -3, 0.25}, {2, 2, 0.75}};
    MeshProbabilityGroup unweighted[] = {{2, 0.25}, {2, 0.75}};
    const MeshGroupedBernoulliInput moments = {0.125, weighted, 2};
    const MeshProbabilityModel parity = {unweighted, 2};
    MeshValue *mf = import(ctx, "legacy.fp_groups@1", &moments, sizeof moments);
    MeshValue *pf = import(ctx, "legacy.parity_groups@1", &parity, sizeof parity);
    /* Enumerate probabilities with denominator 4^4 and observations in eighths. */
    int mean = 0, second = 0, odd = 0;
    for (unsigned point = 0; point < 16; ++point) {
        int weight = 1, observation = 1, successes = 0;
        for (unsigned trial = 0; trial < 4; ++trial) {
            const bool selected = (point >> trial) & 1;
            weight *= (selected == (trial >= 2)) ? 3 : 1;
            if (selected) {
                observation += trial < 2 ? -24 : 16;
                ++successes;
            }
        }
        mean += weight * observation;
        second += weight * observation * observation;
        odd += (successes % 2) * weight;
    }
    const double expected_mean = mean / 2048.0;
    const double variance = second / 16384.0 - expected_mean * expected_mean;
    weighted[0].probability = -1;
    unweighted[0].probability = NAN;
    MeshValue *unchanged = mf;
    assert(mesh_value_import(ctx, "legacy.fp_groups@1", &moments, sizeof moments, &unchanged) == MESH_INVALID);
    assert(mesh_value_import(ctx, "legacy.parity_groups@1", &parity, sizeof parity, &unchanged) == MESH_INVALID);
    assert(unchanged == mf);
    MeshValue *result = call(ctx, "S02.moments.v1", "distribution.moments12", &mf, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    MeshValue *child = NULL;
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    check_interval(ctx, child, expected_mean, expected_mean, 1e-12);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    check_interval(ctx, child, variance, variance, 1e-12);
    mesh_value_release(child);
    mesh_value_release(result);
    result = call(ctx, "S05.parity.v1", "distribution.parity_odd", &pf, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    check_interval(ctx, result, odd / 256.0, odd / 256.0, 1e-12);
    mesh_value_release(result);
    mesh_value_release(pf);
    mesh_value_release(mf);

    const double probabilities[] = {0, 1, 0.5};
    for (size_t i = 0; i < sizeof probabilities / sizeof *probabilities; ++i) {
        const MeshProbabilityGroup extreme = {UINT64_MAX, probabilities[i]};
        const MeshProbabilityModel compact = {&extreme, 1};
        pf = import(ctx, "legacy.parity_groups@1", &compact, sizeof compact);
        result = call(ctx, "S05.parity.v1", "distribution.parity_odd", &pf, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
        check_interval(ctx, result, probabilities[i], probabilities[i], 0);
        mesh_value_release(result);
        mesh_value_release(pf);
    }
    const MeshGroupedBernoulli extreme = {UINT64_MAX, 1, 1};
    const MeshGroupedBernoulliInput compact = {0, &extreme, 1};
    mf = import(ctx, "legacy.fp_groups@1", &compact, sizeof compact);
    result = call(ctx, "S02.moments.v1", "distribution.moments12", &mf, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    check_interval(ctx, child, nextafter(0x1p64, 0), 0x1p64, 16384);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    check_interval(ctx, child, 0, 0, 0);
    mesh_value_release(child);
    mesh_value_release(result);
    mesh_value_release(mf);
    puts("registration_oracle S02.moments.v1 inputs=4 domain=7 case=enumerated-bernoulli-moments checks=4");
    puts("registration_oracle S05.parity.v1 inputs=4 domain=7 case=enumerated-and-extreme-bernoulli-parity checks=4");
}

static void check_dense_rayleigh(MeshContext *ctx)
{
    const int vectors[][2] = {{1, -2}, {1, -2}, {-3, 1}};
    const int matrices[][2][2] = {{{6, -1}, {-1, 2}}, {{6, -1}, {-1, 2}}, {{-3, 2}, {2, 5}}};
    int amplitude[8], norm = 0, energy = 0;
    for (unsigned i = 0; i < 8; ++i) {
        amplitude[i] = 1;
        for (unsigned axis = 0; axis < 3; ++axis) amplitude[i] *= vectors[axis][(i >> axis) & 1];
        norm += amplitude[i] * amplitude[i];
    }
    for (unsigned i = 0; i < 8; ++i)
        for (unsigned j = 0; j < 8; ++j) {
            int entry = 0;
            for (unsigned axis = 0; axis < 3; ++axis)
                if (((i ^ j) & ~(1u << axis)) == 0)
                    entry += matrices[axis][(i >> axis) & 1][(j >> axis) & 1];
            energy += amplitude[i] * entry * amplitude[j];
        }
    MeshLinearAxisGroup groups[] = {{2, {1, -2}, {6, 2}, -1}, {1, {-3, 1}, {-3, 5}, 2}};
    const MeshLinearModel model = {groups, 2};
    MeshValue *source = import(ctx, "legacy.linear_groups@1", &model, sizeof model);
    groups[1].vector[0] = groups[1].vector[1] = 0;
    MeshValue *unchanged = source;
    assert(mesh_value_import(ctx, "legacy.linear_groups@1", &model, sizeof model, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    MeshValue *result = call(ctx, "S03.rayleigh.v1", "linear.rayleigh", &source, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    check_interval(ctx, result, (double)energy / norm, (double)energy / norm, 1e-12);
    mesh_value_release(result);
    mesh_value_release(source);

    const MeshLinearAxisGroup axis = {UINT64_MAX, {DBL_MIN, -DBL_MIN}, {1, 1}, 0};
    const MeshLinearModel compact = {&axis, 1};
    source = import(ctx, "legacy.linear_groups@1", &compact, sizeof compact);
    result = call(ctx, "S03.rayleigh.v1", "linear.rayleigh", &source, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    check_interval(ctx, result, nextafter(0x1p64, 0), 0x1p64, 131072);
    mesh_value_release(result);
    mesh_value_release(source);
    puts("registration_oracle S03.rayleigh.v1 inputs=4 domain=7 case=dense-and-large-rayleigh checks=2");
}

static void check_dense_sensitivity(MeshContext *ctx)
{
    MeshCalculusGroup groups[] = {{2, 2, -3}, {3, 4, 2}, {0, 0, 9}};
    const MeshCalculusModel model = {groups, 3};
    int polynomial[6] = {1};
    size_t degree = 0;
    for (size_t g = 0; g < 3; ++g)
        for (uint64_t copy = 0; copy < groups[g].count; ++copy) {
            int next[6] = {0};
            for (size_t i = 0; i <= degree; ++i) {
                next[i] += polynomial[i] * (int)groups[g].base;
                next[i + 1] += polynomial[i] * (int)groups[g].slope;
            }
            memcpy(polynomial, next, sizeof next);
            ++degree;
        }
    MeshValue *source = import(ctx, "legacy.calculus_groups@1", &model, sizeof model);
    groups[0].base = 0;
    MeshValue *unchanged = source;
    assert(mesh_value_import(ctx, "legacy.calculus_groups@1", &model, sizeof model, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    MeshValue *result = call(ctx, "S07.sensitivity.v1", "calculus.log_derivative_at_zero",
                             &source, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    const double expected = (double)polynomial[1] / polynomial[0];
    check_interval(ctx, result, expected, expected, 1e-12);
    mesh_value_release(result);
    mesh_value_release(source);

    const MeshCalculusGroup factor = {UINT64_MAX, DBL_MAX, DBL_MAX};
    const MeshCalculusModel large = {&factor, 1};
    source = import(ctx, "legacy.calculus_groups@1", &large, sizeof large);
    result = call(ctx, "S07.sensitivity.v1", "calculus.log_derivative_at_zero",
                  &source, 1, NULL, 0, MESH_PRECISION_ENCLOSED);
    check_interval(ctx, result, nextafter(0x1p64, 0), 0x1p64, 65536);
    mesh_value_release(result);
    mesh_value_release(source);
    puts("registration_oracle S07.sensitivity.v1 inputs=4 domain=7 case=expanded-and-large-log-derivative checks=2");
}

static void check_legacy_rounding(MeshContext *ctx)
{
    const MeshGroupedBernoulli group = {2, DBL_MAX, 1};
    const MeshGroupedBernoulliInput moments = {0, &group, 1};
    const MeshLinearAxisGroup axis = {2, {0, 1}, {0, DBL_MAX}, 0};
    const MeshLinearModel rayleigh = {&axis, 1};
    const MeshProbabilityGroup trial = {3, 0.25};
    const MeshProbabilityModel parity = {&trial, 1};
    const MeshCalculusGroup factor = {2, DBL_MIN, DBL_MAX};
    const MeshCalculusModel calculus = {&factor, 1};
    const struct {
        const char *format, *pin, *operation;
        const void *input;
        size_t size;
        bool overflows;
    } cases[] = {
        {"legacy.fp_groups@1", "S02.moments.v1", "distribution.moments12", &moments, sizeof moments, true},
        {"legacy.linear_groups@1", "S03.rayleigh.v1", "linear.rayleigh", &rayleigh, sizeof rayleigh, true},
        {"legacy.parity_groups@1", "S05.parity.v1", "distribution.parity_odd", &parity, sizeof parity, false},
        {"legacy.calculus_groups@1", "S07.sensitivity.v1", "calculus.log_derivative_at_zero", &calculus,
         sizeof calculus, true},
    };
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshAttr extra = {"unknown", MESH_ATTR_U64, {.u64 = 1}};
    const int original_rounding = fegetround();
    const int unsupported[] = {FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        MeshValue *source = import(ctx, cases[i].format, cases[i].input, cases[i].size);
        const MeshRequest request = {.operation_id = cases[i].operation};
        const MeshRequest malformed = {cases[i].operation, &extra, 1};
        const MeshValue *args[] = {source};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *unchanged = source;
        assert(mesh_call_specialist(ctx, cases[i].pin, &request, args, 1, NULL, &unchanged) == MESH_GUARANTEE);
        assert(mesh_call_specialist(ctx, cases[i].pin, &malformed, args, 1, &enclosed, &unchanged) == MESH_INVALID);
        if (cases[i].overflows)
            assert(mesh_call_specialist(ctx, cases[i].pin, &request, args, 1, &enclosed, &unchanged) == MESH_RANGE);
        for (size_t j = 0; j < sizeof unsupported / sizeof *unsupported; ++j) {
            if (fesetround(unsupported[j]) != 0) continue;
            assert(mesh_value_import(ctx, cases[i].format, cases[i].input, cases[i].size, &unchanged) == MESH_GUARANTEE);
            assert(mesh_call_specialist(ctx, cases[i].pin, &request, args, 1, &enclosed, &unchanged) == MESH_GUARANTEE);
            assert(fegetround() == unsupported[j] && unchanged == source);
            assert(fesetround(original_rounding) == 0);
        }
        assert(unchanged == source && mesh_context_usage(ctx).live_bytes == before.live_bytes);
        assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
        mesh_value_release(source);
    }
}

static int64_t comparison_entry(MeshContext *ctx, const MeshValue *tuple, size_t index)
{
    MeshValue *value = NULL;
    int64_t actual;
    assert(mesh_tuple_get(ctx, tuple, index, &value) == MESH_OK);
    assert(mesh_value_get_i64(ctx, value, &actual) == MESH_OK);
    mesh_value_release(value);
    return actual;
}

static uint64_t affine_at(MeshIntegerAffine map, uint64_t x, uint64_t mask)
{
    return ((uint64_t)map.scale * x + (uint64_t)map.offset) & mask;
}

static void check_signed_affine_composition(MeshContext *ctx)
{
    const MeshIntegerAffine outer = {5, -2}, inner = {-3, 7}, reduced = {-15, 33}, identity = {1, 0};
    const MeshIntegerAffine overflow_outer = {-1, 0}, overflow_inner = {INT64_MIN, 0};
    const MeshIntegerAffine affine[] = {outer, inner, reduced, identity};
    for (size_t modular = 0; modular < 2; ++modular) {
        MeshValue *inputs[4];
        for (size_t i = 0; i < 4; ++i) {
            const MeshModularAffineInput typed = {8, &affine[i], 1};
            inputs[i] = modular ? import(ctx, "map.modular_affine@1", &typed, sizeof typed) :
                import(ctx, "legacy.integer_affine@1", &affine[i], sizeof affine[i]);
        }
        const char *compose = modular ? "S01.modular.compose.v1" : "S01.affine.compose.v1";
        const char *compare = modular ? "S01.modular.compare.v1" : "S01.affine.compare.v1";
        MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 8}};
        MeshValue *product = call(ctx, compose, "map.compose", inputs, 2, NULL, 0, MESH_PRECISION_EXACT);
        MeshValue *pair[] = {product, inputs[2]};
        MeshValue *same = call(ctx, compare, "map.compare", pair, 2, modular ? NULL : &width,
                               modular ? 0 : 1, MESH_PRECISION_EXACT);
        size_t n;
        assert(mesh_tuple_size(same, &n) == MESH_OK && n == 2);
        assert(comparison_entry(ctx, same, 0) == 256 && comparison_entry(ctx, same, 1) == 0);
        mesh_value_release(same);
        const uint64_t widths[] = {0, 1, 5, 8};
        pair[1] = inputs[3];
        size_t checked = 2;
        for (size_t i = modular ? 3 : 0; i < sizeof widths / sizeof *widths; ++i) {
            const uint64_t points = UINT64_C(1) << widths[i], mask = points - 1;
            width.as.u64 = widths[i];
            int64_t agreements = 0;
            for (uint64_t x = 0; x < points; ++x)
                agreements += affine_at(outer, affine_at(inner, x, mask), mask) == x;
            MeshValue *comparison = call(ctx, compare, "map.compare", pair, 2, modular ? NULL : &width,
                                         modular ? 0 : 1, MESH_PRECISION_EXACT);
            assert(comparison_entry(ctx, comparison, 0) == agreements);
            assert(comparison_entry(ctx, comparison, 1) == (int64_t)points - agreements);
            checked += 2;
            assert(mesh_tuple_size(comparison, &n) == MESH_OK && n == (agreements == (int64_t)points ? 2u : 3u));
            if (n == 3) {
                const uint64_t witness = (uint64_t)comparison_entry(ctx, comparison, 2);
                assert(witness < points && affine_at(outer, affine_at(inner, witness, mask), mask) != witness);
                ++checked;
            }
            mesh_value_release(comparison);
        }
        printf("registration_oracle %s inputs=5,5 domain=5 case=signed-affine-composition checks=%zu\n",
               compose, checked);
        printf("registration_oracle %s inputs=5,5 domain=3 case=enumerated-affine-comparison checks=%zu\n",
               compare, checked);
        mesh_value_release(product);
        for (size_t i = 0; i < 4; ++i) mesh_value_release(inputs[i]);
    }

    MeshValue *left = import(ctx, "legacy.integer_affine@1", &overflow_outer, sizeof overflow_outer);
    MeshValue *right = import(ctx, "legacy.integer_affine@1", &overflow_inner, sizeof overflow_inner);
    const MeshValue *args[] = {left, right};
    const MeshRequest request = {.operation_id = "map.compose"};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    MeshValue *unchanged = left;
    assert(mesh_call_specialist(ctx, "S01.affine.compose.v1", &request, args, 2, NULL, &unchanged) == MESH_RANGE);
    assert(unchanged == left && mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(right);
    mesh_value_release(left);
}

static unsigned xor_at(const MeshNonlinearMap *map, unsigned x, unsigned width)
{
    unsigned context = 0;
    for (unsigned i = 0; i < width; ++i) context ^= ((x >> i) & 1u) << (i % 4);
    return x ^ map->mask[context];
}

static void check_nonlinear_composition(MeshContext *ctx)
{
    MeshNonlinearMap outer, inner;
    const MeshNonlinearMap identity = {{0}};
    for (unsigned i = 0; i < 16; ++i) {
        outer.mask[i] = (uint8_t)(i ^ (i >> 1));
        inner.mask[i] = (uint8_t)((3 * i + 5) % 16);
    }
    outer.mask[inner.mask[0]] = inner.mask[0];
    MeshValue *inputs[] = {import(ctx, "legacy.nonlinear_map@1", &outer, sizeof outer),
                           import(ctx, "legacy.nonlinear_map@1", &inner, sizeof inner)};
    MeshValue *product = call(ctx, "S04.xor.compose.v1", "map.compose", inputs, 2, NULL, 0, MESH_PRECISION_EXACT);
    MeshValue *plain = import(ctx, "legacy.nonlinear_map@1", &identity, sizeof identity);
    MeshValue *pair[] = {product, plain};
    MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 6}};
    MeshValue *converted = call(ctx, "B02.legacy.control.v1", "convert.control_xor", &product, 1, &width, 1,
                               MESH_PRECISION_EXACT);
    unsigned agreements = 0;
    for (unsigned x = 0; x < 64; ++x) {
        const unsigned expected = xor_at(&outer, xor_at(&inner, x, 6), 6);
        uint64_t input[6], output[6];
        for (unsigned i = 0; i < 6; ++i) {
            input[i] = (x >> i) & 1;
            output[i] = (expected >> i) & 1;
        }
        const MeshAttr attr = {"input", MESH_ATTR_U64_LIST, {.u64_list = {input, 6}}};
        MeshValue *evaluated = call(ctx, "S12.control.evaluate.v1", "map.evaluate", &converted, 1, &attr, 1,
                                   MESH_PRECISION_EXACT);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, evaluated, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == sizeof output && !memcmp(blob.data, output, sizeof output));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(evaluated);
        agreements += expected == x;
    }
    assert(agreements != 0 && agreements != 64 && agreements % 4 == 0);
    MeshValue *comparison = call(ctx, "S04.xor.compare.v1", "map.compare", pair, 2, &width, 1, MESH_PRECISION_EXACT);
    assert(comparison_entry(ctx, comparison, 0) == agreements);
    assert(comparison_entry(ctx, comparison, 1) == 64 - agreements);
    const unsigned witness = (unsigned)comparison_entry(ctx, comparison, 2);
    assert(witness < 16 && xor_at(&outer, xor_at(&inner, witness, 6), 6) != witness);
    mesh_value_release(comparison);
    width.as.u64 = UINT64_MAX;
    comparison = call(ctx, "S04.xor.compare.v1", "map.compare", pair, 2, &width, 1, MESH_PRECISION_EXACT);
    MeshValue *count = NULL;
    char text[80];
    for (size_t i = 0; i < 2; ++i) {
        assert(mesh_tuple_get(ctx, comparison, i, &count) == MESH_OK);
        snprintf(text, sizeof text, "%u*2^%" PRIu64, (i ? 64 - agreements : agreements) / 4, UINT64_MAX - 4);
        text_is(ctx, count, text);
        mesh_value_release(count);
    }
    assert(comparison_entry(ctx, comparison, 2) == witness);
    mesh_value_release(comparison);
    puts("registration_oracle S04.xor.compose.v1 inputs=2,2 domain=2 case=exhaustive-xor-composition checks=64");
    puts("registration_oracle B02.legacy.control.v1 inputs=2 domain=2 case=exhaustive-control-conversion checks=64");
    puts("registration_oracle S04.xor.compare.v1 inputs=2,2 domain=3 case=enumerated-and-symbolic-xor-agreement checks=6");
    width.as.u64 = 3;
    const MeshRequest malformed = {"map.compare", &width, 1};
    const MeshValue *args[] = {product, plain};
    MeshValue *unchanged = product;
    outer.mask[0] = 16;
    assert(mesh_value_import(ctx, "legacy.nonlinear_map@1", &outer, sizeof outer, &unchanged) == MESH_INVALID);
    assert(mesh_call_specialist(ctx, "S04.xor.compare.v1", &malformed, args, 2, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == product);
    mesh_value_release(converted);
    mesh_value_release(plain);
    mesh_value_release(product);
    mesh_value_release(inputs[1]);
    mesh_value_release(inputs[0]);
}

static void check_event_oracle(MeshContext *ctx)
{
    MeshDynamicsInput model = {2, {1, 2, 3, 4, 5, 6, 7, 0}, 1};
    const uint8_t event_sets[] = {0, 1, 255};
    MeshAttr horizon = {"horizon", MESH_ATTR_U64, {.u64 = 0}};
    for (size_t i = 0; i < sizeof event_sets / sizeof *event_sets; ++i) {
        model.events = event_sets[i];
        MeshValue *imported = import(ctx, "legacy.dynamics@1", &model, sizeof model);
        MeshValue *summary = call(ctx, "S06.summarize.v1", "dynamics.summarize", &imported, 1, NULL, 0, MESH_PRECISION_EXACT);
        mesh_value_release(imported);
        for (unsigned steps = 0; steps <= 9; ++steps) {
            unsigned expected = 0;
            for (unsigned x = 0; x < 32; ++x) {
                unsigned state = (x & 7u) ^ ((x >> 3) & 3u);
                for (unsigned step = 0; step < steps; ++step) {
                    state = model.next[state];
                    if ((model.events >> state) & 1) {
                        ++expected;
                        break;
                    }
                }
            }
            horizon.as.u64 = steps == 9 ? UINT64_MAX : steps;
            MeshValue *result = call(ctx, "S06.event_count.v1", "dynamics.event_count", &summary, 1, &horizon, 1,
                                     MESH_PRECISION_EXACT);
            int64_t actual;
            assert(mesh_value_get_i64(ctx, result, &actual) == MESH_OK && actual == expected);
            mesh_value_release(result);
        }
        mesh_value_release(summary);
    }
    model.free_bits = UINT64_MAX;
    MeshValue *source = import(ctx, "legacy.dynamics@1", &model, sizeof model);
    MeshValue *summary = call(ctx, "S06.summarize.v1", "dynamics.summarize", &source, 1, NULL, 0, MESH_PRECISION_EXACT);
    horizon.as.u64 = 1;
    MeshValue *result = call(ctx, "S06.event_count.v1", "dynamics.event_count", &summary, 1, &horizon, 1, MESH_PRECISION_EXACT);
    text_is(ctx, result, "8*2^18446744073709551615");
    mesh_value_release(result);
    MeshValue *unchanged = source;
    model.next[7] = 8;
    assert(mesh_value_import(ctx, "legacy.dynamics@1", &model, sizeof model, &unchanged) == MESH_INVALID);
    const MeshValue *args[] = {summary};
    const MeshRequest malformed = {.operation_id = "dynamics.event_count"};
    assert(mesh_call_specialist(ctx, "S06.event_count.v1", &malformed, args, 1, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == source);
    mesh_value_release(summary);
    mesh_value_release(source);
    puts("registration_oracle S06.summarize.v1 inputs=2 domain=1 case=enumerated-and-symbolic-event-model checks=31");
    puts("registration_oracle S06.event_count.v1 inputs=1 domain=3 case=enumerated-and-symbolic-event-count checks=31");
}

enum LegacyOperand {
    AFFINE_LEFT, AFFINE_RIGHT, MODULAR_LEFT, MODULAR_RIGHT, MOMENTS_MODEL, LINEAR_MODEL,
    XOR_LEFT, XOR_RIGHT, PARITY_MODEL, DYNAMICS_MODEL, CALCULUS_MODEL, DYNAMICS_SUMMARY,
    LEGACY_OPERAND_COUNT
};

typedef struct {
    const char *pin;
    MeshRequest request;
    enum LegacyOperand inputs[2];
    size_t arity;
    MeshPrecision precision;
    const char *format;
    const char *canonical;
    double enclosure[2];
} LegacyCall;

static const MeshAttr legacy_bits = {"bits", MESH_ATTR_U64, {.u64 = 8}};
static const MeshAttr legacy_horizon = {"horizon", MESH_ATTR_U64, {.u64 = 1}};
static const char legacy_agreement[] = "(1*2^2, -1*2^2 + 1*2^8, 0)";
static const LegacyCall legacy_calls[] = {
    {"S01.affine.compose.v1", {"map.compose", NULL, 0}, {AFFINE_LEFT, AFFINE_RIGHT}, 2,
     MESH_PRECISION_EXACT, "legacy.integer_affine@1", NULL, {0}},
    {"S01.affine.compare.v1", {"map.compare", &legacy_bits, 1}, {AFFINE_LEFT, AFFINE_RIGHT}, 2,
     MESH_PRECISION_EXACT, "tuple@1", legacy_agreement, {0}},
    {"S01.modular.compose.v1", {"map.compose", NULL, 0}, {MODULAR_LEFT, MODULAR_RIGHT}, 2,
     MESH_PRECISION_EXACT, "map.modular_affine@1", NULL, {0}},
    {"S01.modular.compare.v1", {"map.compare", NULL, 0}, {MODULAR_LEFT, MODULAR_RIGHT}, 2,
     MESH_PRECISION_EXACT, "tuple@1", legacy_agreement, {0}},
    {"B01.affine.modular.v1", {"convert.modular_affine", &legacy_bits, 1}, {AFFINE_LEFT}, 1,
     MESH_PRECISION_EXACT, "map.modular_affine@1", NULL, {0}},
    {"S02.moments.v1", {"distribution.moments12", NULL, 0}, {MOMENTS_MODEL}, 1,
     MESH_PRECISION_ENCLOSED, "tuple@1", NULL, {2.5, 2.25}},
    {"S03.rayleigh.v1", {"linear.rayleigh", NULL, 0}, {LINEAR_MODEL}, 1,
     MESH_PRECISION_ENCLOSED, "scalar.interval@1", NULL, {8}},
    {"S04.xor.compose.v1", {"map.compose", NULL, 0}, {XOR_LEFT, XOR_RIGHT}, 2,
     MESH_PRECISION_EXACT, "legacy.nonlinear_map@1", NULL, {0}},
    {"S04.xor.compare.v1", {"map.compare", &legacy_bits, 1}, {XOR_LEFT, XOR_RIGHT}, 2,
     MESH_PRECISION_EXACT, "tuple@1", "(12*2^4, 4*2^4, 3)", {0}},
    {"S05.parity.v1", {"distribution.parity_odd", NULL, 0}, {PARITY_MODEL}, 1,
     MESH_PRECISION_ENCLOSED, "scalar.interval@1", NULL, {0.4375}},
    {"S06.summarize.v1", {"dynamics.summarize", NULL, 0}, {DYNAMICS_MODEL}, 1,
     MESH_PRECISION_EXACT, "legacy.dynamics_summary@1", NULL, {0}},
    {"S06.event_count.v1", {"dynamics.event_count", &legacy_horizon, 1}, {DYNAMICS_SUMMARY}, 1,
     MESH_PRECISION_EXACT, "count.dyadic_sparse@1", "2*2^4", {0}},
    {"S07.sensitivity.v1", {"calculus.log_derivative_at_zero", NULL, 0}, {CALCULUS_MODEL}, 1,
     MESH_PRECISION_ENCLOSED, "scalar.interval@1", NULL, {1}},
};

static void check_bad_import(MeshContext *ctx, const char *format, const void *input, size_t size,
                             MeshValue *sentinel, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = sentinel;
    assert(mesh_value_import(ctx, format, input, size, &out) == expected);
    assert(out == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
}

static void legacy_operands(MeshContext *ctx, MeshValue *values[LEGACY_OPERAND_COUNT], bool check_sizes)
{
    const MeshIntegerAffine left = {9, 1}, right = {5, 5};
    const MeshModularAffineInput left_mod = {8, &left, 1};
    MeshModularAffineInput right_mod = {8, &right, 1};
    const MeshGroupedBernoulli group = {3, 2, 0.25};
    MeshGroupedBernoulliInput moments = {1, &group, 1};
    const MeshLinearAxisGroup axis = {2, {1, 2}, {8, 2}, 1};
    MeshLinearModel rayleigh = {&axis, 1};
    MeshNonlinearMap xor_left = {{0}}, xor_right = {{0}};
    for (unsigned i = 3; i < 16; i += 4) xor_right.mask[i] = 4;
    const MeshProbabilityGroup trial = {3, 0.25};
    MeshProbabilityModel parity = {&trial, 1};
    const MeshDynamicsInput dynamics = {4, {1, 1, 2, 3, 4, 5, 6, 7}, 1u << 1};
    const MeshCalculusGroup factors[] = {{2, 2, 4}, {3, 3, -3}};
    MeshCalculusModel sensitivity = {factors, 2};
    const struct {
        const char *format;
        const void *data;
        size_t size;
    } imports[] = {
        [AFFINE_LEFT] = {"legacy.integer_affine@1", &left, sizeof left},
        [AFFINE_RIGHT] = {"legacy.integer_affine@1", &right, sizeof right},
        [MODULAR_LEFT] = {"map.modular_affine@1", &left_mod, sizeof left_mod},
        [MODULAR_RIGHT] = {"map.modular_affine@1", &right_mod, sizeof right_mod},
        [MOMENTS_MODEL] = {"legacy.fp_groups@1", &moments, sizeof moments},
        [LINEAR_MODEL] = {"legacy.linear_groups@1", &rayleigh, sizeof rayleigh},
        [XOR_LEFT] = {"legacy.nonlinear_map@1", &xor_left, sizeof xor_left},
        [XOR_RIGHT] = {"legacy.nonlinear_map@1", &xor_right, sizeof xor_right},
        [PARITY_MODEL] = {"legacy.parity_groups@1", &parity, sizeof parity},
        [DYNAMICS_MODEL] = {"legacy.dynamics@1", &dynamics, sizeof dynamics},
        [CALCULUS_MODEL] = {"legacy.calculus_groups@1", &sensitivity, sizeof sensitivity},
    };
    for (size_t i = 0; i < sizeof imports / sizeof *imports; ++i) {
        const char *format = imports[i].format;
        const void *data = imports[i].data;
        const size_t size = imports[i].size;
        values[i] = import(ctx, format, data, size);
        if (!check_sizes) continue;
        check_bad_import(ctx, format, data, 0, values[i], MESH_INVALID);
        check_bad_import(ctx, format, data, size - 1, values[i], MESH_INVALID);
        check_bad_import(ctx, format, NULL, size, values[i], MESH_INVALID);
    }
    if (check_sizes) {
        right_mod.stage_count = SIZE_MAX;
        check_bad_import(ctx, "map.modular_affine@1", &right_mod, sizeof right_mod, values[MODULAR_RIGHT], MESH_BUDGET);
        moments.group_count = rayleigh.group_count = parity.group_count = sensitivity.group_count = SIZE_MAX;
        check_bad_import(ctx, "legacy.fp_groups@1", &moments, sizeof moments, values[MOMENTS_MODEL], MESH_RANGE);
        check_bad_import(ctx, "legacy.linear_groups@1", &rayleigh, sizeof rayleigh, values[LINEAR_MODEL], MESH_RANGE);
        check_bad_import(ctx, "legacy.parity_groups@1", &parity, sizeof parity, values[PARITY_MODEL], MESH_RANGE);
        check_bad_import(ctx, "legacy.calculus_groups@1", &sensitivity, sizeof sensitivity, values[CALCULUS_MODEL], MESH_RANGE);
        right_mod.stages = NULL;
        moments.groups = NULL;
        rayleigh.groups = NULL;
        parity.groups = NULL;
        sensitivity.groups = NULL;
        check_bad_import(ctx, "map.modular_affine@1", &right_mod, sizeof right_mod, values[MODULAR_RIGHT], MESH_INVALID);
        check_bad_import(ctx, "legacy.fp_groups@1", &moments, sizeof moments, values[MOMENTS_MODEL], MESH_INVALID);
        check_bad_import(ctx, "legacy.linear_groups@1", &rayleigh, sizeof rayleigh, values[LINEAR_MODEL], MESH_INVALID);
        check_bad_import(ctx, "legacy.parity_groups@1", &parity, sizeof parity, values[PARITY_MODEL], MESH_INVALID);
        check_bad_import(ctx, "legacy.calculus_groups@1", &sensitivity, sizeof sensitivity, values[CALCULUS_MODEL], MESH_INVALID);
    }
    values[DYNAMICS_SUMMARY] = call(ctx, "S06.summarize.v1", "dynamics.summarize",
                                    &values[DYNAMICS_MODEL], 1, NULL, 0, MESH_PRECISION_EXACT);
}

static void release_legacy_operands(MeshValue *values[LEGACY_OPERAND_COUNT])
{
    for (size_t i = 0; i < LEGACY_OPERAND_COUNT; ++i) mesh_value_release(values[i]);
}

static MeshApiStatus legacy_dispatch(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                    const MeshValue *const *values, size_t n, MeshPrecision precision,
                                    MeshValue **result)
{
    MeshPolicy policy = mesh_policy_default();
    policy.precision = precision;
    return pin ? mesh_call_specialist(ctx, pin, request, values, n, &policy, result)
               : mesh_call(ctx, request, values, n, &policy, result);
}

static void check_legacy_refusal(MeshContext *ctx, const char *pin, const MeshRequest *request,
                                 const MeshValue *const *values, size_t n, MeshPrecision precision,
                                 MeshValue *sentinel, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *out = sentinel;
    const MeshApiStatus status = legacy_dispatch(ctx, pin, request, values, n, precision, &out);
    if (status != expected)
        fprintf(stderr, "%s %s returned %s, expected %s (%s)\n", pin ? pin : "routed", request->operation_id,
                mesh_status_string(status), mesh_status_string(expected), mesh_context_diagnostic(ctx).message);
    assert(status == expected && out == sentinel);
    assert(mesh_context_diagnostic(ctx).code == expected);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work);
}

static void check_legacy_axes(const MeshValue *value, uint64_t count, bool known)
{
    MeshValueInfo info;
    assert(mesh_value_describe(value, &info) == MESH_OK);
    assert(info.logical_axis_count_known == known && info.logical_axis_count == count);
    MeshAxisGroup axes = {99, 98, 97};
    assert(mesh_value_axis_group(value, "domain", 1, &axes) == MESH_INVALID);
    assert(axes.id_base == 99 && axes.count == 98 && axes.arity == 97);
    if (known && count) {
        assert(mesh_value_axis_group(value, "domain", 0, &axes) == MESH_OK);
        assert(axes.id_base == 0 && axes.count == count && axes.arity == 2);
        if (strcmp(info.semantic_kind, "map") == 0) {
            assert(mesh_value_axis_group(value, "input", 0, &axes) == MESH_OK);
            assert(axes.id_base == 0 && axes.count == count && axes.arity == 2);
            assert(mesh_value_axis_group(value, "output", 0, &axes) == MESH_OK);
            assert(axes.id_base == 0 && axes.count == count && axes.arity == 2);
        }
    } else {
        const MeshApiStatus expected = known ? MESH_INVALID : MESH_UNSUPPORTED;
        assert(mesh_value_axis_group(value, "domain", 0, &axes) == expected);
        assert(axes.id_base == 99 && axes.count == 98 && axes.arity == 97);
    }
}

static void check_modular_plan_widths(MeshContext *ctx, MeshValue *values[LEGACY_OPERAND_COUNT],
                                      MeshValue *foreign[LEGACY_OPERAND_COUNT])
{
    const MeshIntegerAffine right = {5, 5};
    const MeshModularAffineInput wider_input = {9, &right, 1};
    MeshValue *wider = import(ctx, "map.modular_affine@1", &wider_input, sizeof wider_input);
    const MeshValue *mismatched[] = {values[MODULAR_LEFT], wider};
    const MeshRequest compose = {.operation_id = "map.compose"}, compare = {.operation_id = "map.compare"};
    for (unsigned routed = 0; routed < 2; ++routed) {
        check_legacy_refusal(ctx, routed ? NULL : "S01.modular.compose.v1", &compose, mismatched, 2,
                             MESH_PRECISION_EXACT, values[MODULAR_LEFT], MESH_NO_ROUTE);
        check_legacy_refusal(ctx, routed ? NULL : "S01.modular.compare.v1", &compare, mismatched, 2,
                             MESH_PRECISION_EXACT, values[MODULAR_LEFT], MESH_NO_ROUTE);
    }
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId in[2], out;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) assert(mesh_graph_input(graph, i, &in[i]) == MESH_OK);
    assert(mesh_graph_add(graph, &compare, in, 2, &out) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &out, 1) == MESH_OK);
    const MeshValue *args[] = {values[MODULAR_LEFT], values[MODULAR_RIGHT]};
    assert(mesh_plan_compile(ctx, graph, args, 2, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    const MeshValue *foreign_args[] = {foreign[MODULAR_LEFT], values[MODULAR_RIGHT]};
    MeshValue *sentinel = values[MODULAR_LEFT];
    const MeshAccounting before = mesh_context_usage(ctx);
    assert(mesh_plan_run(ctx, plan, mismatched, 2, &sentinel, 1) == MESH_STALE_PLAN);
    assert(mesh_plan_run(ctx, plan, foreign_args, 2, &sentinel, 1) == MESH_STALE_PLAN);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(sentinel == values[MODULAR_LEFT] && after.live_bytes == before.live_bytes);
    assert(after.charged_work > before.charged_work && after.emitted_bytes == before.emitted_bytes);
    MeshValue *result = NULL;
    assert(mesh_plan_run(ctx, plan, args, 2, &result, 1) == MESH_OK);
    text_is(ctx, result, legacy_agreement);
    mesh_value_release(result);
    mesh_plan_release(plan);
    mesh_value_release(wider);
}

static void check_legacy_rejections(void)
{
    MeshContext *ctx = NULL, *other = NULL;
    MeshValue *values[LEGACY_OPERAND_COUNT], *foreign[LEGACY_OPERAND_COUNT];
    assert(mesh_context_create(NULL, &ctx) == MESH_OK && mesh_context_create(NULL, &other) == MESH_OK);
    legacy_operands(ctx, values, true);
    legacy_operands(other, foreign, false);
    const uint64_t axis_counts[LEGACY_OPERAND_COUNT] = {
        [MODULAR_LEFT] = 8, [MODULAR_RIGHT] = 8, [MOMENTS_MODEL] = 3, [LINEAR_MODEL] = 2,
        [PARITY_MODEL] = 3, [DYNAMICS_MODEL] = 7, [CALCULUS_MODEL] = 5, [DYNAMICS_SUMMARY] = 7,
    };
    for (size_t i = 0; i < LEGACY_OPERAND_COUNT; ++i)
        check_legacy_axes(values[i], axis_counts[i], axis_counts[i] != 0);
    check_modular_plan_widths(ctx, values, foreign);
    for (size_t i = 0; i < sizeof legacy_calls / sizeof *legacy_calls; ++i) {
        const LegacyCall *test = &legacy_calls[i];
        for (unsigned routed = 0; routed < 2; ++routed) {
            const char *pin = routed ? NULL : test->pin;
            const MeshValue *args[] = {values[test->inputs[0]], values[test->inputs[1]], values[CALCULUS_MODEL]};
            MeshValue *sentinel = values[AFFINE_LEFT];
            for (size_t j = 0; j < test->arity; ++j) {
                const MeshValue *saved = args[j];
                args[j] = foreign[test->inputs[j]];
                check_legacy_refusal(ctx, pin, &test->request, args, test->arity, test->precision, sentinel, MESH_INVALID);
                args[j] = NULL;
                check_legacy_refusal(ctx, pin, &test->request, args, test->arity, test->precision, sentinel, MESH_INVALID);
                args[j] = saved;
            }
            check_legacy_refusal(ctx, pin, &test->request, args, test->arity - 1, test->precision, sentinel, MESH_NO_ROUTE);
            check_legacy_refusal(ctx, pin, &test->request, args, test->arity + 1, test->precision, sentinel, MESH_NO_ROUTE);
            check_legacy_refusal(ctx, pin, &test->request, args, test->arity, MESH_PRECISION_IEEE64, sentinel, MESH_GUARANTEE);
            args[0] = values[test->inputs[0] == DYNAMICS_MODEL ? CALCULUS_MODEL : DYNAMICS_MODEL];
            check_legacy_refusal(ctx, pin, &test->request, args, test->arity, test->precision, sentinel, MESH_NO_ROUTE);
            args[0] = values[test->inputs[0]];

            const MeshAttr extra = {"unknown", MESH_ATTR_U64, {.u64 = 8}};
            const MeshRequest bad = {test->request.operation_id, &extra, 1};
            check_legacy_refusal(ctx, pin, &bad, args, test->arity, test->precision, sentinel, MESH_INVALID);
            if (test->request.attr_count) {
                const MeshAttr wrong_type = {test->request.attrs[0].key, MESH_ATTR_I64, {.i64 = 8}};
                const MeshAttr duplicate[] = {test->request.attrs[0], test->request.attrs[0]};
                const MeshRequest malformed[] = {{bad.operation_id, NULL, 0}, {bad.operation_id, NULL, 1},
                                                {bad.operation_id, &wrong_type, 1}, {bad.operation_id, duplicate, 2}};
                for (size_t j = 0; j < sizeof malformed / sizeof *malformed; ++j)
                    check_legacy_refusal(ctx, pin, &malformed[j], args, test->arity, test->precision, sentinel, MESH_INVALID);
            }
        }
    }
    release_legacy_operands(foreign);
    release_legacy_operands(values);
    assert(mesh_context_destroy(other) == MESH_OK && mesh_context_destroy(ctx) == MESH_OK);
}

static void check_legacy_output(const LegacyCall *test, bool routed, bool short_cap)
{
    const bool enclosed = test->precision == MESH_PRECISION_ENCLOSED;
    const size_t intervals = enclosed ? (strcmp(test->format, "tuple@1") == 0 ? 2 : 1) : 0;
    const size_t needed = test->canonical ? strlen(test->canonical) : intervals * sizeof(MeshInterval);
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = needed - (short_cap && needed != 0);
    MeshContext *ctx = NULL;
    MeshValue *values[LEGACY_OPERAND_COUNT], *result = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    legacy_operands(ctx, values, false);
    const MeshValue *args[] = {values[test->inputs[0]], values[test->inputs[1]]};
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(legacy_dispatch(ctx, routed ? NULL : test->pin, &test->request, args, test->arity,
                           test->precision, &result) == MESH_OK);
    MeshValueInfo info;
    assert(mesh_value_describe(result, &info) == MESH_OK);
    assert(strcmp(info.format_id, test->format) == 0 && info.guarantee == test->precision);
    assert(mesh_context_usage(ctx).emitted_bytes == 0);
    if (strcmp(info.semantic_kind, "map") == 0) {
        const bool modular = strcmp(info.format_id, "map.modular_affine@1") == 0;
        check_legacy_axes(result, modular ? 8 : 0, modular);
    } else if (strcmp(info.format_id, "legacy.dynamics_summary@1") == 0) {
        check_legacy_axes(result, 7, true);
    }
    size_t emitted = 0;
    if (enclosed) {
        for (size_t i = 0; i < intervals; ++i) {
            MeshValue *child = result;
            if (intervals == 2) assert(mesh_tuple_get(ctx, result, i, &child) == MESH_OK);
            MeshInterval bounds = {-88, -77};
            const bool refused = short_cap && i + 1 == intervals;
            assert(mesh_value_get_interval(ctx, child, &bounds) == (refused ? MESH_BUDGET : MESH_OK));
            if (refused) {
                assert(bounds.lower == -88 && bounds.upper == -77);
            } else {
                assert(bounds.lower <= test->enclosure[i] && test->enclosure[i] <= bounds.upper);
                assert(bounds.upper - bounds.lower <= 1e-12);
                emitted += sizeof bounds;
            }
            if (intervals == 2) mesh_value_release(child);
        }
    } else if (test->canonical && !short_cap) {
        text_is(ctx, result, test->canonical);
        emitted = needed;
    } else {
        MeshBlob unchanged = {0};
        const MeshApiStatus expected = test->canonical ? MESH_BUDGET : MESH_UNSUPPORTED;
        assert(mesh_value_export(ctx, result, "text/canonical", NULL, 0, &unchanged) == expected);
        assert(!unchanged.data && !unchanged.size && !unchanged._owned);
    }
    assert(mesh_context_usage(ctx).emitted_bytes == emitted);
    mesh_value_release(result);
    assert(mesh_context_usage(ctx).live_bytes == live);
    release_legacy_operands(values);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_empty_legacy_inputs(void)
{
    const MeshGroupedBernoulliInput moments = {-3.25, NULL, 0};
    const MeshLinearModel rayleigh = {NULL, 0};
    const MeshProbabilityModel parity = {NULL, 0};
    const MeshCalculusModel sensitivity = {NULL, 0};
    const struct {
        const char *format, *pin, *operation;
        const void *input;
        size_t size;
        double expected;
        bool tuple;
    } cases[] = {
        {"legacy.fp_groups@1", "S02.moments.v1", "distribution.moments12", &moments, sizeof moments, -3.25, true},
        {"legacy.linear_groups@1", "S03.rayleigh.v1", "linear.rayleigh", &rayleigh, sizeof rayleigh, 0, false},
        {"legacy.parity_groups@1", "S05.parity.v1", "distribution.parity_odd", &parity, sizeof parity, 0, false},
        {"legacy.calculus_groups@1", "S07.sensitivity.v1", "calculus.log_derivative_at_zero", &sensitivity, sizeof sensitivity, 0, false},
    };
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        MeshValue *source = import(ctx, cases[i].format, cases[i].input, cases[i].size);
        check_legacy_axes(source, 0, true);
        const MeshValue *args[] = {source};
        const MeshRequest request = {.operation_id = cases[i].operation};
        for (unsigned routed = 0; routed < 2; ++routed) {
            MeshValue *result = NULL;
            assert(legacy_dispatch(ctx, routed ? NULL : cases[i].pin, &request, args, 1,
                                   MESH_PRECISION_ENCLOSED, &result) == MESH_OK);
            if (cases[i].tuple) {
                MeshValue *mean = NULL, *variance = NULL;
                assert(mesh_tuple_get(ctx, result, 0, &mean) == MESH_OK);
                assert(mesh_tuple_get(ctx, result, 1, &variance) == MESH_OK);
                mesh_value_release(result);
                check_interval(ctx, mean, cases[i].expected, cases[i].expected, 0);
                check_interval(ctx, variance, 0, 0, 0);
                mesh_value_release(variance);
                mesh_value_release(mean);
            } else {
                check_interval(ctx, result, cases[i].expected, cases[i].expected, 0);
                mesh_value_release(result);
            }
        }
        mesh_value_release(source);
    }
    const MeshModularAffineInput empty = {8, NULL, 0};
    const MeshIntegerAffine identity = {1, 0};
    const MeshModularAffineInput explicit_identity = {8, &identity, 1};
    MeshValue *a = import(ctx, "map.modular_affine@1", &empty, sizeof empty);
    MeshValue *b = import(ctx, "map.modular_affine@1", &explicit_identity, sizeof explicit_identity);
    const MeshValue *args[] = {a, b};
    const MeshRequest compare = {.operation_id = "map.compare"};
    for (unsigned routed = 0; routed < 2; ++routed) {
        MeshValue *result = NULL;
        assert(legacy_dispatch(ctx, routed ? NULL : "S01.modular.compare.v1", &compare, args, 2,
                               MESH_PRECISION_EXACT, &result) == MESH_OK);
        text_is(ctx, result, "(1*2^8, 0)");
        mesh_value_release(result);
    }
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

int main(void) {
    check_legacy_rejections();
    check_empty_legacy_inputs();
    for (size_t i = 0; i < sizeof legacy_calls / sizeof *legacy_calls; ++i) {
        for (unsigned routed = 0; routed < 2; ++routed) {
            check_legacy_output(&legacy_calls[i], routed != 0, false);
            if (legacy_calls[i].canonical || legacy_calls[i].precision == MESH_PRECISION_ENCLOSED)
                check_legacy_output(&legacy_calls[i], routed != 0, true);
        }
    }
    check_dynamics_materialization(65, 1, "295147905179352825856"); /* 2^(65+3) assignments hit. */
    check_dynamics_materialization(UINT64_MAX, 0, "0");
    check_dynamics_materialization(UINT64_MAX, 1, NULL);
    MeshContext *c=NULL; assert(mesh_context_create(NULL,&c)==MESH_OK);
    check_bernoulli_oracles(c);
    check_dense_rayleigh(c);
    check_dense_sensitivity(c);
    check_legacy_rounding(c);
    check_signed_affine_composition(c);
    check_nonlinear_composition(c);
    check_event_oracle(c);
    MeshGroupedBernoulli g={3,2,.25}; MeshGroupedBernoulliInput m={1,&g,1};
    MeshValue *v=import(c,"legacy.fp_groups@1",&m,sizeof m), *z=call(c,"S02","distribution.moments12",&v,1,NULL,0,MESH_PRECISION_ENCLOSED), *a=NULL,*b=NULL;
    assert(mesh_tuple_get(c,z,0,&a)==MESH_OK && mesh_tuple_get(c,z,1,&b)==MESH_OK); encloses(c,a,2.5);encloses(c,b,2.25);mesh_value_release(a);mesh_value_release(b);mesh_value_release(z);mesh_value_release(v);
    MeshLinearAxisGroup lg={2,{1,2},{8,2},1};MeshLinearModel lm={&lg,1};v=import(c,"legacy.linear_groups@1",&lm,sizeof lm);z=call(c,"S03","linear.rayleigh",&v,1,NULL,0,MESH_PRECISION_ENCLOSED);encloses(c,z,8);mesh_value_release(z);mesh_value_release(v);
    MeshProbabilityGroup pg={3,.25}; MeshProbabilityModel pm={&pg,1};v=import(c,"legacy.parity_groups@1",&pm,sizeof pm);z=call(c,"S05","distribution.parity_odd",&v,1,NULL,0,MESH_PRECISION_ENCLOSED);encloses(c,z,.4375);mesh_value_release(z);mesh_value_release(v);
    MeshCalculusGroup cg[]={{2,2,4},{3,3,-3}};MeshCalculusModel cm={cg,2};v=import(c,"legacy.calculus_groups@1",&cm,sizeof cm);z=call(c,"S07","calculus.log_derivative_at_zero",&v,1,NULL,0,MESH_PRECISION_ENCLOSED);encloses(c,z,1);mesh_value_release(z);mesh_value_release(v);
    MeshIntegerAffine x={9,1},y={5,5}; MeshValue *pair[2]={import(c,"legacy.integer_affine@1",&x,sizeof x),import(c,"legacy.integer_affine@1",&y,sizeof y)};MeshValue *composition=call(c,"S01","map.compose",pair,2,NULL,0,MESH_PRECISION_EXACT);mesh_value_release(composition);MeshAttr bits={.key="bits",.kind=MESH_ATTR_U64,.as.u64=8};z=call(c,"S01","map.compare",pair,2,&bits,1,MESH_PRECISION_EXACT);assert(mesh_tuple_get(c,z,0,&a)==MESH_OK);int64_t count=-1;assert(mesh_value_get_i64(c,a,&count)==MESH_OK && count==4);mesh_value_release(a);assert(mesh_tuple_get(c,z,1,&a)==MESH_OK);assert(mesh_value_get_i64(c,a,&count)==MESH_OK && count==252);mesh_value_release(a);assert(mesh_tuple_get(c,z,2,&a)==MESH_OK);int64_t w=-1;assert(mesh_value_get_i64(c,a,&w)==MESH_OK && w==0);mesh_value_release(a);mesh_value_release(z);mesh_value_release(pair[0]);mesh_value_release(pair[1]);
    pair[0]=import(c,"legacy.integer_affine@1",&x,sizeof x);pair[1]=import(c,"legacy.integer_affine@1",&y,sizeof y);
    bits.as.u64=1000000;z=call(c,"S01","map.compare",pair,2,&bits,1,MESH_PRECISION_EXACT);
    assert(mesh_tuple_get(c,z,1,&a)==MESH_OK);text_is(c,a,"-1*2^2 + 1*2^1000000");
    mesh_value_release(a);mesh_value_release(z);mesh_value_release(pair[0]);mesh_value_release(pair[1]);
    pair[0]=import(c,"legacy.integer_affine@1",&x,sizeof x);pair[1]=import(c,"legacy.integer_affine@1",&x,sizeof x);
    bits.as.u64=1000000;z=call(c,"S01","map.compare",pair,2,&bits,1,MESH_PRECISION_EXACT);
    assert(mesh_tuple_get(c,z,1,&a)==MESH_OK);assert(mesh_value_get_i64(c,a,&count)==MESH_OK && count==0);text_is(c,a,"0");
    mesh_value_release(a);mesh_value_release(z);mesh_value_release(pair[0]);mesh_value_release(pair[1]);bits.as.u64=8;
    MeshNonlinearMap nx={{0}},ny={{0}};for(unsigned i=0;i<16;i++)if((i&3)==3)ny.mask[i]=4;pair[0]=import(c,"legacy.nonlinear_map@1",&nx,sizeof nx);pair[1]=import(c,"legacy.nonlinear_map@1",&ny,sizeof ny);composition=call(c,"S04","map.compose",pair,2,NULL,0,MESH_PRECISION_EXACT);mesh_value_release(composition);z=call(c,"S04","map.compare",pair,2,&bits,1,MESH_PRECISION_EXACT);assert(mesh_tuple_get(c,z,0,&a)==MESH_OK);assert(mesh_value_get_i64(c,a,&count)==MESH_OK && count==192);mesh_value_release(a);assert(mesh_tuple_get(c,z,1,&a)==MESH_OK);assert(mesh_value_get_i64(c,a,&count)==MESH_OK && count==64);mesh_value_release(a);assert(mesh_tuple_get(c,z,2,&a)==MESH_OK);assert(mesh_value_get_i64(c,a,&w)==MESH_OK && w==3);mesh_value_release(a);mesh_value_release(z);mesh_value_release(pair[0]);mesh_value_release(pair[1]);
    MeshDynamicsInput di={1000000,{1,2,3,4,4,7,7,7},1u<<4};v=import(c,"legacy.dynamics@1",&di,sizeof di);z=call(c,"S06","dynamics.summarize",&v,1,NULL,0,MESH_PRECISION_EXACT);MeshAttr horizon={.key="horizon",.kind=MESH_ATTR_U64,.as.u64=100};a=call(c,"S06","dynamics.event_count",&z,1,&horizon,1,MESH_PRECISION_EXACT);text_is(c,a,"5*2^1000000");mesh_value_release(a);horizon.as.u64=0;a=call(c,"S06","dynamics.event_count",&z,1,&horizon,1,MESH_PRECISION_EXACT);text_is(c,a,"0");assert(mesh_value_get_i64(c,a,&count)==MESH_OK && count==0);mesh_value_release(a);mesh_value_release(z);mesh_value_release(v);
    di.free_bits=UINT64_MAX;
    v=import(c,"legacy.dynamics@1",&di,sizeof di);
    MeshValueInfo info; assert(mesh_value_describe(v,&info)==MESH_OK);
    assert(!info.logical_axis_count_known && info.logical_axis_count==UINT64_MAX);
    z=call(c,"S06","dynamics.summarize",&v,1,NULL,0,MESH_PRECISION_EXACT);
    assert(mesh_value_describe(z,&info)==MESH_OK && !info.logical_axis_count_known);
    mesh_value_release(z);mesh_value_release(v);
    assert(mesh_context_destroy(c)==MESH_OK);

    /* A valid one-group input cannot start its scan or conversion unless the
     * full conservative import allowance is available. */
    MeshConfig limited = mesh_config_default();
    limited.budget.work_units = 256 + 512 + 256 - 1;
    assert(mesh_context_create(&limited, &c) == MESH_OK);
    MeshValue *unchanged = NULL;
    assert(mesh_value_import(c, "legacy.fp_groups@1", &m, sizeof m, &unchanged) == MESH_BUDGET);
    assert(unchanged == NULL);
    assert(mesh_context_usage(c).charged_work == 256);
    assert(mesh_context_destroy(c) == MESH_OK);
    puts("api specialists: ok");return 0;
}
