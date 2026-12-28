#include <mesh/mesh.h>
#include <mesh/formats/symbolic.h>
#include <mesh/formats/discrete.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *import_symbolic(MeshContext *ctx, const char *format, const MeshSymbolicInput *input)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, format, input, sizeof *input, &value) == MESH_OK);
    return value;
}

static MeshValue *invoke(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                         const MeshValue *const *operands, size_t count, const MeshPolicy *policy)
{
    MeshValue *result = NULL;
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, operands, count, policy, &result);
    if (status != MESH_OK)
        fprintf(stderr, "%s %s: %s (%s), work=%zu\n", implementation, request->operation_id,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message, mesh_context_usage(ctx).charged_work);
    assert(status == MESH_OK);
    return result;
}

static MeshValue *pinned_point(MeshContext *ctx, const char *implementation, const MeshValue *value,
                               const uint64_t *point, size_t count, const MeshPolicy *policy)
{
    const MeshAttr indices = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, count}};
    const MeshRequest request = {"function.evaluate", &indices, 1};
    const MeshValue *args[] = {value};
    return invoke(ctx, implementation, &request, args, 1, policy);
}

static void rejected(MeshContext *ctx, const char *implementation, const MeshRequest *request,
                     const MeshValue *const *args, size_t count, const MeshPolicy *policy,
                     MeshValue *sentinel, MeshApiStatus expected)
{
    MeshValue *result = sentinel;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, implementation, request, args, count, policy, &result);
    if (status != expected)
        fprintf(stderr, "%s expected %s, got %s\n", implementation, mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected && result == sentinel);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
}

static int64_t eval_point(MeshContext *ctx, const MeshValue *f, const uint64_t *point, size_t n)
{
    MeshAttr attr = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, n}};
    MeshRequest req = {"function.evaluate", &attr, 1};
    const MeshValue *in[] = {f};
    MeshValue *result = NULL;
    int64_t got = 0;
    MeshApiStatus status = mesh_call(ctx, &req, in, 1, NULL, &result);
    if (status != MESH_OK) {
        MeshValueInfo info;
        mesh_value_describe(f, &info);
        fprintf(stderr, "eval %s: %d\n", info.format_id, status);
    }
    assert(status == MESH_OK);
    assert(mesh_value_get_i64(ctx, result, &got) == MESH_OK);
    mesh_value_release(result);
    return got;
}

static int64_t eval(MeshContext *ctx, const MeshValue *f, uint64_t x, uint64_t y)
{
    const uint64_t point[] = {x, y};
    return eval_point(ctx, f, point, 2);
}

static MeshValue *call_unary(MeshContext *ctx, const MeshValue *value, const char *specialist,
                             const char *operation)
{
    const MeshRequest request = {.operation_id = operation};
    const MeshValue *inputs[] = {value};
    return invoke(ctx, specialist, &request, inputs, 1, NULL);
}

static void expect_canonical(MeshContext *ctx, const MeshValue *value, const char *expected)
{
    MeshBlob text = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &text) == MESH_OK);
    assert(!strcmp(text.data, expected));
    mesh_blob_release(ctx, &text);
}

