/* S72. Condense independent interiors onto one boundary. The only dense
 * factors are one local block at a time and (for solves) the boundary.
 * Reuse S71 for all columns. Retain responses only for a requested block. */
#include "specialists/linear/schur.h"
#include "specialists/linear/bareiss.h"
#include "specialists/linear/structured_numeric_module.h"

/* The payload is entries[], sizes[], then cached aggregates for constant
 * time probes. Matrix signatures retain this immutable partition. */
enum { CELLS, MAXIMUM, SQUARES, CUBES, STATS };

static size_t larger(size_t a, size_t b)
{
    return a > b ? a : b;
}

void mesh_schur_clear(MeshValue *value)
{
    MeshNum *a = value->data.native.payload;
    if (a) {
        size_t count = value->meta.schur.sizes[value->meta.schur.blocks + CELLS];
        for (size_t i = 0; i < count; ++i)
            mesh_num_clear(value->context, a + i);
    }
}

MeshApiStatus mesh_schur_import(MeshContext *ctx, const void *raw, size_t size, MeshValue **out)
{
    if (!raw || size != sizeof(MeshSchurInput))
        return MESH_INVALID;
    const MeshSchurInput *p = raw;
    const size_t b = p->boundary, m = p->block_count;
    if (!b || !m || !p->sizes || !p->entries)
        return MESH_INVALID;
    size_t n = b, stats[STATS] = {0}, bytes, tail;
    if (!mesh_api_mul_size(b, b, &stats[CELLS]) || !mesh_api_add_size(m, STATS, &tail) ||
        !mesh_api_mul_size(tail, sizeof(size_t), &tail) ||
        !mesh_api_mul_size(p->entry_count, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, tail, &bytes))
        return MESH_BUDGET;
    if (m > p->entry_count)
        return MESH_INVALID;
    /* Validate each partition extent and accumulate three work moments
     * before allocating the payload. The size copy fits in tail bytes. */
    size_t work;
    if (!mesh_api_mul_size(m, 16, &work) || !mesh_api_add_size(work, tail, &work))
        return MESH_BUDGET;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < m; ++i) {
        size_t k = p->sizes[i], square, cube, extra;
        if (!k)
            return MESH_INVALID;
        if (!mesh_api_add_size(n, k, &n) || !mesh_api_mul_size(k, k, &square) ||
            !mesh_api_mul_size(k, square, &cube) || !mesh_api_mul_size(k, b, &extra) ||
            !mesh_api_add_size(extra, extra, &extra) || !mesh_api_add_size(extra, square, &extra) ||
            !mesh_api_add_size(stats[CELLS], extra, &stats[CELLS]) ||
            !mesh_api_add_size(stats[SQUARES], square, &stats[SQUARES]) ||
            !mesh_api_add_size(stats[CUBES], cube, &stats[CUBES]))
            return MESH_BUDGET;
        stats[MAXIMUM] = larger(stats[MAXIMUM], k);
    }
    if (stats[CELLS] != p->entry_count)
        return MESH_INVALID;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_SCHUR, bytes, 0, 0);
    meta.info.terms_upper = stats[CELLS];
    meta.schur.boundary = b;
    meta.schur.blocks = m;
    meta.schur.dimension = n;
    meta.info.domain = MESH_DOMAIN_Q;
    meta.info.guarantee = MESH_PRECISION_EXACT;
    meta.info.coefficient_bits_upper = 0;
    meta.integer_entries = true;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        return s;
    MeshNum *a = v->data.native.payload;
    size_t *sizes = (size_t *)(void *)(a + p->entry_count);
    v->meta.schur.sizes = sizes;
    memcpy(sizes, p->sizes, m * sizeof *sizes);
    memcpy(sizes + m, stats, sizeof stats);
    for (size_t i = 0; s == MESH_OK && i < p->entry_count; ++i) {
        s = mesh_num_import(ctx, MESH_DOMAIN_Q, p->entries + i, a + i);
        if (s != MESH_OK)
            break;
        v->meta.integer_entries &= !a[i].denominator.sign;
        v->meta.info.coefficient_bits_upper =
            larger(v->meta.info.coefficient_bits_upper, mesh_num_bits(MESH_DOMAIN_Q, a + i));
        if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(a + i), &v->meta.retained_bytes))
            s = MESH_BUDGET;
    }
    if (s == MESH_OK)
        s = mesh_api_check_metadata(ctx, &v->meta);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static bool charge_ops(size_t bits, size_t count, size_t *work)
{
    size_t units, scratch;
    return mesh_num_bound(MESH_DOMAIN_Q, bits, &units, &scratch) &&
           mesh_api_mul_size(count, units, &units) && mesh_api_add_size(*work, units, work);
}

