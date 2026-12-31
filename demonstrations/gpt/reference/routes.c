/* Exact alternatives for the projected, two-key attention score.
 * Standalone C11 regression test. See specification/routes.md. */
#include <mesh/formats/blocks.h>
#include <mesh/formats/expression.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#include <stdio.h>
#include <string.h>

#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))
#define CP "function.cp@1"
#define TT "function.tt@1"
#define KR "linear.kronecker_sum@1"
#define MPO "linear.mpo@1"
#define VEC "vector.number@1"
#define RAT "scalar.rational@1"

static const uint64_t axes[] = {11, 17}, dims[] = {2, 2};
static const int query[] = {1, -1, 1, -2};       /* u then v */
static const int keys[] = {1, 2, 1, 1, 1, 2, 2, -2}; /* x,y0 then x,y1 */
static const int weights[] = {1, 2, 0, 2, 1, 2, -1, -2, /* A then B */
                              1, 0, 0, 1, 1, 0, 0, 1}; /* optional residual */

typedef struct {
    int q[4], k[4], w[16], wk[4], wtq[4], wtwk[4], raw, tied;
} Dense;

/* Independent Cartesian oracle. Compose by two successive full matvecs.
 * All fixture intermediates fit int, including the residual test. */
static Dense expand(const int *k, size_t terms, bool residual)
{
    Dense d = {0};
    for (int i = 0; i < 4; ++i) {
        d.q[i] = query[i/2] * query[2+i%2];
        for (size_t t = 0; t < terms; ++t)
            d.k[i] += k[4*t+i/2] * k[4*t+2+i%2];
        for (int j = 0; j < 4; ++j)
            d.w[4*i+j] = weights[2*(i/2)+j/2] * weights[4+2*(i%2)+j%2]
                       + (residual && i == j);
    }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            d.wk[i] += d.w[4*i+j] * d.k[j];
            d.wtq[j] += d.w[4*i+j] * d.q[i];
        }
    for (int i = 0; i < 4; ++i) {
        d.raw += d.q[i] * d.wk[i];
        for (int j = 0; j < 4; ++j)
            d.wtwk[j] += d.w[4*i+j] * d.wk[i];
    }
    for (int i = 0; i < 4; ++i)
        d.tied += d.q[i] * d.wtwk[i];
    return d;
}

/* One serial context per experiment. An owned result survives until its
 * enclosing mark is unwound, also on early return from a failed check. */
typedef struct {
    MeshContext *ctx;
    MeshGraph *graph;
    MeshPlan *plan;
    MeshValue *owned[48];
    size_t count;
} Run;

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "%s:%d failed %s\n", __FILE__, __LINE__, #test); \
    return false; } } while (0)

#define OK(expr) do { MeshApiStatus rc_ = (expr); if (rc_ != MESH_OK) { \
    MeshDiagnostic diag_ = mesh_context_diagnostic(r->ctx); \
    fprintf(stderr, "%s:%d %s returned %s (%s)\n", __FILE__, __LINE__, #expr, \
            mesh_status_string(rc_), diag_.message ? diag_.message : ""); \
    return false; } } while (0)

static void release_to(Run *r, size_t mark)
{
    while (r->count > mark)
        mesh_value_release(r->owned[--r->count]);
}

static bool keep(Run *r, MeshValue *v, const char *format)
{
    if (r->count == LENGTH(r->owned)) {
        mesh_value_release(v);
        return false;
    }
    r->owned[r->count++] = v;
    MeshValueInfo info;
    OK(mesh_value_describe(v, &info));
    CHECK(!strcmp(info.format_id, format) && info.domain == MESH_DOMAIN_Q &&
          info.guarantee == MESH_PRECISION_EXACT);
    return true;
}

static bool bound(Run *r, MeshValue *v, size_t rank)
{
    MeshValueInfo info;
    OK(mesh_value_describe(v, &info));
    CHECK(info.bounds_known && info.rank_upper == rank);
    return true;
}

/* All descriptor numerators in this fixed fixture are in [-4,4].
 * The borrowed limbs outlive every import. */
