/* S81. Floating point proposes a rank-capped train. Exact transfer
 * contractions certify the final stored cores, including all rounding. */
#include "api/native.h"
#include "specialists/linear/tensor.h"

#include <float.h>
#include <math.h>
#include <string.h>

#define Q MESH_DOMAIN_Q
static const MeshBuiltinRoute routes[] = {
    {"S81", "S81.rounding.compress.v1", "rounding.compress", 2, {MESH_KIND_TT, MESH_KIND_NUM_Q},
     MESH_KIND_ROUNDING, MESH_PRECISION_EXACT, &mesh_rounding_module, false},
    {"S81", "S81.rounding.train.v1", "rounding.train", 1, {MESH_KIND_ROUNDING},
     MESH_KIND_TT, MESH_PRECISION_EXACT, &mesh_rounding_module, false},
    {"S81", "S81.rounding.error.v1", "rounding.error", 1, {MESH_KIND_ROUNDING},
     MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_rounding_module, false}
};

typedef struct {
    MeshValue *train;
    MeshNum error;
} Rounded;

static void destroy(MeshValue *value)
{
    Rounded *p = value->data.native.payload;
    if (p) {
        mesh_value_release(p->train);
        mesh_num_clear(value->context, &p->error);
    }
}

typedef struct {
    size_t floating, transfers, ranks, charge;
} Workspace;

static MeshApiStatus estimate(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                              const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound,
                              Workspace *ws)
{
    const MeshMetadata *in = inputs[0];
    size_t n = in->layout[MESH_TRAIN_AXES], c = in->layout[MESH_TRAIN_CELLS],
           r = in->layout[MESH_TRAIN_MAX_RANK], bits = in->info.coefficient_bits_upper;
    if (in->info.domain != Q)
        return MESH_UNSUPPORTED;
    if (route->output != MESH_KIND_ROUNDING) {
        if (req->attr_count)
            return MESH_INVALID;
        if (route->output == MESH_KIND_TT) {
            MeshApiStatus s = mesh_tensor_tt_metadata(Q, n, c, r, in->layout[3], out);
            if (s != MESH_OK)
                return s;
        } else
            *out = mesh_native_scalar_metadata(Q, bits);
        size_t scratch;
        if (!out->info.bounds_known || !mesh_num_bound(Q, bits, &bound->work, &scratch) ||
            !mesh_api_add_size(bound->work, out->info.stored_bytes, &bound->work) ||
            !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes))
            return MESH_RANGE;
        return MESH_OK;
    }
    const MeshAttr *rank = mesh_native_attr(req, "rank", MESH_ATTR_U64);
    if (!rank || req->attr_count != 1 || !rank->as.u64)
        return MESH_INVALID;
    size_t cap = rank->as.u64 < r ? (size_t)rank->as.u64 : r;
    /* A prior node may tighten its rank at execution and make this
     * operation an identity, preserving even very wide input cells. */
    size_t cell_bits = cap == r || bits > 64 ? bits : 64;
    MeshMetadata train;
    MeshApiStatus s = mesh_tensor_tt_metadata(Q, n, c, cap, cell_bits, &train);
    if (s != MESH_OK)
        return s;
    *out = mesh_api_metadata(MESH_KIND_ROUNDING, sizeof(Rounded), 0, 0);
    out->layout[0] = n;
    out->layout[1] = c;
    out->layout[2] = cap;
    out->layout[3] = cell_bits;
    out->info.rank_upper = cap;
    if (cap == r) {
        out->info.coefficient_bits_upper = bits;
        bound->work = 4096;
        bound->live_bytes = out->retained_bytes;
        return mesh_api_add_size(out->retained_bytes, in->retained_bytes, &out->retained_bytes)
                   ? MESH_OK : MESH_RANGE;
    }
    /* Clear the product of all input denominators and one 2^32 per
     * rounded core. Each coordinate sum and bond sum has <= c terms.
     * Squaring this common scale covers all three transfer chains. */
    size_t width, temp, heap, square, visits, unit, scratch, convert, extra;
    if (!mesh_api_mul_size(c, bits, &width) ||
        !mesh_api_mul_size(n, 64 + 2 * mesh_api_ceil_log2(c), &temp) ||
        !mesh_api_add_size(width, temp, &width) ||
        !mesh_api_mul_size(width, 2, &width) || !mesh_api_add_size(width, 4, &width))
        return MESH_RANGE;
    out->info.coefficient_bits_upper = width;
    if (!mesh_num_heap_bound(Q, width, 1, &heap) ||
        !mesh_api_add_size(out->retained_bytes, train.retained_bytes, &out->retained_bytes) ||
        !mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes))
        return MESH_RANGE;
    if (width < inputs[1]->info.coefficient_bits_upper)
        width = inputs[1]->info.coefficient_bits_upper;
    if (!mesh_api_mul_size(r, r, &square) || !mesh_api_mul_size(c, r, &visits) ||
        !mesh_api_mul_size(c, 2, &temp) || !mesh_api_add_size(temp, square, &temp) ||
        !mesh_api_mul_size(temp, sizeof(double), &ws->floating) ||
        !mesh_api_mul_size(n + 1, sizeof(uint64_t) + sizeof(size_t), &ws->ranks) ||
        !mesh_api_mul_size(square, 3, &temp) ||
        !mesh_api_mul_size(temp, sizeof(MeshNum), &ws->transfers) ||
        !mesh_api_add_size(temp, 12, &temp) || !mesh_num_heap_bound(Q, width, temp, &heap) ||
        !mesh_num_bound(Q, width, &unit, &scratch) ||
        !mesh_num_f64_bound(bits, &convert, &extra) ||
        !mesh_api_mul_size(c, convert, &convert) ||
        !mesh_api_mul_size(n, square, &temp) || !mesh_api_mul_size(temp, r, &temp) ||
        !mesh_api_add_size(temp, visits, &temp) ||
        !mesh_api_mul_size(temp, 4096, &ws->charge) ||
        !mesh_api_mul_size(visits, 16, &temp) || !mesh_api_add_size(temp, 16, &temp) ||
        !mesh_api_mul_size(temp, unit, &bound->work) ||
        !mesh_api_add_size(bound->work, ws->charge, &bound->work) ||
        !mesh_api_add_size(bound->work, convert, &bound->work) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, extra, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, ws->floating, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, ws->ranks, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, ws->transfers, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    Workspace ws;
    return estimate(route, inputs, req, out, bound, &ws);
}