/* A sum starting at z and subtracting n products x*y. Multiplying all
 * denominators bounds any partial sum. Each add contributes at most one
 * carry. This charges cumulative growth over the entire interface. */
static bool dot_bits(size_t z, size_t n, size_t x, size_t y, size_t *bits)
{
    return mesh_api_add_size(x, y, bits) && mesh_api_add_size(*bits, 1, bits) &&
           mesh_api_mul_size(*bits, n, bits) && mesh_api_add_size(*bits, z, bits);
}

typedef struct {
    size_t width, cells, bytes, selected, length;
    bool solve;
} Workspace;

static MeshApiStatus estimate(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                              const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound, Workspace *w)
{
    const MeshMetadata *a = in[0], *f = in[1];
    size_t b = a->schur.boundary, m = a->schur.blocks, n = a->schur.dimension - b;
    const size_t *stats = a->schur.sizes + m;
    size_t k = stats[MAXIMUM], saved = 0;
    w->solve = !strcmp(route->operation_id, "linear.schur_solve");
    w->selected = m;
    if (f->info.domain != MESH_DOMAIN_Q || f->layout[MESH_VECTOR_LENGTH] != a->schur.dimension)
        return MESH_INVALID;
    if (req->attr_count) {
        const MeshAttr *block = mesh_native_attr(req, "block", MESH_ATTR_U64);
        if (!w->solve || !block || req->attr_count != 1)
            return MESH_INVALID;
        if (block->as.u64 >= m)
            return MESH_RANGE;
        w->selected = (size_t)block->as.u64;
        saved = a->schur.sizes[w->selected];
    }

    size_t x = a->info.coefficient_bits_upper, y = larger(x, f->info.coefficient_bits_upper);
    size_t factor, local, bits, reduced, steps, t, work = 0, area;
    /* S71 factor and b+1 solves per block, then b*(b+1) dot products. */
    if (!mesh_bareiss_bounds(k, x, a->integer_entries, y, false, &factor, &local, &bits) ||
        !mesh_api_mul_size(b, b + 1, &area) || !mesh_api_mul_size(stats[CUBES], 40, &steps) ||
        !mesh_api_mul_size(stats[SQUARES], b + 1, &t) || !mesh_api_mul_size(t, 32, &t) ||
        !mesh_api_add_size(steps, t, &steps) || !charge_ops(bits, steps, &work) ||
        !dot_bits(y, n, x, local, &reduced) || !mesh_api_mul_size(area, n, &steps) ||
        !mesh_api_mul_size(steps, 4, &steps) || !charge_ops(reduced, steps, &work))
        return MESH_BUDGET;
    bits = larger(bits, reduced);
    size_t result = reduced;
    w->length = area;
    if (w->solve) {
        size_t kernel;
        if (!mesh_bareiss_bounds(b, reduced, false, reduced, false, &factor, &result, &kernel) ||
            !mesh_api_mul_size(b * b, b, &steps) || !mesh_api_mul_size(steps, 70, &steps) ||
            !charge_ops(kernel, steps, &work))
            return MESH_BUDGET;
        bits = larger(bits, kernel);
        w->length = saved ? saved : b;
        if (saved) {
            if (!dot_bits(local, b, local, result, &result) || !mesh_api_mul_size(saved * b, 3, &steps) ||
                !charge_ops(result, steps, &work))
                return MESH_BUDGET;
            bits = larger(bits, result);
        }
    }
    MeshApiStatus s = mesh_vector_metadata(MESH_DOMAIN_Q, w->length, result, out);
    if (s != MESH_OK)
        return s;
    /* [S|h], optional saved responses, one local matrix + scales + RHS,
     * pivots, S71 temporaries and scalar arithmetic scratch. */
    w->width = w->solve ? larger(k, b) : k;
    size_t heap, scratch, units, tmp;
    if (!mesh_api_mul_size(saved, b + 1, &tmp) || !mesh_api_add_size(area, tmp, &tmp) ||
        !mesh_api_mul_size(w->width, w->width + 2, &w->cells) ||
        !mesh_api_add_size(w->cells, tmp, &w->cells) ||
        !mesh_api_mul_size(w->cells, sizeof(MeshNum), &w->bytes) ||
        !mesh_api_mul_size(w->width, sizeof(size_t), &tmp) || !mesh_api_add_size(w->bytes, tmp, &w->bytes) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, w->cells + 16, &heap) ||
        !mesh_num_bound(MESH_DOMAIN_Q, bits, &units, &scratch) ||
        !mesh_api_add_size(w->bytes, heap, &tmp) || !mesh_api_add_size(tmp, scratch, &tmp) ||
        !mesh_api_add_size(tmp, out->retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(work, bound->live_bytes, &bound->work))
        return MESH_BUDGET;
    return MESH_OK;
}

