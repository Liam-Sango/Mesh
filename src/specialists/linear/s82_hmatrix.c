/* S82. Compile the block hierarchy into a traversal of dense factors.
 * Each instruction accumulates into a slice of the output or a private
 * temporary. A low-rank leaf emits V^T then U. Addition superposes two
 * traversals, and multiplication connects them through an inner vector.
 * Even arbitrarily skewed partitions require no recursive evaluation. */
#include "api/native.h"
#include "core/vector.h"

#include <string.h>

#define Q MESH_DOMAIN_Q
#define ROUTE(NAME, N, A, B, OUT) \
    {"S82", "S82.hmatrix." #NAME ".v1", "hmatrix." #NAME, N, {MESH_KIND_##A, MESH_KIND_##B}, \
     MESH_KIND_##OUT, MESH_PRECISION_EXACT, &mesh_hmatrix_module, false}

static const MeshBuiltinRoute routes[] = {
    ROUTE(dense, 1, NUM_VECTOR, NUM_VECTOR, HMATRIX),
    ROUTE(factor, 2, NUM_VECTOR, NUM_VECTOR, HMATRIX),
    ROUTE(hstack, 2, HMATRIX, HMATRIX, HMATRIX),
    ROUTE(vstack, 2, HMATRIX, HMATRIX, HMATRIX),
    ROUTE(add, 2, HMATRIX, HMATRIX, HMATRIX),
    ROUTE(multiply, 2, HMATRIX, HMATRIX, HMATRIX),
    ROUTE(matvec, 2, HMATRIX, NUM_VECTOR, NUM_VECTOR)
};
#undef ROUTE

enum { ROWS, COLS, STEPS, TEMP };
typedef struct {
    size_t rows, cols, src, dst;
    bool internal_src, internal_dst;
} Step;

/* Store the scalar cells first to preserve their alignment. */
static Step *steps(const MeshValue *v)
{
    MeshNum *data = v->data.native.payload;
    return (Step *)(void *)(data + v->meta.info.terms_upper);
}

static void destroy(MeshValue *v)
{
    MeshNum *data = v->data.native.payload;
    if (data)
        for (size_t i = 0; i < v->meta.info.terms_upper; ++i)
            mesh_num_clear(v->context, data + i);
}

static MeshApiStatus matrix_meta(const MeshBuiltinRoute *route, const MeshMetadata *a,
                                 const MeshMetadata *b, const MeshRequest *req, MeshMetadata *out)
{
    size_t rows, cols, count, temp, cells, bits = a->info.coefficient_bits_upper;
    if (b && b->info.coefficient_bits_upper > bits)
        bits = b->info.coefficient_bits_upper;
    if (a->kind == MESH_KIND_NUM_VECTOR) {
        const MeshAttr *attr = mesh_native_attr(req, b ? "rank" : "cols", MESH_ATTR_U64);
        if (req->attr_count != 1 || !attr || !attr->as.u64)
            return MESH_INVALID;
        if (attr->as.u64 > SIZE_MAX)
            return MESH_RANGE;
        const size_t k = (size_t)attr->as.u64;
        cells = a->layout[MESH_VECTOR_LENGTH];
        if (!cells || cells % k)
            return MESH_INVALID;
        rows = cells / k;
        cols = k;
        count = 1;
        temp = 0;
        if (b) {
            size_t n = b->layout[MESH_VECTOR_LENGTH];
            if (!n || n % k)
                return MESH_INVALID;
            cols = n / k;
            count = 2;
            temp = k;
            if (!mesh_api_add_size(cells, n, &cells))
                return MESH_RANGE;
        }
    } else {
        rows = a->layout[ROWS];
        cols = a->layout[COLS];
        if (!mesh_api_add_size(a->layout[STEPS], b->layout[STEPS], &count) ||
            !mesh_api_add_size(a->layout[TEMP], b->layout[TEMP], &temp) ||
            !mesh_api_add_size(a->info.terms_upper, b->info.terms_upper, &cells))
            return MESH_RANGE;
        if (!strcmp(route->operation_id, "hmatrix.multiply")) {
            if (cols != b->layout[ROWS])
                return MESH_INVALID;
            if (!mesh_api_add_size(temp, cols, &temp))
                return MESH_RANGE;
            cols = b->layout[COLS];
        } else {
            const bool h = !strcmp(route->operation_id, "hmatrix.hstack");
            const bool v = !strcmp(route->operation_id, "hmatrix.vstack");
            if ((!v && rows != b->layout[ROWS]) || (!h && cols != b->layout[COLS]))
                return MESH_INVALID;
            if ((h && !mesh_api_add_size(cols, b->layout[COLS], &cols)) ||
                (v && !mesh_api_add_size(rows, b->layout[ROWS], &rows)))
                return MESH_RANGE;
        }
    }
    size_t bytes, indices, heap;
    if (!mesh_api_mul_size(cells, sizeof(MeshNum), &bytes) ||
        !mesh_api_mul_size(count, sizeof(Step), &indices) ||
        !mesh_api_add_size(bytes, indices, &bytes) ||
        !mesh_num_heap_bound(Q, bits, cells, &heap))
        return MESH_RANGE;
    *out = mesh_api_metadata(MESH_KIND_HMATRIX, bytes, 0, 0);
    out->layout[ROWS] = rows;
    out->layout[COLS] = cols;
    out->layout[STEPS] = count;
    out->layout[TEMP] = temp;
    out->info.terms_upper = cells;
    /* The rank budget applies to the widest explicitly stored leaf factor. */
    out->info.rank_upper = a->kind == MESH_KIND_NUM_VECTOR ? temp :
                           a->info.rank_upper > b->info.rank_upper ? a->info.rank_upper :
                                                                    b->info.rank_upper;
    out->info.coefficient_bits_upper = bits;
    return mesh_api_add_size(out->retained_bytes, heap, &out->retained_bytes) ? MESH_OK : MESH_RANGE;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *a = inputs[0], *b = route->input_count == 2 ? inputs[1] : NULL;
    if (a->info.domain != Q || (b && b->info.domain != Q))
        return MESH_UNSUPPORTED;
    if (a->kind == MESH_KIND_HMATRIX && req->attr_count)
        return MESH_INVALID;
    size_t cells, bits, extra = 0;
    if (route->output == MESH_KIND_HMATRIX) {
        MeshApiStatus s = matrix_meta(route, a, b, req, out);
        if (s != MESH_OK)
            return s;
        cells = out->info.terms_upper;
        bits = out->info.coefficient_bits_upper;
    } else {
        if (a->layout[COLS] != b->layout[MESH_VECTOR_LENGTH])
            return MESH_INVALID;
        /* A path uses each stored scalar at most once. Clear all input
         * denominators once. At most 2^cells path subsets contribute. */
        cells = a->info.terms_upper;
        size_t xbits, heap;
        if (!mesh_api_mul_size(cells, a->info.coefficient_bits_upper, &bits) ||
            !mesh_api_mul_size(a->layout[COLS], b->info.coefficient_bits_upper, &xbits) ||
            !mesh_api_add_size(bits, xbits, &bits) ||
            !mesh_api_add_size(bits, cells, &bits) ||
            !mesh_api_mul_size(a->layout[TEMP], sizeof(MeshNum), &extra) ||
            !mesh_num_heap_bound(Q, bits, a->layout[TEMP] + 2, &heap) ||
            !mesh_api_add_size(extra, heap, &extra))
            return MESH_RANGE;
        MeshApiStatus s = mesh_vector_metadata(Q, a->layout[ROWS], bits, out);
        if (s != MESH_OK)
            return s;
    }
    size_t unit, scratch, charges;
    if (!out->info.bounds_known || !mesh_num_bound(Q, bits < 32 ? 32 : bits, &unit, &scratch) ||
        !mesh_api_mul_size(cells, 4, &charges) ||
        !mesh_api_mul_size(charges, unit, &bound->work) ||
        !mesh_api_add_size(bound->work, out->info.stored_bytes, &bound->work) ||
        !mesh_api_add_size(out->retained_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, extra, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus coordinates(const MeshValue *v, const MeshNum **data)
{
    size_t n;
    const uint64_t *ids;
    MeshApiStatus s = mesh_vector_view(v, &n, &ids, data);
    if (s == MESH_OK)
        for (size_t i = 0; i < n; ++i)
            if (ids[i] != i)
                return MESH_INVALID;
    return s;
}

static MeshApiStatus copy_cells(MeshContext *ctx, MeshNum *dst, const MeshNum *src, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        MeshApiStatus s = mesh_num_copy(ctx, src + i, dst + i);
        if (s != MESH_OK)
            return s;
    }
    return MESH_OK;
}

static MeshApiStatus leaf(MeshContext *ctx, const MeshValue *a, const MeshValue *b, MeshValue *result)
{
    const MeshNum *u, *v;
    MeshApiStatus s = coordinates(a, &u);
    if (s == MESH_OK && b)
        s = coordinates(b, &v);
    if (s != MESH_OK)
        return s;
    const size_t *shape = result->meta.layout;
    MeshNum *dst = result->data.native.payload;
    Step *p = steps(result);
    if (b) {
        const size_t rank = shape[TEMP];
        *p++ = (Step){.rows = rank, .cols = shape[COLS], .internal_dst = true};
        for (size_t k = 0; k < rank; ++k)
            for (size_t j = 0; j < shape[COLS]; ++j) {
                s = mesh_num_copy(ctx, v + j * rank + k, dst++);
                if (s != MESH_OK)
                    return s;
            }
    }
    *p = (Step){.rows = shape[ROWS], .cols = b ? shape[TEMP] : shape[COLS], .internal_src = b != NULL};
    return copy_cells(ctx, dst, u, a->meta.layout[MESH_VECTOR_LENGTH]);
}

/* Rebase private ranges independently of external row/column slices.
 * For a product, route first's output and second's input to a fresh
 * common slice after both operands' private ranges. */
static MeshApiStatus combine(MeshContext *ctx, const char *op, const MeshValue *a,
                             const MeshValue *b, MeshValue *result)
{
    const bool product = !strcmp(op, "hmatrix.multiply");
    const MeshValue *order[] = {product ? b : a, product ? a : b};
    const size_t link = a->meta.layout[TEMP] + b->meta.layout[TEMP];
    Step *p = steps(result);
    MeshNum *dst = result->data.native.payload;
    for (size_t side = 0; side < 2; ++side) {
        const MeshValue *v = order[side];
        const size_t offset = side ? order[0]->meta.layout[TEMP] : 0;
        for (size_t i = 0; i < v->meta.layout[STEPS]; ++i) {
            Step t = steps(v)[i];
            if (t.internal_src)
                t.src += offset;
            else if (product && side) {
                t.internal_src = true;
                t.src += link;
            } else if (side && !strcmp(op, "hmatrix.hstack"))
                t.src += a->meta.layout[COLS];
            if (t.internal_dst)
                t.dst += offset;
            else if (product && !side) {
                t.internal_dst = true;
                t.dst += link;
            } else if (side && !strcmp(op, "hmatrix.vstack"))
                t.dst += a->meta.layout[ROWS];
            *p++ = t;
        }
        MeshApiStatus s = copy_cells(ctx, dst, v->data.native.payload, v->meta.info.terms_upper);
        if (s != MESH_OK)
            return s;
        dst += v->meta.info.terms_upper;
    }
    return MESH_OK;
}

static MeshApiStatus matvec(MeshContext *ctx, const MeshValue *a, const MeshValue *b,
                            const MeshMetadata *meta, MeshValue **out)
{
    const MeshNum *x;
    MeshApiStatus s = coordinates(b, &x);
    if (s != MESH_OK)
        return s;
    uint64_t *ids;
    MeshNum *y, *temp = NULL;
    s = mesh_vector_new(ctx, meta, out, &ids, &y);
    if (s != MESH_OK)
        return s;
    const size_t n = a->meta.layout[TEMP];
    if (n) {
        s = mesh_api_alloc(ctx, n * sizeof *temp, (void **)&temp);
        if (s != MESH_OK)
            return s;
        memset(temp, 0, n * sizeof *temp);
    }
    for (size_t i = 0; i < a->meta.layout[ROWS]; ++i)
        ids[i] = i;
    const MeshNum *entry = a->data.native.payload;
    for (size_t k = 0; s == MESH_OK && k < a->meta.layout[STEPS]; ++k) {
        const Step t = steps(a)[k];
        const MeshNum *src = (t.internal_src ? temp : x) + t.src;
        MeshNum *dst = (t.internal_dst ? temp : y) + t.dst;
        for (size_t i = 0; i < t.rows && s == MESH_OK; ++i)
            for (size_t j = 0; j < t.cols && s == MESH_OK; ++j) {
                MeshNum term = {0}, sum = {0};
                s = mesh_num_mul(ctx, Q, entry++, src + j, &term);
                if (s == MESH_OK)
                    s = mesh_num_add(ctx, Q, dst + i, &term, &sum);
                mesh_num_clear(ctx, &term);
                if (s == MESH_OK) {
                    mesh_num_clear(ctx, dst + i);
                    dst[i] = sum;
                }
            }
    }
    for (size_t i = 0; i < n; ++i)
        mesh_num_clear(ctx, temp + i);
    mesh_api_free(ctx, temp, n * sizeof *temp);
    if (s == MESH_OK) {
        size_t bits = 0;
        for (size_t i = 0; i < a->meta.layout[ROWS]; ++i) {
            size_t width = mesh_num_bits(Q, y + i);
            if (width > bits)
                bits = width;
        }
        (*out)->meta.info.coefficient_bits_upper = bits;
    }
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route,
                         const MeshValue *const *inputs, const MeshRequest *req, MeshValue **out)
{
    const MeshValue *a = inputs[0], *b = route->input_count == 2 ? inputs[1] : NULL;
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, (const MeshMetadata *[]){&a->meta, b ? &b->meta : NULL},
                            req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s != MESH_OK)
        return s;
    const bool apply = meta.kind == MESH_KIND_NUM_VECTOR;
#ifdef MESH_BENCH_RECOUNT
    size_t coefficient_bytes;
    if (apply)
        coefficient_bytes = a->data.native.bytes - a->meta.layout[STEPS] * sizeof(Step);
    else
        coefficient_bytes = meta.info.stored_bytes - meta.layout[STEPS] * sizeof(Step);
    mesh_recount_expected((coefficient_bytes / sizeof(MeshNum)) * 16);
#endif
    s = mesh_api_charge(ctx, 16 * (apply ? a->meta.info.terms_upper : meta.info.terms_upper));
    if (s != MESH_OK)
        return s;
    MeshValue *result = NULL;
    if (apply)
        s = matvec(ctx, a, b, &meta, &result);
    else {
        s = mesh_native_new(ctx, &meta, meta.info.stored_bytes, &result);
        if (s == MESH_OK)
            s = a->meta.kind == MESH_KIND_NUM_VECTOR ? leaf(ctx, a, b, result)
                                                    : combine(ctx, route->operation_id, a, b, result);
    }
    if (s != MESH_OK) {
        mesh_value_release(result);
        return s;
    }
    *out = result;
    return MESH_OK;
}

const MeshNativeModule mesh_hmatrix_module = {
    routes, sizeof routes / sizeof routes[0], NULL, probe, run, NULL, NULL, destroy, NULL};