static MeshNumberInput number(int x)
{
    static const uint32_t magnitude[] = {0, 1, 2, 3, 4};
    return (MeshNumberInput){.numerator = {(x > 0) - (x < 0), x != 0,
                            x ? magnitude + (x < 0 ? -x : x) : NULL}};
}

#define IMPORT(fmt, desc, out) do { \
    OK(mesh_value_import(r->ctx, fmt, &(desc), sizeof(desc), &(out))); \
    CHECK(keep(r, out, fmt)); } while (0)

static bool factors(Run *r, const int *x, size_t terms, MeshValue **out)
{
    MeshNumberInput cells[8];
    CHECK(terms == 1 || terms == 2);
    for (size_t i = 0; i < 4*terms; ++i)
        cells[i] = number(x[i]);
    MeshCpInput input = {MESH_DOMAIN_Q, axes, dims, 2, terms, cells, 4*terms};
    IMPORT(CP, input, *out);
    return true;
}

static bool operator_input(Run *r, size_t terms, MeshValue **out)
{
    MeshNumberInput cells[16];
    CHECK(terms == 1 || terms == 2);
    for (size_t i = 0; i < 8*terms; ++i)
        cells[i] = number(weights[i]);
    MeshKroneckerInput input = {MESH_DOMAIN_Q, axes, axes, dims, dims, 2, terms, cells, 8*terms};
    IMPORT(KR, input, *out);
    return true;
}

/* Full implementation pins prohibit substitution or silent conversion.
 * Only explicit vector/tile consumers need materialized routes here. */
static bool call(Run *r, const char *id, MeshRequest req, const MeshValue *const *args,
                 size_t n, const char *format, MeshValue **out)
{
    MeshPolicy policy = mesh_policy_default();
    if (!strncmp(id, "S49.", 4) || !strncmp(id, "mesh.vector.", 12)) {
        policy.allow_dense = true;
        policy.compact_only = false;
    }
    MeshApiStatus rc = mesh_call_specialist(r->ctx, id, &req, args, n, &policy, out);
    if (rc != MESH_OK)
        fprintf(stderr, "%s %s\n", id, req.operation_id);
    OK(rc);
    CHECK(keep(r, *out, format));
    if (strcmp(id, "mesh.vector.entry.v1")) {
        MeshValueInfo info;
        OK(mesh_value_describe(*out, &info));
        printf("  %s -> %s Q exact rank<=%zu terms<=%zu stored=%zu\n",
               id, info.format_id, info.rank_upper, info.terms_upper, info.stored_bytes);
    }
    return true;
}

#define CALL(id, op, fmt, out, ...) do { \
    const MeshValue *args_[] = {__VA_ARGS__}; \
    CHECK(call(r, id, (MeshRequest){.operation_id = op}, args_, LENGTH(args_), fmt, &(out))); \
    } while (0)

/* Half units avoid an approximate conversion of the scaled logits. */
static bool half(Run *r, MeshValue *value, int twice)
{
    char expected[32];
    if (twice % 2)
        snprintf(expected, sizeof expected, "%d/2", twice);
    else
        snprintf(expected, sizeof expected, "%d", twice/2);
    MeshBlob text = {0};
    OK(mesh_value_export(r->ctx, value, "text/canonical", NULL, 0, &text));
    bool match = text.size == strlen(expected) && !memcmp(text.data, expected, text.size);
    if (!match)
        fprintf(stderr, "expected %s found %.*s\n", expected, (int)text.size, (char *)text.data);
    mesh_blob_release(r->ctx, &text);
    return match;
}

static bool entries(Run *r, MeshValue *v, const int *expected, size_t n, int scale)
{
    size_t mark = r->count;
    for (size_t i = 0; i < n; ++i) {
        MeshValue *entry;
        MeshAttr at = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        CHECK(call(r, "mesh.vector.entry.v1", (MeshRequest){"vector.entry", &at, 1},
                   (const MeshValue *[]){v}, 1, RAT, &entry));
        CHECK(half(r, entry, scale*expected[i]));
        release_to(r, mark);
    }
    return true;
}