MeshApiStatus mesh_schur_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                               const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    Workspace w;
    return estimate(route, in, req, out, bound, &w);
}

static void clear_cells(MeshContext *ctx, MeshNum *a, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        mesh_num_clear(ctx, a + i);
}

static MeshApiStatus factor_copy(MeshContext *ctx, size_t n, const MeshNum *src, MeshNum *a, size_t *pivots)
{
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; s == MESH_OK && i < n * n; ++i)
        s = mesh_num_copy(ctx, src + i, a + i);
    MeshNum det = {0};
    if (s == MESH_OK)
        s = mesh_bareiss_factor(ctx, n, a, a + n * n, pivots, &det);
    if (s == MESH_OK && mesh_num_is_zero(MESH_DOMAIN_Q, &det))
        s = MESH_GUARANTEE;
    mesh_num_clear(ctx, &det);
    return s;
}

/* Store S and h contiguously as separate arrays. For each j solve
 * A z = C[:,j] or A z = f, then subtract D z from S[:,j] or h. */
static MeshApiStatus eliminate(MeshContext *ctx, const MeshValue *matrix, const MeshNum *f,
                               const Workspace *w, MeshNum *buf, MeshNum **answer)
{
    const size_t b = matrix->meta.schur.boundary;
    const MeshNum *src = matrix->data.native.payload;
    MeshNum *rhs = buf + b * b, *a = rhs + b, *saved = a + w->width * (w->width + 2);
    size_t *pivots = (size_t *)(void *)(buf + w->cells);
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; s == MESH_OK && i < b * b; ++i)
        s = mesh_num_copy(ctx, src + i, buf + i);
    for (size_t i = 0; s == MESH_OK && i < b; ++i)
        s = mesh_num_copy(ctx, f + i, rhs + i);
    src += b * b;
    f += b;
    size_t selected_size = 0;
    for (size_t i = 0; s == MESH_OK && i < matrix->meta.schur.blocks; ++i) {
        size_t k = matrix->meta.schur.sizes[i];
        const MeshNum *c = src + k * k, *d = c + k * b;
        MeshNum *z = a + k * k + k;
        s = factor_copy(ctx, k, src, a, pivots);
        for (size_t j = 0; s == MESH_OK && j <= b; ++j) {
            for (size_t r = 0; s == MESH_OK && r < k; ++r)
                s = mesh_num_copy(ctx, j == b ? f + r : c + r * b + j, z + r);
            if (s == MESH_OK)
                s = mesh_bareiss_solve(ctx, k, a, a + k * k, pivots, z);
            for (size_t r = 0; s == MESH_OK && r < b; ++r) {
                MeshNum *dst = j == b ? rhs + r : buf + r * b + j;
                for (size_t t = 0; s == MESH_OK && t < k; ++t)
                    s = mesh_structured_numeric_nacc(ctx, MESH_DOMAIN_Q, dst, d + r * k + t, z + t, true);
            }
            if (i == w->selected) {
                selected_size = k;
                memcpy(saved + j * k, z, k * sizeof *z);
                memset(z, 0, k * sizeof *z);
            } else {
                clear_cells(ctx, z, k);
            }
        }
        clear_cells(ctx, a, k * k + k);
        src = d + b * k;
        f += k;
    }
    if (s != MESH_OK || !w->solve)
        return s;
    s = factor_copy(ctx, b, buf, a, pivots);
    if (s == MESH_OK)
        s = mesh_bareiss_solve(ctx, b, a, a + b * b, pivots, rhs);
    *answer = rhs;
    if (selected_size) {
        *answer = saved + b * selected_size;
        for (size_t j = 0; s == MESH_OK && j < b; ++j)
            for (size_t r = 0; s == MESH_OK && r < selected_size; ++r)
                s = mesh_structured_numeric_nacc(ctx, MESH_DOMAIN_Q, *answer + r,
                                                 saved + j * selected_size + r, rhs + j, true);
    }
    return s;
}

