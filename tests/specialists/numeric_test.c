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
static MeshValue *import_modular_signal(MeshContext *ctx, const uint32_t *a, size_t n)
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

#include "numeric/linear_systems.inc"
#include "numeric/enclosures.inc"
#include "numeric/interpolation.inc"
#include "numeric/transforms.inc"
#include "numeric/bounds.inc"
#include "numeric/dense_comparisons.inc"
#include "numeric/faults.inc"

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
    MeshValue *x = import_modular_signal(ctx, a, 3), *y = import_modular_signal(ctx, b, 2), *z = NULL;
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
    MeshValue *lx = import_modular_signal(ctx, long_a, 17), *ly = import_modular_signal(ctx, long_b, 13), *lz = NULL;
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