static bool tile(Run *r, MeshValue *v, bool tt, const int *expected, MeshValue **out)
{
    const uint64_t start[2] = {0, 0};
    MeshAttr attrs[] = {
        {.key = "starts", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {start, 2}},
        {.key = "sizes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {dims, 2}}
    };
    const char *id = tt ? "S49.field.tt.tile.v1" : "S49.field.cp.tile.v1";
    CHECK(call(r, id, (MeshRequest){"field.materialize_tile", attrs, 2},
               (const MeshValue *[]){v}, 1, VEC, out));
    return entries(r, *out, expected, 4, 2);
}

/* A selected-channel diagnostic. Deliberately request the channels in
 * reverse, noncontiguous coordinate order and check the returned order. */
static bool samples(Run *r, MeshValue *v, bool tt, const int *expected)
{
    const uint64_t points[] = {1, 1, 0, 0};
    const int picked[] = {expected[3], expected[0]};
    MeshAttr attrs[] = {
        {.key = "points", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {points, 4}},
        {.key = "count", .kind = MESH_ATTR_U64, .as.u64 = 2}
    };
    MeshValue *out;
    size_t mark = r->count;
    const char *id = tt ? "S49.field.tt.sample.v1" : "S49.field.cp.sample_points.v1";
    CHECK(call(r, id, (MeshRequest){"field.sample_points", attrs, 2},
               (const MeshValue *[]){v}, 1, VEC, &out));
    CHECK(entries(r, out, picked, 2, 2));
    release_to(r, mark);
    return true;
}

/* Compare the two exact formulations at each key. Read back all four
 * coordinates, including adjoints and the composed projection. */
static bool tensor_routes(Run *r)
{
    MeshValue *q, *w, *tq, *m, *wt, *wtq, *gram, *view;
    Dense d = expand(keys, 1, false);
    CHECK(factors(r, query, 1, &q) && operator_input(r, 1, &w));
    CALL("S17.kronecker.transpose.v1", "linear.transpose", KR, wt, w);
    CALL("S17.kronecker.apply.v1", "linear.apply", CP, wtq, wt, q);
    CHECK(tile(r, wtq, false, d.wtq, &view));
    CALL("S17.kronecker.compose.v1", "linear.compose", KR, gram, wt, w);
    CALL("B05.cp_to_tt.v1", "convert.tt", TT, tq, q);
    CALL("B06.kronecker_to_mpo.v1", "convert.mpo", MPO, m, w);
    CHECK(tile(r, tq, true, d.q, &view));
    for (int t = 0; t < 2; ++t) {
        size_t mark = r->count;
        MeshValue *k, *wk, *direct, *dot, *tk, *twk, *gk;
        d = expand(keys+4*t, 1, false);
        CHECK(factors(r, keys+4*t, 1, &k));
        CALL("S17.kronecker.apply.v1", "linear.apply", CP, wk, w, k);
        CHECK(samples(r, wk, false, d.wk));
        CHECK(tile(r, wk, false, d.wk, &view));
        CALL("S15.cp.contract.v1", "function.contract", RAT, dot, q, wk);
        CHECK(half(r, dot, 2*d.raw));
        CALL("S17.kronecker.contract_applied.v1", "linear.contract_applied", RAT, direct, q, w, k);
        CHECK(half(r, direct, 2*d.raw));
        CALL("S15.cp.contract.v1", "function.contract", RAT, dot, wtq, k);
        CHECK(half(r, dot, 2*d.raw));
        CALL("S17.kronecker.apply.v1", "linear.apply", CP, gk, gram, k);
        CHECK(tile(r, gk, false, d.wtwk, &view));
        CALL("S15.cp.contract.v1", "function.contract", RAT, dot, q, gk);
        CHECK(half(r, dot, 2*d.tied));
        CALL("B05.cp_to_tt.v1", "convert.tt", TT, tk, k);
        CHECK(tile(r, tk, true, d.k, &view));
        CALL("S19.mpo.apply.v1", "linear.apply", TT, twk, m, tk);
        CHECK(samples(r, twk, true, d.wk));
        CHECK(tile(r, twk, true, d.wk, &view));
        CALL("S18.tt.contract.v1", "function.contract", RAT, dot, tq, twk);
        CHECK(half(r, dot, 2*d.raw));
        CALL("S19.mpo.contract_applied.v1", "linear.contract_applied", RAT, direct, tq, m, tk);
        CHECK(half(r, direct, 2*d.raw));
        int64_t twice;
        OK(mesh_value_get_i64(r->ctx, direct, &twice));
        CHECK(twice == (t ? -6 : 9));
        printf("  key=%d score=%.1f tied_score=%.1f\n", t, twice/2.0, d.tied/2.0);
        release_to(r, mark);
    }
    return true;
}

static bool low_rank(Run *r, MeshValue **out)
{
    /* B = b c^T, so (A tensor b)(I tensor c)^T = W. */
    const int b[] = {1, -1}, c[] = {1, 2};
    MeshNumberInput u[8], v[8];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 2; ++j) {
            u[2*i+j] = number(weights[2*(i/2)+j] * b[i%2]);
            v[2*i+j] = number((i/2 == j) * c[i%2]);
        }
    MeshLowRankInput input = {MESH_DOMAIN_Q, 4, 4, 2, u, v, 8, 8};
    IMPORT("linear.low_rank@1", input, *out);
    return true;
}

