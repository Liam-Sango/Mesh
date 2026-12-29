/* S95. Extend the greedy prefix to a full basis to check the claimed rank.
 * For independent sets only the nonnegative prefix is published. */
#include "specialists/linear/dense_q.h"
#include <string.h>

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S95", "S95.matroid.graphic_independent.v1", "matroid.graphic_independent", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_matroid_module, false},
    {"S95", "S95.matroid.graphic_basis.v1", "matroid.graphic_basis", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_matroid_module, false},
    {"S95", "S95.matroid.linear_independent.v1", "matroid.linear_independent", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_matroid_module, false},
    {"S95", "S95.matroid.linear_basis.v1", "matroid.linear_basis", 2,
     {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT, &mesh_matroid_module, false}
};

typedef struct {
    bool graphic, basis;
    size_t m, rank, rows, cells, bytes, steps;
} Matroid;

static MeshApiStatus plan(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                          const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound, Matroid *p)
{
    const MeshAttr *rank = mesh_native_attr(req, "rank", MESH_ATTR_U64);
    if (!rank || req->attr_count != 1)
        return MESH_INVALID;
    if (inputs[0]->info.domain != Q || inputs[1]->info.domain != Q)
        return MESH_UNSUPPORTED;
    const size_t n = inputs[0]->layout[MESH_VECTOR_LENGTH], m = inputs[1]->layout[MESH_VECTOR_LENGTH];
    const bool graphic = !strcmp(route->operation_id, "matroid.graphic_independent") ||
                         !strcmp(route->operation_id, "matroid.graphic_basis");
    if (graphic ? !n || !(n % 2) || n / 2 != m : (m ? !n || n % m : n != 0))
        return MESH_INVALID;
    size_t d = graphic || !m ? 0 : n / m;
    if (rank->as.u64 > m || (!graphic && rank->as.u64 > d))
        return MESH_INVALID;
    const size_t r = (size_t)rank->as.u64;
    size_t cells = 0, bits = inputs[0]->info.coefficient_bits_upper, linear = 0;
    if (d) {
        /* One extra column detects rank > r. Residuals and normalized
         * entries are ratios of minors of order at most k. Clear the
         * denominators on their common k-by-k support. A temporary
         * product uses two ratios before the next cancellation. */
        size_t k = r == d ? d : r + 1, extra;
        if (!mesh_api_mul_size(d, r + 1, &cells) ||
            !mesh_api_mul_size(k, bits, &bits) ||
            !mesh_api_mul_size(k, mesh_api_ceil_log2(k), &extra) ||
            !mesh_api_mul_size(k, bits, &bits) ||
            !mesh_api_add_size(bits, extra + 1, &bits) ||
            !mesh_api_mul_size(bits, 2, &bits) ||
            !mesh_api_mul_size(cells, m, &linear) ||
            !mesh_api_mul_size(linear, 8, &linear))
            return MESH_RANGE;
    }
    if (bits < inputs[1]->info.coefficient_bits_upper)
        bits = inputs[1]->info.coefficient_bits_upper;
    /* Two stable sorts (at most 2m endpoints and m weights), union
     * by size with logarithmic depth, validation, output and elimination. */
    size_t bytes, steps;
    if (!mesh_api_mul_size(m, (graphic ? 10 : 3) * sizeof(size_t), &bytes) ||
        !mesh_api_mul_size(m, 32 + 16 * mesh_api_ceil_log2(m ? m : 1), &steps) ||
        !mesh_api_add_size(steps, linear, &steps) ||
        !mesh_api_add_size(steps, 4, &steps))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, m, 1, out);
    if (s == MESH_OK)
        s = dense_bound(out, bits ? bits : 1, steps, cells, bound);
    if (s != MESH_OK)
        return s;
    if (!mesh_api_add_size(bound->live_bytes, bytes, &bound->live_bytes))
        return MESH_RANGE;
    *p = (Matroid){graphic, strstr(route->operation_id, "_basis") != NULL,
                   m, r, d, cells, bytes, steps};
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    Matroid p;
    return plan(route, inputs, req, out, bound, &p);
}

static MeshApiStatus sort_indices(MeshContext *ctx, const MeshNum *keys, size_t n,
                                  size_t *order, size_t *tmp)
{
    for (size_t i = 0; i < n; ++i)
        order[i] = i;
    for (size_t width = 1; width < n; width *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * width) {
            size_t mid = lo + width < n ? lo + width : n;
            size_t hi = lo + 2 * width < n ? lo + 2 * width : n;
            size_t a = lo, b = mid;
            for (size_t i = lo; i < hi; ++i) {
                int cmp = 0;
                if (a < mid && b < hi) {
                    MeshApiStatus s = mesh_num_compare(ctx, Q, keys + order[a], keys + order[b], &cmp);
                    if (s != MESH_OK)
                        return s;
                }
                tmp[i] = b == hi || (a < mid && cmp >= 0) ? order[a++] : order[b++];
            }
        }
        memcpy(order, tmp, n * sizeof *tmp);
    }
    return MESH_OK;
}

static size_t root(const size_t *parent, size_t i)
{
    while (parent[i] != i)
        i = parent[i];
    return i;
}

/* Compress only incident vertices. A large number of isolated vertices
 * in the count field never dictates storage or running time. */
