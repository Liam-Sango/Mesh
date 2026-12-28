/* S98. Exact cubic time jets and symmetric interval majorants for
 * autonomous polynomial systems on an infinity ball. */
#include "specialists/algebra/jet.h"
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q
enum { STRIDE = 5 };

static const MeshBuiltinRoute routes[] = {
    {"S98", "S98.taylor.advance.v1", "taylor.advance", 2, {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_taylor_module, false}
};

static MeshApiStatus plan_flow(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound, size_t *visits)
{
    (void)route;
    const MeshAttr *steps = mesh_native_attr(req, "steps", MESH_ATTR_U64);
    const MeshAttr *allowance = mesh_native_attr(req, "arithmetic_work", MESH_ATTR_U64);
    size_t len = in[0]->layout[MESH_VECTOR_LENGTH], m = in[1]->layout[MESH_VECTOR_LENGTH];
    if (!steps || req->attr_count != (allowance ? 2u : 1u) || !steps->as.u64 || len < 4 || m < 3 ||
        (allowance && (!allowance->as.u64 || allowance->as.u64 > SIZE_MAX)))
        return MESH_INVALID;
    if (in[0]->info.domain != Q || in[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    if (steps->as.u64 >= SIZE_MAX)
        return MESH_BUDGET;
    const size_t n = len - 3;
    size_t w = in[0]->info.coefficient_bits_upper;
    if (w < in[1]->info.coefficient_bits_upper)
        w = in[1]->info.coefficient_bits_upper;
    /* Limit each stored result before reuse. Up to four products of
     * two B-bit rationals sum to at most 8B+2 bits. Three field entries
     * can encode only a constant, with no convolution. */
    size_t bits = moment_add(128, moment_mul(8, w));
    size_t wide = moment_add(2, moment_mul(m == 3 ? 2 : 8, bits));
    size_t passes = moment_add(1, (size_t)steps->as.u64);
    size_t ops = moment_mul(moment_add(len, m), moment_mul(passes, m == 3 ? 32 : 128));
    size_t cells = moment_add(32, moment_mul(STRIDE, n));
    if (wide == SIZE_MAX || ops == SIZE_MAX || cells == SIZE_MAX)
        return MESH_BUDGET;
    MeshApiStatus s = mesh_vector_metadata(Q, 2 * n, bits, out);
    if (s != MESH_OK)
        return s;
    /* The largest convolution sets storage, not the size of every operand.
     * Reserve structural visits separately. The core debits every arithmetic
     * charge from the remaining allowance and refuses an overrun. */
    if (dense_bound(out, wide, 0, cells, bound) != MESH_OK)
        return MESH_BUDGET;
    size_t unit, scratch, work;
    if (allowance)
        work = (size_t)allowance->as.u64;
    else if (!mesh_num_bound(Q, w < 32 ? 32 : w, &unit, &scratch) ||
             !mesh_api_mul_size(unit, ops, &work))
        return MESH_BUDGET;
    *visits = ops;
    if (!mesh_api_add_size(bound->work, ops, &bound->work) ||
        !mesh_api_add_size(bound->work, work, &bound->work))
        return MESH_BUDGET;
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t visits;
    return plan_flow(route, in, req, out, bound, &visits);
}

typedef struct {
    MeshContext *ctx;
    const MeshNum *field;
    size_t n, m, bits;
    MeshNum *jet;
    MeshApiStatus status;
} Flow;

typedef MeshApiStatus (*Binary)(MeshContext *, MeshDomain, const MeshNum *, const MeshNum *, MeshNum *);

static void assign(Flow *f, MeshNum *dst, Binary op, const MeshNum *a, const MeshNum *b)
{
    if (f->status != MESH_OK)
        return;
    MeshNum next = {0};
    f->status = op(f->ctx, Q, a, b, &next);
    if (mesh_num_bits(Q, &next) > f->bits)
        f->status = MESH_BUDGET;
    mesh_num_clear(f->ctx, dst);
    *dst = next;
}

static void copy(Flow *f, MeshNum *dst, const MeshNum *a)
{
    if (f->status == MESH_OK) {
        mesh_num_clear(f->ctx, dst);
        f->status = mesh_num_copy(f->ctx, a, dst);
    }
}

static MeshNum magnitude(MeshNum a)
{
    if (a.numerator.sign < 0)
        a.numerator.sign = 1;
    return a; /* borrowed limbs */
}

static size_t axis(Flow *f, size_t pos)
{
    int64_t index;
    if (mesh_num_get_i64(Q, f->field + pos, &index) != MESH_OK ||
        index < 1 || (uint64_t)index > f->n) {
        f->status = MESH_INVALID;
        return 0;
    }
    return (size_t)index - 1;
}

/* Place [t^(k-1)] F(x(t)) in slot k. For an interval jet, replace
 * coefficients by magnitudes and each variable by its nonnegative bound.
 * Slots below k are read only, even for coupled systems. */
static void field_coefficient(Flow *f, size_t k, bool majorant)
{
    for (size_t pos = 0; pos < f->m && f->status == MESH_OK;) {
        if (f->m - pos < 3) {
            f->status = MESH_INVALID;
            return;
        }
        size_t row = axis(f, pos++);
        MeshNum term[4] = {0};
        copy(f, term, f->field + pos++);
        if (majorant)
            term[0] = magnitude(term[0]);
        while (f->status == MESH_OK && f->field[pos].numerator.sign) {
            if (pos + 1 == f->m) {
                f->status = MESH_INVALID;
                break;
            }
            const MeshNum *x = f->jet + STRIDE * axis(f, pos++);
            if (f->status != MESH_OK)
                break;
            uint64_t basis[] = {0, 1, 2, 3, 4};
            MeshNum tmp[4] = {0};
            f->status = convolution(f->ctx, 1, k, basis, term, x, tmp, false);
            dense_clear(f->ctx, term, k);
            memcpy(term, tmp, sizeof term);
            for (size_t i = 0; i < k; ++i)
                if (mesh_num_bits(Q, term + i) > f->bits)
                    f->status = MESH_BUDGET;
        }
        ++pos;
        MeshNum *slot = f->jet + STRIDE * row + k;
        assign(f, slot, mesh_num_add, slot, term + k - 1);
        dense_clear(f->ctx, term, k);
    }
}

static void integrate(Flow *f, size_t k, bool majorant)
{
    field_coefficient(f, k, majorant);
    if (f->status != MESH_OK || k == 1)
        return;
    MeshNum scale = {0};
    f->status = mesh_num_u64(f->ctx, Q, k, &scale);
    for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i) {
        MeshNum *x = f->jet + STRIDE * i + k;
        assign(f, x, mesh_num_div, x, &scale);
    }
    mesh_num_clear(f->ctx, &scale);
}

static void maximum(Flow *f, MeshNum *dst, size_t k)
{
    for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i) {
        MeshNum *x = f->jet + STRIDE * i + k;
        int cmp;
        f->status = mesh_num_compare(f->ctx, Q, x, dst, &cmp);
        if (f->status == MESH_OK && cmp > 0)
            copy(f, dst, x);
    }
}

/* F_abs(R + t 1) has linear coefficient equal to a bound on the
 * absolute Jacobian row sums. Save the constant term as jet order 1. */
static void picard(Flow *f, const MeshNum *box, const MeshNum *dt, MeshNum *motion, MeshNum *gap)
{
    MeshNum one = {0}, lip = {0};
    if (f->status == MESH_OK)
        f->status = mesh_num_u64(f->ctx, Q, 1, &one);
    for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i) {
        copy(f, f->jet + STRIDE * i, box);
        copy(f, f->jet + STRIDE * i + 1, &one);
    }
    field_coefficient(f, 2, true);
    maximum(f, &lip, 2);
    assign(f, gap, mesh_num_mul, &lip, dt);
    assign(f, gap, mesh_num_sub, &one, gap);
    if (f->status == MESH_OK && gap->numerator.sign <= 0)
        f->status = MESH_GUARANTEE;
    mesh_num_clear(f->ctx, &lip);
    mesh_num_clear(f->ctx, &one);
    for (size_t i = 0; i < f->n; ++i)
        dense_clear(f->ctx, f->jet + STRIDE * i + 1, 2);
    integrate(f, 1, true);
    maximum(f, motion, 1);
    assign(f, motion, mesh_num_mul, motion, dt);
}