static bool blocks(Run *r, const int *w, MeshValue **out)
{
    /* V W U = diag(B,2B). Corrupt the inverse and require refusal before
     * passing the same descriptor with the valid inverse. */
    MeshNumberInput a[16], u[16], v[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            int shift = j == i+2 ? 2 : 0;
            a[4*i+j] = number(w[4*i+j]);
            u[4*i+j] = number((i == j) + shift);
            v[4*i+j] = number((i == j) - shift);
        }
    const size_t offsets[] = {0, 2, 4};
    MeshBlocksInput input = {4, a, u, v, 16, offsets, 3};
    MeshValue *bad = NULL;
    v[0] = number(0);
    MeshApiStatus rc = mesh_value_import(r->ctx, "linear.blocks@1", &input, sizeof input, &bad);
    mesh_value_release(bad);
    CHECK(rc == MESH_GUARANTEE && !bad);
    v[0] = number(1);
    IMPORT("linear.blocks@1", input, *out);
    puts("  bad inverse rejected, corrected block certificate admitted");
    return true;
}

static bool vector_routes(Run *r)
{
    Dense d = expand(keys, 1, false);
    MeshValue *l, *b, *q, *vq;
    CHECK(low_rank(r, &l) && blocks(r, d.w, &b));
    CHECK(factors(r, query, 1, &q) && tile(r, q, false, d.q, &vq));
    for (int t = 0; t < 2; ++t) {
        size_t mark = r->count;
        MeshValue *k, *vk, *y, *dot;
        d = expand(keys+4*t, 1, false);
        CHECK(factors(r, keys+4*t, 1, &k) && tile(r, k, false, d.k, &vk));
        CALL("S20.low_rank.apply.v1", "linear.apply", VEC, y, l, vk);
        CHECK(entries(r, y, d.wk, 4, 2));
        CALL("mesh.vector.contract.v1", "function.contract", RAT, dot, vq, y);
        CHECK(half(r, dot, 2*d.raw));
        CALL("S64.blocks.apply.v1", "linear.block_apply", VEC, y, b, vk);
        CHECK(entries(r, y, d.wk, 4, 2));
        CALL("mesh.vector.contract.v1", "function.contract", RAT, dot, vq, y);
        CHECK(half(r, dot, 2*d.raw));
        release_to(r, mark);
    }
    return true;
}