static void expect_fraction(MeshContext *ctx, MeshValue *value, int64_t numerator, int64_t denominator)
{
    int64_t a = numerator < 0 ? -numerator : numerator, b = denominator;
    while (b) {
        int64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    numerator /= a;
    denominator /= a;
    char expected[64];
    if (denominator == 1)
        snprintf(expected, sizeof expected, "%" PRId64, numerator);
    else
        snprintf(expected, sizeof expected, "%" PRId64 "/%" PRId64, numerator, denominator);
    expect_canonical(ctx, value, expected);
    mesh_value_release(value);
}

static int64_t monomial_value(uint64_t point, const uint64_t *supports, const int64_t *coefficients, size_t count)
{
    int64_t value = 0;
    for (size_t i = 0; i < count; ++i)
        if ((point & supports[i]) == supports[i])
            value += coefficients[i];
    return value;
}

static int64_t character(uint64_t support, uint64_t point)
{
    int64_t sign = 1;
    for (uint64_t bits = support & point; bits; bits &= bits - 1)
        sign = -sign;
    return sign;
}

static void unpack(uint64_t word, uint64_t *point, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        point[i] = (word >> i) & 1;
}

#include "symbolic/rational_and_interval.inc"
#include "symbolic/bridges.inc"
#include "symbolic/faults_and_widths.inc"
#include "symbolic/walsh.inc"
#include "symbolic/budgets.inc"
#include "symbolic/wide_products.inc"
#include "symbolic/degree_and_conversion.inc"

int main(void)
{
    check_degree_roundtrips();
    check_bridge_denominator_signature();
    check_multilimb_bridge_chain();
    check_multilimb_bridge_plan();
    check_bridge_degree_overflow();
    check_wide_products();
    check_multilimb_support_product();
    check_high_degree_multilimb_product();
    check_fixed_width_symbolic();
    check_walsh_alternate_domains();
    check_routed_polynomial_and_bridges();
    symbolic_resource_matrix();
    check_symbolic_bridge_plan_rollback();
    rational_mixed_degree();
    gf2_polynomial();
    sparse_expectation_bound();
    walsh_inner_bound();
    interval_walsh();
    rational_inverse_and_conversion();
    multiword_bridges_and_malformed();
    wide_bridge_caps();
    check_wide_symbolic_bridges();
    check_bridge_candidate_replay();
    symbolic_fault_sweeps();
    check_rectangular_walsh_pullback();
    check_multiword_walsh_pullback();
    check_walsh_merge_width();
    check_signed_conversions();
    check_zero_axis_conversions();
    check_expansion_caps();
    MeshContext *ctx = NULL;
    MeshValue *f = NULL, *g = NULL, *sum = NULL, *prod = NULL, *deriv = NULL;
    uint64_t ids[] = {0, 1}, masks[] = {2, 3};
    uint32_t two = 2, three = 3;
    MeshNumberInput coeffs[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &two}}};
    MeshSymbolicInput input = {2, 2, ids, masks, coeffs, MESH_DOMAIN_Z};
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &input, sizeof input, &f) == MESH_OK);
    assert(eval(ctx, f, 0, 0) == 0 && eval(ctx, f, 0, 1) == 3 && eval(ctx, f, 1, 1) == 5);
    const MeshValue *both[] = {f, f};
    MeshRequest add = {"function.add", NULL, 0}, mul = {"function.multiply", NULL, 0};
    assert(mesh_call(ctx, &add, both, 2, NULL, &sum) == MESH_OK);
    assert(mesh_call(ctx, &mul, both, 2, NULL, &prod) == MESH_OK);
    assert(eval(ctx, sum, 1, 1) == 10 && eval(ctx, prod, 0, 1) == 9 && eval(ctx, prod, 1, 1) == 25);
    MeshAttr axis = {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshRequest partial = {"calculus.partial", &axis, 1};
    const MeshValue *single[] = {f};
    assert(mesh_call(ctx, &partial, single, 1, NULL, &deriv) == MESH_OK);
    assert(eval(ctx, deriv, 0, 0) == 0 && eval(ctx, deriv, 0, 1) == 2);
    MeshValue *cp = NULL;
    MeshRequest to_cp = {"convert.cp", NULL, 0};
    assert(mesh_call(ctx, &to_cp, single, 1, NULL, &cp) == MESH_OK);
    for (uint64_t x = 0; x < 2; x++)
        for (uint64_t y = 0; y < 2; y++)
            assert(eval(ctx, cp, x, y) == eval(ctx, f, x, y));
    mesh_value_release(cp);
    MeshValue *spectrum = NULL, *roundtrip = NULL;
    MeshRequest to_w = {"convert.walsh", NULL, 0}, to_p = {"convert.polynomial_boolean", NULL, 0};
    MeshApiStatus check = mesh_call(ctx, &to_w, single, 1, NULL, &spectrum);
    if (check != MESH_OK) {
        MeshDiagnostic diag = mesh_context_diagnostic(ctx);
        fprintf(stderr, "convert: %d %s\n", check, diag.message);
    }
    assert(check == MESH_OK);
    const MeshValue *sp[] = {spectrum};
    assert(mesh_call(ctx, &to_p, sp, 1, NULL, &roundtrip) == MESH_OK);
    for (uint64_t x = 0; x < 2; x++)
        for (uint64_t y = 0; y < 2; y++)
            assert(eval(ctx, roundtrip, x, y) == eval(ctx, f, x, y));
    mesh_value_release(roundtrip);
    mesh_value_release(spectrum);
    uint64_t ns[] = {1, 1}, ds[] = {2, 2};
    MeshAttr ps[] = {{.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ns, 2}},
                     {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ds, 2}}};
    MeshRequest expectation = {"distribution.expectation", ps, 2};
    MeshValue *mean = NULL;
    int64_t value = 0;
    assert(mesh_call(ctx, &expectation, single, 1, NULL, &mean) == MESH_OK);
    assert(mesh_value_get_i64(ctx, mean, &value) == MESH_OK && value == 2);
    mesh_value_release(mean);
    uint64_t zero[] = {0, 0}, one[] = {2, 2}, denominators[] = {1, 1};
    MeshAttr box[] = {
        {.key = "lower_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {zero, 2}},
        {.key = "lower_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, 2}},
        {.key = "upper_numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {one, 2}},
        {.key = "upper_denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {denominators, 2}}};
    MeshRequest integral = {"calculus.box_integral", box, 4};
    MeshValue *area = NULL;
    assert(mesh_call(ctx, &integral, single, 1, NULL, &area) == MESH_OK);
    assert(mesh_value_get_i64(ctx, area, &value) == MESH_OK && value == 2);
    mesh_value_release(area);
    uint64_t wm[] = {0, 1};
    MeshNumberInput wc[] = {{.numerator = {1, 1, &three}}, {.numerator = {1, 1, &two}}};
    MeshSymbolicInput walsh = {2, 2, ids, wm, wc, MESH_DOMAIN_Z};
    assert(mesh_value_import(ctx, "function.walsh@1", &walsh, sizeof walsh, &g) == MESH_OK);
    assert(eval(ctx, g, 0, 1) == 5 && eval(ctx, g, 1, 1) == 1);
    const MeshValue *wg[] = {g, g};
    MeshValue *wt = NULL, *wmn = NULL, *wl = NULL, *wp = NULL;
    MeshRequest wsum = {"function.sum", NULL, 0}, inner = {"function.inner_mean", NULL, 0},
                lap = {"spectral.hypercube_laplacian", NULL, 0};
    assert(mesh_call_specialist(ctx, "S24.walsh.sum.v1", &wsum, wg, 1, NULL, &wt) == MESH_OK);
    assert(mesh_value_get_i64(ctx, wt, &value) == MESH_OK && value == 12);
    assert(mesh_call_specialist(ctx, "S24.walsh.inner_mean.v1", &inner, wg, 2, NULL, &wmn) == MESH_OK);
    assert(mesh_value_get_i64(ctx, wmn, &value) == MESH_OK && value == 13);
    assert(mesh_call_specialist(ctx, "S24.walsh.laplacian.v1", &lap, wg, 1, NULL, &wl) == MESH_OK);
    assert(eval(ctx, wl, 0, 1) == 4 && eval(ctx, wl, 1, 1) == -4);
    assert(mesh_call_specialist(ctx, "S24.walsh.multiply.v1", &mul, wg, 2, NULL, &wp) == MESH_OK);
    assert(eval(ctx, wp, 0, 1) == 25 && eval(ctx, wp, 1, 1) == 1);
    mesh_value_release(wp);
    mesh_value_release(wl);
    mesh_value_release(wmn);
    mesh_value_release(wt);
    uint64_t matrix[] = {2, 1}, bias[] = {1};
    MeshAffineGF2Input affine = {2, 2, ids, ids, matrix, bias};
    MeshValue *map = NULL, *pulled = NULL;
    assert(mesh_value_import(ctx, "bool.affine@1", &affine, sizeof affine, &map) == MESH_OK);
    const MeshValue *pullin[] = {g, map};
    MeshRequest pull = {"function.pullback", NULL, 0};
    assert(mesh_call(ctx, &pull, pullin, 2, NULL, &pulled) == MESH_OK);
    for (uint64_t x = 0; x < 2; x++)
        for (uint64_t y = 0; y < 2; y++)
            assert(eval(ctx, pulled, x, y) == eval(ctx, g, y ^ 1, x));
    mesh_value_release(pulled);
    mesh_value_release(map);
    uint64_t single_mask[] = {1};
    MeshNumberInput single_coeff[] = {{.numerator = {1, 1, &two}}};
    MeshSymbolicInput qin = {2, 1, ids, single_mask, single_coeff, MESH_DOMAIN_Q};
    MeshValue *q = NULL, *inv = NULL, *noised = NULL;
    assert(mesh_value_import(ctx, "function.walsh@1", &qin, sizeof qin, &q) == MESH_OK);
    const MeshValue *qi[] = {q};
    MeshRequest inverse = {"spectral.hypercube_inverse", NULL, 0};
    assert(mesh_call_specialist(ctx, "S24.walsh.inverse.v1", &inverse, qi, 1, NULL, &inv) == MESH_OK);
    assert(eval(ctx, inv, 0, 0) == 1 && eval(ctx, inv, 1, 0) == -1);
    MeshAttr rho[] = {{.key = "numerator", .kind = MESH_ATTR_I64, .as.i64 = 1},
                      {.key = "denominator", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    MeshRequest noise = {"spectral.noise", rho, 2};
    check = mesh_call_specialist(ctx, "S24.walsh.noise.v1", &noise, qi, 1, NULL, &noised);
    if (check != MESH_OK)
        fprintf(stderr, "noise: %d\n", check);
    assert(check == MESH_OK);
    assert(eval(ctx, noised, 0, 0) == 1 && eval(ctx, noised, 1, 0) == -1);
    mesh_value_release(noised);
    mesh_value_release(inv);
    mesh_value_release(q);
    MeshNumberInput ic[] = {{.interval = {2.0, 2.0}}};
    MeshSymbolicInput interval = {2, 1, ids, single_mask, ic, MESH_DOMAIN_INTERVAL};
    MeshValue *iv = NULL, *ir = NULL;
    assert(mesh_value_import(ctx, "function.walsh@1", &interval, sizeof interval, &iv) == MESH_OK);
    const uint64_t ip[] = {1, 0};
    MeshAttr ia = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {ip, 2}};
    MeshRequest ie = {"function.evaluate", &ia, 1};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshValue *ivi[] = {iv};
    MeshInterval result;
    assert(mesh_call(ctx, &ie, ivi, 1, &enclosed, &ir) == MESH_OK);
    assert(mesh_value_get_interval(ctx, ir, &result) == MESH_OK && result.lower <= -2 &&
           result.upper >= -2);
    mesh_value_release(ir);
    mesh_value_release(iv);
    MeshSymbolicInput qdc = {2, 2, ids, wm, wc, MESH_DOMAIN_Q};
    MeshValue *dc = NULL, *bad = NULL;
    assert(mesh_value_import(ctx, "function.walsh@1", &qdc, sizeof qdc, &dc) == MESH_OK);
    const MeshValue *dci[] = {dc};
    assert(mesh_call(ctx, &inverse, dci, 1, NULL, &bad) != MESH_OK && bad == NULL);
    mesh_value_release(dc);
    uint64_t dup[] = {1, 1};
    MeshSymbolicInput invalid = {2, 2, ids, dup, wc, MESH_DOMAIN_Z};
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &invalid, sizeof invalid, &bad) ==
           MESH_INVALID);
    ds[0] = 0;
    assert(mesh_call(ctx, &expectation, single, 1, NULL, &bad) != MESH_OK && bad == NULL);
    ds[0] = 2;
    mesh_value_release(g);
    mesh_value_release(deriv);
    mesh_value_release(prod);
    mesh_value_release(sum);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