/* Right-to-left modified Gram-Schmidt on rows. Push each lower
 * triangular factor into the preceding core, retaining zero rows. */
static MeshApiStatus orthogonalize(double *a, size_t rows, size_t cols, double *prev,
                                   size_t height, double *lower, double *tmp)
{
    memset(lower, 0, rows * rows * sizeof *lower);
    for (size_t i = 0; i < rows; ++i) {
        double *row = a + i * cols;
        for (size_t j = 0; j < i; ++j) {
            const double *q = a + j * cols;
            double dot = 0;
            for (size_t k = 0; k < cols; ++k)
                dot += row[k] * q[k];
            lower[i * rows + j] = dot;
            for (size_t k = 0; k < cols; ++k)
                row[k] -= dot * q[k];
        }
        double norm = 0;
        for (size_t k = 0; k < cols; ++k)
            norm = hypot(norm, row[k]);
        if (!isfinite(norm))
            return MESH_RANGE;
        lower[i * rows + i] = norm;
        if (norm)
            for (size_t k = 0; k < cols; ++k)
                row[k] /= norm;
    }
    for (size_t i = 0; i < height; ++i)
        for (size_t j = 0; j < rows; ++j) {
            double x = 0;
            for (size_t k = j; k < rows; ++k)
                x += prev[i * rows + k] * lower[k * rows + j];
            tmp[i * rows + j] = x;
        }
    memcpy(prev, tmp, height * rows * sizeof *tmp);
    return MESH_OK;
}

static void rotate(double *a, size_t m, size_t n, size_t p, size_t q, double cs, double sn)
{
    for (size_t i = 0; i < m; ++i, a += n) {
        double x = a[p], y = a[q];
        a[p] = cs * x - sn * y;
        a[q] = sn * x + cs * y;
    }
}

/* One-sided Jacobi SVD. A becomes U Sigma, V accumulates right
 * rotations. The sweep limit affects proposal quality only. */