/* Retaining both terms in I + W and k0 + k1 exposes bond growth. */
static bool growth(Run *r, bool limited)
{
    Dense d = expand(keys, 2, true);
    MeshValue *w, *k, *m, *tk, *mt, *g, *out, *view;
    CHECK(operator_input(r, 2, &w) && factors(r, keys, 2, &k));
    CALL("B05.cp_to_tt.v1", "convert.tt", TT, tk, k);
    CALL("B06.kronecker_to_mpo.v1", "convert.mpo", MPO, m, w);
    CHECK(bound(r, m, 2) && bound(r, tk, 2));
    CALL("S19.mpo.transpose.v1", "linear.transpose", MPO, mt, m);
    CALL("S19.mpo.compose.v1", "linear.compose", MPO, g, mt, m);
    CHECK(bound(r, g, 4));
    if (limited) {
        const MeshRequest req = {.operation_id = "linear.apply"};
        out = NULL;
        MeshAccounting before = mesh_context_usage(r->ctx);
        MeshApiStatus rc = mesh_call_specialist(r->ctx, "S19.mpo.apply.v1", &req,
            (const MeshValue *[]){g, tk}, 2, NULL, &out);
        mesh_value_release(out);
        CHECK(rc == MESH_BUDGET && !out);
        CHECK(mesh_context_usage(r->ctx).live_bytes == before.live_bytes);
        puts("  rank cap 4 refused rank 8 image, retrying with direct score");
    } else {
        CALL("S19.mpo.apply.v1", "linear.apply", TT, out, g, tk);
        CHECK(bound(r, out, 8) && tile(r, out, true, d.wtwk, &view));
    }
    MeshValue *q, *tq, *dot;
    CHECK(factors(r, query, 1, &q));
    CALL("B05.cp_to_tt.v1", "convert.tt", TT, tq, q);
    CALL("S19.mpo.contract_applied.v1", "linear.contract_applied", RAT, dot, tq, g, tk);
    CHECK(half(r, dot, 2*d.tied));
    printf("  residual tied score=%.1f\n", d.tied/2.0);
    return true;
}

static bool growth_open(Run *r) { return growth(r, false); }
static bool growth_capped(Run *r) { return growth(r, true); }

/* A single query at position one sees two keys. Both score products
 * depend on the same alpha node. No input-dependent division is used. */
static bool score_dag(Run *r, MeshValue **dag)
{
    MeshExpressionNode nodes[46];
    size_t n = 0, form[3] = {0};
    for (size_t i = 0; i < 8; ++i)
        nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_INPUT, .slot = i};
    for (size_t h = 0; h < 3; ++h) {
        const int *left = h ? query+2 : query;
        const int *right = h ? keys+4*(h-1)+2 : keys;
        for (size_t i = 0; i < 4; ++i) {
            size_t c = n;
            nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_CONSTANT,
                .constant = number(left[i/2]*right[i%2])};
            size_t product = n;
            nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_MULTIPLY,
                .left = (h ? 4 : 0)+i, .right = c};
            if (i)
                nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_ADD,
                    .left = form[h], .right = product};
            form[h] = n-1;
        }
    }
    size_t first = n;
    for (size_t i = 1; i <= 2; ++i)
        nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_MULTIPLY,
            .left = form[0], .right = form[i]};
    nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_SUBTRACT,
        .left = first+1, .right = first};
    nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_CONSTANT, .constant = number(2)};
    nodes[n++] = (MeshExpressionNode){.op = MESH_EXPR_DIVIDE, .left = first+2, .right = first+3};
    CHECK(n == LENGTH(nodes));
    MeshExpressionInput expr = {MESH_DOMAIN_Q, 8, n, n-1, NULL, nodes};
    IMPORT("expression.dag@1", expr, *dag);
    return true;
}

static bool vector8(Run *r, const int *x, MeshValue **out)
{
    MeshNumberInput cells[8];
    for (int i = 0; i < 8; ++i)
        cells[i] = number(x[i]);
    MeshNumericVectorInput input = {MESH_DOMAIN_Q, 8, NULL, cells};
    IMPORT(VEC, input, *out);
    return true;
}