MeshApiStatus mesh_schur_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                             const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, &in[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    Workspace w;
    MeshApiStatus s = estimate(route, inputs, req, &meta, &bound, &w);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    const MeshNum *f;
    const uint64_t *labels;
    size_t n;
    s = mesh_vector_view(in[1], &n, &labels, &f);
    for (size_t i = 0; s == MESH_OK && i < n; ++i)
        if (labels[i] != i)
            s = MESH_INVALID;
    MeshNum *buf = NULL, *answer = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, w.bytes, (void **)&buf);
    if (s == MESH_OK) {
        memset(buf, 0, w.bytes);
        s = eliminate(ctx, in[0], f, &w, buf, &answer);
    }
    /* Publish measured widths so subsequent exact observations can use
     * cancellation in the reduced matrix and solution. */
    if (s == MESH_OK) {
        const MeshNum *result = w.solve ? answer : buf;
        size_t bits = 0, retained;
        if (!mesh_api_add_size(sizeof(MeshValue), meta.info.stored_bytes, &retained))
            s = MESH_BUDGET;
        for (size_t i = 0; s == MESH_OK && i < w.length; ++i) {
            bits = larger(bits, mesh_num_bits(MESH_DOMAIN_Q, result + i));
            if (!mesh_api_add_size(retained, mesh_num_heap_bytes(result + i), &retained))
                s = MESH_BUDGET;
        }
        if (s == MESH_OK) {
            meta.info.coefficient_bits_upper = bits;
            meta.retained_bytes = retained;
        }
    }
    MeshNum *entries = NULL;
    uint64_t *ids = NULL;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &meta, out, &ids, &entries);
    if (s == MESH_OK) {
        size_t b = inputs[0]->schur.boundary;
        for (size_t i = 0; i < w.length; ++i) {
            size_t r = i / (b + 1), j = i % (b + 1);
            MeshNum *cell = w.solve ? answer + i : buf + (j == b ? b * b + r : r * b + j);
            ids[i] = i;
            entries[i] = *cell;
            *cell = (MeshNum){0};
        }
    }
    if (buf) {
        clear_cells(ctx, buf, w.cells);
        mesh_api_free(ctx, buf, w.bytes);
    }
    mesh_api_end_kernel(ctx);
    return s;
}