static MeshApiStatus truncate_core(double *a, size_t m, size_t n, double *next,
                                   size_t cols, size_t keep, double *v, double *tmp)
{
    memset(v, 0, n * n * sizeof *v);
    for (size_t i = 0; i < n; ++i)
        v[i * n + i] = 1;
    for (size_t sweep = 0; sweep < 32; ++sweep) {
        bool changed = false;
        for (size_t p = 0; p < n; ++p)
            for (size_t q = p + 1; q < n; ++q) {
                double aa = 0, bb = 0, ab = 0;
                for (size_t i = 0; i < m; ++i) {
                    double x = a[i * n + p], y = a[i * n + q];
                    aa += x * x;
                    bb += y * y;
                    ab += x * y;
                }
                if (!isfinite(aa + bb))
                    return MESH_RANGE;
                if (fabs(ab) <= 8 * DBL_EPSILON * sqrt(aa) * sqrt(bb))
                    continue;
                double tau = (bb - aa) / (2 * ab);
                double t = copysign(1.0 / (fabs(tau) + hypot(1, tau)), tau);
                double cs = 1 / hypot(1, t);
                rotate(a, m, n, p, q, cs, cs * t);
                rotate(v, n, n, p, q, cs, cs * t);
                changed = true;
            }
        if (!changed)
            break;
    }
    for (size_t j = 0; j < n; ++j) {
        tmp[j] = 0;
        for (size_t i = 0; i < m; ++i)
            tmp[j] = hypot(tmp[j], a[i * n + j]);
        if (!isfinite(tmp[j]))
            return MESH_RANGE;
    }
    for (size_t j = 0; j < keep; ++j) {
        size_t best = j;
        for (size_t k = j + 1; k < n; ++k)
            if (tmp[k] > tmp[best])
                best = k;
        if (best != j) {
            rotate(a, m, n, j, best, 0, -1);
            rotate(v, n, n, j, best, 0, -1);
            double x = tmp[j];
            tmp[j] = tmp[best];
            tmp[best] = x;
        }
        if (tmp[j])
            for (size_t i = 0; i < m; ++i)
                a[i * n + j] /= tmp[j];
        for (size_t i = 0; i < n; ++i)
            v[i * n + j] *= tmp[j];
    }
    for (size_t i = 0; i < m; ++i)
        memmove(a + i * keep, a + i * n, keep * sizeof *a);
    for (size_t j = 0; j < keep; ++j)
        for (size_t x = 0; x < cols; ++x) {
            double sum = 0;
            for (size_t i = 0; i < n; ++i)
                sum += v[i * n + j] * next[i * cols + x];
            tmp[j * cols + x] = sum;
        }
    memcpy(next, tmp, keep * cols * sizeof *tmp);
    return MESH_OK;
}

static MeshApiStatus propose(MeshContext *ctx, const MeshTensorTrainView *a, size_t cap,
                             double *data, uint64_t *ranks, MeshValue **out)
{
    size_t n = a->axis_count, c = a->coefficient_count;
    if (n < 2)
        return MESH_INVALID;
    size_t *offset = (size_t *)(void *)(ranks + n + 1);
    double *tmp = data + c, *factor = tmp + c;
    const uint64_t *d = a->arities;
    memcpy(ranks, a->ranks, (n + 1) * sizeof *ranks);
    offset[0] = 0;
    for (size_t k = 0; k < n; ++k)
        offset[k + 1] = offset[k] + ranks[k] * d[k] * ranks[k + 1];
    for (size_t i = 0; i < c; ++i) {
        MeshApiStatus s = mesh_num_to_f64(ctx, Q, a->coefficients + i, data + i);
        if (s != MESH_OK)
            return s;
    }
    for (size_t k = n; k-- > 1;) {
        MeshApiStatus s = orthogonalize(data + offset[k], ranks[k], d[k] * ranks[k + 1],
                                         data + offset[k - 1], ranks[k - 1] * d[k - 1], factor, tmp);
        if (s != MESH_OK)
            return s;
    }
    size_t count = 0, max_rank = 1;
    for (size_t k = 0; k + 1 < n; ++k) {
        size_t rows = ranks[k] * d[k], old = ranks[k + 1], keep = old < cap ? old : cap;
        if (keep > rows)
            keep = rows;
        MeshApiStatus s = truncate_core(data + offset[k], rows, old, data + offset[k + 1],
                                        d[k + 1] * ranks[k + 2], keep, factor, tmp);
        if (s != MESH_OK)
            return s;
        ranks[k + 1] = keep;
        if (max_rank < keep)
            max_rank = keep;
        count += rows * keep;
    }
    count += ranks[n - 1] * d[n - 1];
    MeshMetadata meta;
    MeshNum *cells = NULL, scale = {0};
    MeshApiStatus s = mesh_tensor_tt_metadata(Q, n, count, max_rank, 64, &meta);
    if (s == MESH_OK)
        s = mesh_tensor_tt_new(ctx, &meta, a->axis_ids, d, ranks, out, &cells);
    if (s == MESH_OK)
        s = mesh_num_u64(ctx, Q, UINT64_C(1) << 32, &scale);
    size_t width = 1;
    for (size_t k = 0; k < n && s == MESH_OK; ++k)
        for (size_t i = 0; i < ranks[k] * d[k] * ranks[k + 1] && s == MESH_OK; ++i) {
            double x = round(data[offset[k] + i] * 0x1p32);
            if (!isfinite(x) || x < -0x1p63 || x >= 0x1p63) {
                s = MESH_RANGE;
                break;
            }
            MeshNum numerator = {0};
            s = mesh_num_i64(ctx, Q, (int64_t)x, &numerator);
            if (s == MESH_OK)
                s = mesh_num_div(ctx, Q, &numerator, &scale, cells);
            mesh_num_clear(ctx, &numerator);
            if (s == MESH_OK) {
                size_t bits = mesh_num_bits(Q, cells++);
                if (width < bits)
                    width = bits;
            }
        }
    mesh_num_clear(ctx, &scale);
    if (s == MESH_OK)
        (*out)->meta.info.coefficient_bits_upper = width;
    return s;
}