static void solve(Flow *f, const MeshNum *state, size_t steps, MeshNum *out)
{
    const MeshNum dt = magnitude(state[0]), *box = state + 2 + f->n;
    MeshNum error = {0}, motion = {0}, gap = {0}, tail = {0}, tmp = {0};
    copy(f, &error, state + 1);
    for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i)
        copy(f, out + 2 * i, state + 2 + i);
    picard(f, box, &dt, &motion, &gap);

    for (size_t j = 0; j < steps && f->status == MESH_OK; ++j) {
        /* Validate inclusion for all starts before using a derivative
         * estimate anywhere along either the true or the center flow. */
        for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i) {
            MeshNum center = magnitude(out[2 * i]);
            assign(f, &tmp, mesh_num_add, &center, &error);
            assign(f, &tmp, mesh_num_add, &tmp, &motion);
            int cmp;
            if (f->status == MESH_OK)
                f->status = mesh_num_compare(f->ctx, Q, &tmp, box, &cmp);
            if (f->status == MESH_OK && cmp > 0)
                f->status = MESH_GUARANTEE;
        }
        if (f->status != MESH_OK)
            break;
        /* The box, field and step size stay fixed. Reuse the same
         * uniform fourth coefficient after every successful inclusion. */
        if (!j) {
            for (size_t k = 2; k <= 4; ++k)
                integrate(f, k, true);
            maximum(f, &tail, 4);
            for (size_t k = 0; k < 4; ++k)
                assign(f, &tail, mesh_num_mul, &tail, &dt);
        }
        dense_clear(f->ctx, f->jet, STRIDE * f->n);
        for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i)
            copy(f, f->jet + STRIDE * i, out + 2 * i);
        for (size_t k = 1; k <= 3; ++k)
            integrate(f, k, false);
        for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i) {
            MeshNum *center = out + 2 * i, *x = f->jet + STRIDE * i;
            copy(f, center, x + 3);
            for (size_t k = 3; k; --k) {
                assign(f, center, mesh_num_mul, center, state);
                assign(f, center, mesh_num_add, center, x + k - 1);
            }
        }
        assign(f, &error, mesh_num_div, &error, &gap);
        assign(f, &error, mesh_num_add, &error, &tail);
    }
    for (size_t i = 0; i < f->n && f->status == MESH_OK; ++i) {
        MeshNum *lo = out + 2 * i;
        assign(f, lo + 1, mesh_num_add, lo, &error);
        assign(f, lo, mesh_num_sub, lo, &error);
    }
    mesh_num_clear(f->ctx, &tmp);
    mesh_num_clear(f->ctx, &tail);
    mesh_num_clear(f->ctx, &gap);
    mesh_num_clear(f->ctx, &motion);
    mesh_num_clear(f->ctx, &error);
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *meta[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata result;
    MeshApiBound bound;
    size_t visits;
    MeshApiStatus s = plan_flow(route, meta, req, &result, &bound, &visits);
    if (s == MESH_OK)
        s = moment_begin(ctx, &result, &bound);
    if (s != MESH_OK)
        return s;
    Flow f = {.ctx = ctx, .n = meta[0]->layout[MESH_VECTOR_LENGTH] - 3,
              .m = meta[1]->layout[MESH_VECTOR_LENGTH], .bits = result.info.coefficient_bits_upper};
    const MeshNum *state = NULL;
#ifdef MESH_BENCH_RECOUNT
    if (mesh_api_v2(ctx)) {
        const MeshAttr *steps = mesh_native_attr(req, "steps", MESH_ATTR_U64);
        const size_t cells = f.n + 3 + f.m;
        const size_t pass_work = cells * (f.m > 3 ? 128u : 32u);
        mesh_recount_expected(pass_work + pass_work * (size_t)steps->as.u64);
    }
#endif
    f.status = mesh_api_charge(ctx, visits);
    if (f.status == MESH_OK)
        f.status = dense_entries(in[0], &state);
    if (f.status == MESH_OK)
        f.status = dense_entries(in[1], &f.field);
    if (f.status == MESH_OK && (!state[0].numerator.sign || state[1].numerator.sign < 0 ||
                                state[2 + f.n].numerator.sign <= 0))
        f.status = MESH_INVALID;
    const size_t bytes = STRIDE * f.n * sizeof(MeshNum);
    void *storage = NULL;
    if (f.status == MESH_OK)
        f.status = mesh_api_alloc(ctx, bytes, &storage);
    MeshValue *v = NULL;
    if (f.status == MESH_OK) {
        f.jet = storage;
        memset(storage, 0, bytes);
        MeshNum *cells;
        uint64_t *ids;
        f.status = mesh_vector_new(ctx, &result, &v, &ids, &cells);
        if (f.status == MESH_OK) {
            const MeshAttr *steps = mesh_native_attr(req, "steps", MESH_ATTR_U64);
            for (size_t i = 0; i < 2 * f.n; ++i)
                ids[i] = i;
            solve(&f, state, (size_t)steps->as.u64, cells);
            if (f.status == MESH_OK)
                dense_measure(v, cells, 2 * f.n);
        }
        dense_clear(ctx, f.jet, STRIDE * f.n);
        mesh_api_free(ctx, storage, bytes);
    }
    if (f.status == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    mesh_api_end_kernel(ctx);
    return f.status;
}

const MeshNativeModule mesh_taylor_module = {routes, 1, NULL, probe, run, NULL, NULL, NULL, NULL};