static MeshApiStatus forest(MeshContext *ctx, const Matroid *p, const MeshNum *graph,
                            const MeshNum *weights, size_t *order, MeshNum *answer)
{
    int64_t vertices;
    if (mesh_num_get_i64(Q, graph, &vertices) != MESH_OK || vertices < 0)
        return MESH_INVALID;
    if (!p->m)
        return MESH_OK;
    size_t n = 2 * p->m, *tmp = order + n, *id = tmp + n, *parent = id + n, *size = parent + n;
    MeshApiStatus s = sort_indices(ctx, graph + 1, n, order, tmp);
    if (s != MESH_OK)
        return s;
    int64_t last = -1;
    size_t count = 0;
    for (size_t i = 0; i < n; ++i) {
        int64_t v;
        if (mesh_num_get_i64(Q, graph + 1 + order[i], &v) != MESH_OK || v < 0 || v >= vertices)
            return MESH_INVALID;
        if (v != last) {
            parent[count] = count;
            size[count++] = 1;
            last = v;
        }
        id[order[i]] = count - 1;
    }
    s = sort_indices(ctx, weights, p->m, order, tmp);
    size_t rank = 0;
    for (size_t i = 0; s == MESH_OK && i < p->m; ++i) {
        size_t j = order[i], a = root(parent, id[2*j]), b = root(parent, id[2*j+1]);
        if (a == b)
            continue;
        if (size[a] < size[b]) {
            size_t old = a;
            a = b;
            b = old;
        }
        parent[b] = a;
        size[a] += size[b];
        ++rank;
        if (p->basis || weights[j].numerator.sign >= 0)
            s = mesh_num_i64(ctx, Q, 1, answer + j);
    }
    return s == MESH_OK && rank != p->rank ? MESH_GUARANTEE : s;
}

/* Prior pivot coordinates vanish in each normalized basis column.
 * The new pivot may occur anywhere among the remaining coordinates. */
static MeshApiStatus reduce_column(MeshContext *ctx, MeshNum *column, size_t d,
                                   const MeshNum *basis, size_t pivot)
{
    if (mesh_num_is_zero(Q, column + pivot))
        return MESH_OK;
    for (size_t i = 0; i < d; ++i) {
        if (i == pivot || mesh_num_is_zero(Q, basis + i))
            continue;
        MeshNum term = {0}, next = {0};
        MeshApiStatus s = mesh_num_mul(ctx, Q, basis + i, column + pivot, &term);
        if (s == MESH_OK)
            s = mesh_num_sub(ctx, Q, column + i, &term, &next);
        mesh_num_clear(ctx, &term);
        if (s != MESH_OK)
            return s;
        mesh_num_clear(ctx, column + i);
        column[i] = next;
    }
    mesh_num_clear(ctx, column + pivot);
    return MESH_OK;
}

static MeshApiStatus columns(MeshContext *ctx, const Matroid *p, const MeshNum *data,
                             const MeshNum *weights, size_t *order, MeshNum *answer)
{
    const size_t d = p->rows;
    size_t *pivots = order + 2 * p->m;
    MeshApiStatus s = sort_indices(ctx, weights, p->m, order, order + p->m);
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, p->cells * sizeof(MeshNum), &storage);
    if (s != MESH_OK)
        return s;
    MeshNum *matrix = storage;
    memset(matrix, 0, p->cells * sizeof *matrix);
    size_t rank = 0;
    for (size_t i = 0; s == MESH_OK && i < p->m; ++i) {
        size_t j = order[i];
        MeshNum *column = matrix + rank * d;
        for (size_t k = 0; s == MESH_OK && k < d; ++k)
            s = mesh_num_copy(ctx, data + j*d + k, column + k);
        for (size_t k = 0; s == MESH_OK && k < rank; ++k)
            s = reduce_column(ctx, column, d, matrix + k*d, pivots[k]);
        if (s != MESH_OK)
            break;
        size_t a = 0;
        while (a < d && mesh_num_is_zero(Q, column + a))
            ++a;
        if (a == d) {
            dense_clear(ctx, column, d);
            continue;
        }
        if (rank == p->rank) {
            s = MESH_GUARANTEE;
            break;
        }
        pivots[rank++] = a;
        for (size_t k = a + 1; s == MESH_OK && k < d; ++k) {
            MeshNum normalized = {0};
            s = mesh_num_div(ctx, Q, column + k, column + a, &normalized);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, column + k);
                column[k] = normalized;
            }
        }
        /* The unit pivot is implicit in reduce_column. */
        mesh_num_clear(ctx, column + a);
        if (s == MESH_OK && (p->basis || weights[j].numerator.sign >= 0))
            s = mesh_num_i64(ctx, Q, 1, answer + j);
    }
    dense_clear(ctx, matrix, p->cells);
    mesh_api_free(ctx, storage, p->cells * sizeof *matrix);
    return s == MESH_OK && rank != p->rank ? MESH_GUARANTEE : s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta, &inputs[1]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    Matroid p;
    MeshApiStatus s = plan(route, in, req, &meta, &bound, &p);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, p.steps);
    const MeshNum *data = NULL, *weights = NULL;
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &data);
    if (s == MESH_OK)
        s = dense_entries(inputs[1], &weights);
    MeshValue *result = NULL;
    MeshNum *answer = NULL;
    uint64_t *ids = NULL;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &meta, &result, &ids, &answer);
    if (s != MESH_OK)
        return s;
    for (size_t i = 0; i < p.m; ++i)
        ids[i] = i;
    void *storage = NULL;
    if (p.bytes)
        s = mesh_api_alloc(ctx, p.bytes, &storage);
    if (s == MESH_OK && p.graphic)
        s = forest(ctx, &p, data, weights, storage, answer);
    else if (s == MESH_OK && p.m)
        s = columns(ctx, &p, data, weights, storage, answer);
    if (storage)
        mesh_api_free(ctx, storage, p.bytes);
    if (s == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    return s;
}

const MeshNativeModule mesh_matroid_module = {routes, 4, NULL, probe, run, NULL, NULL, NULL, NULL};