static MeshApiStatus accumulate(MeshContext *ctx, const MeshNum *a, const MeshNum *b, MeshNum *sum)
{
    MeshNum term = {0}, next = {0};
    MeshApiStatus s = mesh_num_mul(ctx, Q, a, b, &term);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, sum, &term, &next);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, sum);
        *sum = next;
    }
    mesh_num_clear(ctx, &term);
    return s;
}

static void clear_cells(MeshContext *ctx, MeshNum *a, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        mesh_num_clear(ctx, a + i);
}

/* E' = sum_x A[x]^T (E B[x]). Split the product to stay cubic in rank. */
static MeshApiStatus inner(MeshContext *ctx, const MeshTensorTrainView *a,
                            const MeshTensorTrainView *b, MeshNum *space, size_t square, MeshNum *out)
{
    MeshNum *e = space, *tmp = e + square, *next = tmp + square;
    MeshApiStatus s = mesh_num_i64(ctx, Q, 1, e);
    const MeshNum *u = a->coefficients, *v = b->coefficients;
    for (size_t k = 0; k < a->axis_count && s == MESH_OK; ++k) {
        size_t l = a->ranks[k], r = a->ranks[k + 1], d = a->arities[k],
               m = b->ranks[k], n = b->ranks[k + 1];
        for (size_t x = 0; x < d && s == MESH_OK; ++x) {
            for (size_t i = 0; i < l && s == MESH_OK; ++i)
                for (size_t j = 0; j < n && s == MESH_OK; ++j)
                    for (size_t h = 0; h < m && s == MESH_OK; ++h)
                        s = accumulate(ctx, e + i * m + h, v + (h * d + x) * n + j, tmp + i * n + j);
            for (size_t i = 0; i < r && s == MESH_OK; ++i)
                for (size_t j = 0; j < n && s == MESH_OK; ++j)
                    for (size_t h = 0; h < l && s == MESH_OK; ++h)
                        s = accumulate(ctx, u + (h * d + x) * r + i, tmp + h * n + j, next + i * n + j);
            clear_cells(ctx, tmp, l * n);
        }
        clear_cells(ctx, e, l * m);
        MeshNum *swap = e;
        e = next;
        next = swap;
        u += l * d * r;
        v += m * d * n;
    }
    if (s == MESH_OK) {
        *out = *e;
        *e = (MeshNum){0};
    }
    return s;
}