static bool derivatives(Run *r)
{
    const int direction[] = {1, 1, -1, 1, 2, -1, 1, 1};
    MeshValue *dag, *dir;
    CHECK(score_dag(r, &dag) && vector8(r, direction, &dir));
    Dense d0 = expand(keys, 1, false), d1 = expand(keys+4, 1, false);
    for (int zero = 0; zero <= 1; ++zero) {
        int point[8], grad[8] = {0}, hv[8] = {0}, gap = 0, tangent = 0;
        memcpy(point, weights, sizeof point);
        if (zero)
            point[0] = 0;  /* u^T A x = 0 but d(score gap)/dA00 is nonzero. */
        /* Cartesian oracle, differentiating each W[i,j] separately.
         * All quantities here are twice the scaled mathematical results. */
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) {
                int a = 2*(i/2)+j/2, b = 4+2*(i%2)+j%2;
                int z = d0.q[i]*(d1.k[j]-d0.k[j]);
                gap += z*point[a]*point[b];
                grad[a] += z*point[b];
                grad[b] += z*point[a];
                tangent += z*(point[a]*direction[b] + direction[a]*point[b]);
                hv[a] += z*direction[b];
                hv[b] += z*direction[a];
            }
        CHECK(gap == (zero ? 0 : d1.raw-d0.raw) && grad[0] == -15);
        size_t mark = r->count;
        MeshValue *p, *value, *pair, *part, *gradient, *dot, *hvp;
        CHECK(vector8(r, point, &p));
        CALL("S45.expression.evaluate.v1", "expression.evaluate", RAT, value, dag, p);
        CHECK(half(r, value, gap));
        CALL("S45.expression.forward.v1", "calculus.directional_derivative", "tuple@1",
             pair, dag, p, dir);
        size_t count;
        OK(mesh_tuple_size(pair, &count));
        CHECK(count == 2);
        for (size_t i = 0; i < 2; ++i) {
            OK(mesh_tuple_get(r->ctx, pair, i, &part));
            CHECK(keep(r, part, RAT) && half(r, part, i ? tangent : gap));
        }
        CALL("S46.expression.gradient.v1", "calculus.gradient", VEC, gradient, dag, p);
        CHECK(entries(r, gradient, grad, 8, 1));
        CALL("mesh.vector.contract.v1", "function.contract", RAT, dot, gradient, dir);
        CHECK(half(r, dot, tangent));
        CALL("S86.expression.hvp.v1", "calculus.hvp", VEC, hvp, dag, p, dir);
        CHECK(entries(r, hvp, hv, 8, 1));
        printf("  A00=%d gap=%.1f tangent=%.1f grad_A00=%.1f hvp_A00=%.1f\n",
               point[0], gap/2.0, tangent/2.0, grad[0]/2.0, hv[0]/2.0);
        release_to(r, mark);
    }
    return true;
}

static bool contains(MeshBlob blob, const char *word)
{
    const char *data = blob.data;
    size_t len = strlen(word);
    for (size_t i = 0; i < blob.size && len <= blob.size-i; ++i)
        if (!memcmp(data+i, word, len))
            return true;
    return false;
}

static bool compile_score(Run *r, const MeshValue *const *in, bool observed)
{
    mesh_plan_release(r->plan);
    r->plan = NULL;
    size_t before = mesh_context_usage(r->ctx).charged_work;
    OK(mesh_plan_compile(r->ctx, r->graph, in, 3, NULL, &r->plan));
    CHECK(mesh_plan_output_count(r->plan) == 1u+observed);
    size_t after = mesh_context_usage(r->ctx).charged_work;
    MeshBlob text = {0};
    OK(mesh_plan_explain(r->ctx, r->plan, &text));
    bool fused = contains(text, "fusion=F02");
    bool expected = observed
        ? contains(text, "implementation=S17.kronecker.apply.v1") &&
          contains(text, "implementation=S15.cp.contract.v1") &&
          contains(text, "reason=intermediate_observed")
        : contains(text, "implementation=S17.kronecker.contract_applied.v1");
    printf("  compile=%zu explain=%zu\n", after-before,
           mesh_context_usage(r->ctx).charged_work-after);
    fwrite(text.data, 1, text.size, stdout);
    mesh_blob_release(r->ctx, &text);
    CHECK(fused == !observed && expected);
    return true;
}

static bool run_score(Run *r, const MeshValue *const *in, Dense d, bool observed)
{
    size_t mark = r->count;
    MeshValue *out[2] = {NULL, NULL}, *view;
    size_t work = mesh_context_usage(r->ctx).charged_work;
    OK(mesh_plan_run(r->ctx, r->plan, in, 3, out, 1u+observed));
    work = mesh_context_usage(r->ctx).charged_work-work;
    bool ok = keep(r, out[0], RAT);
    if (observed)
        ok = keep(r, out[1], CP) && ok;
    CHECK(ok && half(r, out[0], 2*d.raw));
    if (observed)
        CHECK(tile(r, out[1], false, d.wk, &view));
    printf("  run=%zu score=%.1f observed=%d\n", work, d.raw/2.0, observed);
    release_to(r, mark);
    return true;
}