static MeshApiStatus certify(MeshContext *ctx, const MeshTensorTrainView *a, Rounded *p,
                              const MeshNum *limit, MeshNum *space, size_t square)
{
    MeshTensorTrainView b;
    MeshNum aa = {0}, bb = {0}, ab = {0}, total = {0}, twice = {0};
    MeshApiStatus s = mesh_tensor_tt_view(p->train, &b);
    if (s == MESH_OK)
        s = inner(ctx, a, a, space, square, &aa);
    if (s == MESH_OK)
        s = inner(ctx, &b, &b, space, square, &bb);
    if (s == MESH_OK)
        s = inner(ctx, a, &b, space, square, &ab);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &aa, &bb, &total);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, Q, &ab, &ab, &twice);
    if (s == MESH_OK)
        s = mesh_num_sub(ctx, Q, &total, &twice, &p->error);
    int cmp = 0;
    if (s == MESH_OK)
        s = mesh_num_compare(ctx, Q, &p->error, limit, &cmp);
    mesh_num_clear(ctx, &aa);
    mesh_num_clear(ctx, &bb);
    mesh_num_clear(ctx, &ab);
    mesh_num_clear(ctx, &total);
    mesh_num_clear(ctx, &twice);
    return s == MESH_OK && cmp > 0 ? MESH_GUARANTEE : s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshValue *in = inputs[0];
    const MeshMetadata *im[] = {&in->meta, route->input_count == 2 ? &inputs[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    Workspace ws = {0};
    MeshApiStatus s = estimate(route, im, req, &meta, &bound, &ws);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    if (in->meta.kind == MESH_KIND_ROUNDING) {
        const Rounded *p = in->data.native.payload;
        if (meta.kind == MESH_KIND_NUM_Q)
            return mesh_native_number(ctx, Q, &p->error, out);
        s = mesh_value_retain(p->train);
        if (s == MESH_OK)
            *out = p->train;
        return s;
    }
    MeshNum limit;
    s = mesh_native_read_number(inputs[1], &limit);
    if (s != MESH_OK || limit.numerator.sign < 0)
        return MESH_INVALID;
    MeshValue *result = NULL;
    s = mesh_native_new(ctx, &meta, sizeof(Rounded), &result);
    if (s != MESH_OK)
        return s;
    Rounded *p = result->data.native.payload;
    size_t r = in->meta.layout[MESH_TRAIN_MAX_RANK], cap = meta.layout[2];
    if (cap == r) {
        s = mesh_value_retain((MeshValue *)in);
        if (s == MESH_OK)
            p->train = (MeshValue *)in;
    } else {
        MeshTensorTrainView a;
        double *data = NULL;
        uint64_t *ranks = NULL;
        MeshNum *space = NULL;
        s = mesh_tensor_tt_view(in, &a);
#ifdef MESH_BENCH_RECOUNT
        if (s == MESH_OK) {
            /* The proposal reserves one maximum-rank workspace for every core. */
            const size_t ceiling = in->meta.info.rank_upper;
            size_t envelopes = 0;
            for (size_t k = 0; k < a.axis_count; ++k) {
                const size_t core = (size_t)a.ranks[k] * a.arities[k] * a.ranks[k + 1];
                envelopes += ceiling * (core + ceiling * ceiling);
            }
            mesh_recount_expected(envelopes * 4096);
        }
#endif
        if (s == MESH_OK)
            s = mesh_api_charge(ctx, ws.charge);
        if (s == MESH_OK)
            s = mesh_api_alloc(ctx, ws.floating, (void **)&data);
        if (s == MESH_OK)
            s = mesh_api_alloc(ctx, ws.ranks, (void **)&ranks);
        if (s == MESH_OK)
            s = propose(ctx, &a, cap, data, ranks, &p->train);
        mesh_api_free(ctx, ranks, ws.ranks);
        mesh_api_free(ctx, data, ws.floating);
        if (s == MESH_OK)
            s = mesh_api_alloc(ctx, ws.transfers, (void **)&space);
        if (s == MESH_OK) {
            memset(space, 0, ws.transfers);
            s = certify(ctx, &a, p, &limit, space, r * r);
            clear_cells(ctx, space, 3 * r * r);
            mesh_api_free(ctx, space, ws.transfers);
        }
    }
    if (s != MESH_OK) {
        mesh_value_release(result);
        return s;
    }
    result->meta.layout[1] = p->train->meta.layout[MESH_TRAIN_CELLS];
    result->meta.layout[3] = p->train->meta.info.coefficient_bits_upper;
    result->meta.info.coefficient_bits_upper = mesh_num_bits(Q, &p->error);
    if (result->meta.info.coefficient_bits_upper < result->meta.layout[3])
        result->meta.info.coefficient_bits_upper = result->meta.layout[3];
    *out = result;
    return MESH_OK;
}

const MeshNativeModule mesh_rounding_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, destroy, NULL};