static bool graph_routes(Run *r)
{
    MeshValue *q, *w, *k0, *k1, *sum;
    CHECK(factors(r, query, 1, &q) && operator_input(r, 1, &w));
    CHECK(factors(r, keys, 1, &k0) && factors(r, keys+4, 1, &k1));
    CHECK(factors(r, keys, 2, &sum));
    const MeshValue *in[] = {q, w, k0};
    MeshNodeId slots[3], roots[2];
    MeshRequest apply = {.operation_id = "linear.apply"};
    MeshRequest dot = {.operation_id = "function.contract"};
    OK(mesh_graph_create(r->ctx, &r->graph));
    for (size_t i = 0; i < 3; ++i)
        OK(mesh_graph_input(r->graph, i, &slots[i]));
    OK(mesh_graph_add(r->graph, &apply, slots+1, 2, &roots[1]));
    MeshNodeId operands[] = {slots[0], roots[1]};
    OK(mesh_graph_add(r->graph, &dot, operands, 2, &roots[0]));
    OK(mesh_graph_set_outputs(r->graph, roots, 1));
    CHECK(compile_score(r, in, false));
    CHECK(run_score(r, in, expand(keys, 1, false), false));
    in[2] = k1;
    CHECK(run_score(r, in, expand(keys+4, 1, false), false));
    /* A changed term count invalidates the original signature. */
    in[2] = sum;
    MeshValue *sentinel = q;
    MeshAccounting before = mesh_context_usage(r->ctx);
    MeshApiStatus rc = mesh_plan_run(r->ctx, r->plan, in, 3, &sentinel, 1);
    MeshAccounting after = mesh_context_usage(r->ctx);
    if (rc == MESH_OK)
        mesh_value_release(sentinel);
    CHECK(rc == MESH_STALE_PLAN && sentinel == q && after.live_bytes == before.live_bytes &&
          after.emitted_bytes == before.emitted_bytes);
    printf("  MESH_STALE_PLAN work=%zu, no output\n", after.charged_work-before.charged_work);
    CHECK(compile_score(r, in, false));
    CHECK(run_score(r, in, expand(keys, 2, false), false));
    /* Requiring Wk changes the requested observation and prevents F02. */
    OK(mesh_graph_set_outputs(r->graph, roots, 2));
    CHECK(compile_score(r, in, true));
    return run_score(r, in, expand(keys, 2, false), true);
}

static bool run_case(const char *name, bool (*test)(Run *), size_t max_rank)
{
    Run state = {0}, *r = &state;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 64u << 20;
    cfg.budget.output_bytes = 64u << 10;
    cfg.budget.work_units = UINT64_C(50000000000);
    cfg.budget.max_conversion_depth = 0;
    cfg.budget.max_rank = max_rank;
    OK(mesh_context_create(&cfg, &r->ctx));
    size_t base = mesh_context_usage(r->ctx).live_bytes;
    printf("%s max_rank=%zu\n", name, max_rank);
    bool passed = test(r);
    mesh_plan_release(r->plan);
    mesh_graph_release(r->graph);
    release_to(r, 0);
    MeshAccounting a = mesh_context_usage(r->ctx);
    printf("  %s work=%zu peak=%zu emitted=%zu live=%zu baseline=%zu\n",
           a.work_model, a.charged_work, a.peak_bytes, a.emitted_bytes, a.live_bytes, base);
    MeshApiStatus rc = mesh_context_destroy(r->ctx);
    CHECK(a.live_bytes == base && rc == MESH_OK);
    return passed;
}

int main(void)
{
    printf("G5 projected head routes, Mesh %s\n", mesh_version());
    if (!run_case("R1/R2 tensors", tensor_routes, 8) ||
        !run_case("R3/R4 vectors", vector_routes, 8) ||
        !run_case("R5 derivatives", derivatives, 8) ||
        !run_case("R6 graph", graph_routes, 8) ||
        !run_case("R7 residual", growth_open, 8) ||
        !run_case("R7 refusal", growth_capped, 4))
        return 1;
    puts("Projected head checks passed.");
    return 0;
}
