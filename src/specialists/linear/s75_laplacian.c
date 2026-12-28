/* S75. Ground a positive undirected network and retain the S67 factor.
 * For connected graphs the grounded quadratic form is strictly positive.
 * A disconnected component would instead give a null indicator vector. */
#include "specialists/linear/pattern.h"
#include <mesh/formats/laplacian.h>

#define Q MESH_DOMAIN_Q

typedef struct {
    MeshValue *factor;
    size_t anchor;
} Network;

typedef struct {
    size_t row, column, edge;
} Contribution;

static void destroy(MeshValue *value)
{
    Network *net = value->data.native.payload;
    if (net)
        mesh_value_release(net->factor);
}

/* Stable counting passes group parallel contributions without allocating
 * a dense vertex-by-vertex accumulator. */
static void scatter(const Contribution *src, Contribution *dst, size_t count,
                    size_t *offset, size_t n, bool rows)
{
    memset(offset, 0, (n + 1) * sizeof *offset);
    for (size_t i = 0; i < count; ++i)
        ++offset[1 + (rows ? src[i].row : src[i].column)];
    for (size_t i = 1; i <= n; ++i)
        offset[i] += offset[i - 1];
    for (size_t i = 0; i < count; ++i)
        dst[offset[rows ? src[i].row : src[i].column]++] = src[i];
}

static size_t grounded(size_t vertex, size_t anchor)
{
    return vertex - (vertex > anchor);
}

static MeshApiStatus accumulate(MeshContext *ctx, MeshNum *sum, const MeshNum *x, bool subtract)
{
    MeshNum next = {0};
    MeshApiStatus s = subtract ? mesh_num_sub(ctx, Q, sum, x, &next)
                               : mesh_num_add(ctx, Q, sum, x, &next);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, sum);
        *sum = next;
    }
    return s;
}

static MeshApiStatus assemble(MeshContext *ctx, const MeshLaplacianInput *p,
                              Contribution *a, size_t *offset, MeshValue **out)
{
    const size_t n = p->vertices - 1;
    size_t count = 0;
    for (size_t i = 0; i < p->edges; ++i) {
        size_t u = p->from[i], v = p->to[i];
        if (u > n || v > n || u == v)
            return MESH_INVALID;
        size_t j = grounded(u, p->anchor), k = grounded(v, p->anchor);
        if (u != p->anchor)
            a[count++] = (Contribution){j, j, i};
        if (v != p->anchor)
            a[count++] = (Contribution){k, k, i};
        if (u != p->anchor && v != p->anchor) {
            a[count++] = (Contribution){j, k, i};
            a[count++] = (Contribution){k, j, i};
        }
    }
    scatter(a, a + count, count, offset, n, false);
    scatter(a + count, a, count, offset, n, true);
    size_t nnz = 0;
    for (size_t i = 0; i < count; ++i)
        if (!i || a[i].row != a[i - 1].row || a[i].column != a[i - 1].column)
            ++nnz;
    size_t bytes;
    if (!mesh_api_mul_size(nnz, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, mesh_matrix_csr_index_bytes(n, nnz), &bytes))
        return MESH_RANGE;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_CSR, bytes, 0, 0);
    meta.layout[MESH_MATRIX_ROWS] = meta.layout[MESH_MATRIX_COLUMNS] = n;
    meta.layout[MESH_CSR_NNZ] = meta.info.terms_upper = nnz;
    meta.info.domain = Q;
    meta.info.coefficient_bits_upper = 0;
    MeshValue *csr = NULL;
    MeshApiStatus s = mesh_native_new(ctx, &meta, bytes, &csr);
    if (s != MESH_OK)
        return s;
    size_t *rows = mesh_matrix_rowptr(csr), *cols = mesh_matrix_colidx(csr);
    MeshNum *cells = mesh_matrix_csrvalues(csr);
    size_t pos = 0;
    for (size_t i = 0; i < count && s == MESH_OK;) {
        size_t r = a[i].row, c = a[i].column;
        ++rows[r + 1];
        cols[pos] = c;
        do {
            MeshNum w = {0};
            s = mesh_num_import(ctx, Q, p->conductance + a[i].edge, &w);
            if (s == MESH_OK && w.numerator.sign <= 0)
                s = MESH_INVALID;
            if (s == MESH_OK)
                s = accumulate(ctx, cells + pos, &w, r != c);
            mesh_num_clear(ctx, &w);
            ++i;
        } while (s == MESH_OK && i < count && a[i].row == r && a[i].column == c);
        size_t bits = mesh_num_bits(Q, cells + pos);
        if (bits > csr->meta.info.coefficient_bits_upper)
            csr->meta.info.coefficient_bits_upper = bits;
        if (!mesh_api_add_size(csr->meta.retained_bytes, mesh_num_heap_bytes(cells + pos),
                               &csr->meta.retained_bytes))
            s = MESH_RANGE;
        ++pos;
    }
    for (size_t i = 1; i <= n; ++i)
        rows[i] += rows[i - 1];
    if (s == MESH_OK)
        s = mesh_api_check_metadata(ctx, &csr->meta);
    if (s == MESH_OK)
        *out = csr;
    else
        mesh_value_release(csr);
    return s;
}

static MeshApiStatus import_network(MeshContext *ctx, const char *id, const void *raw, size_t size,
                                    MeshValue **out)
{
    if (strcmp(id, "linear.laplacian@1"))
        return MESH_UNSUPPORTED;
    if (!raw || size != sizeof(MeshLaplacianInput))
        return MESH_INVALID;
    const MeshLaplacianInput *p = raw;
    if (p->vertices < 2 || p->anchor >= p->vertices || !p->edges ||
        !p->from || !p->to || !p->conductance)
        return MESH_INVALID;
    size_t bytes, scratch, order_bytes, work;
    size_t n = p->vertices - 1;
    if (!mesh_api_mul_size(p->edges, 8 * sizeof(Contribution), &bytes) ||
        !mesh_api_mul_size(p->vertices, sizeof(size_t), &scratch) ||
        !mesh_api_mul_size(n, sizeof(uint64_t), &order_bytes) ||
        !mesh_api_add_size(bytes, scratch, &scratch) ||
        !mesh_api_add_size(scratch, order_bytes, &work) ||
        !mesh_api_mul_size(work, 4, &work))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    Contribution *a = NULL;
    MeshValue *matrix = NULL, *pattern = NULL, *factor = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, scratch, (void **)&a);
    if (s == MESH_OK)
        s = assemble(ctx, p, a, (size_t *)(void *)((unsigned char *)a + bytes), &matrix);
    mesh_api_free(ctx, a, scratch);

    uint64_t *order = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, order_bytes, (void **)&order);
    if (s == MESH_OK) {
        for (size_t i = 0; i < n; ++i)
            order[i] = i;
        /* In natural order a clique of later neighbours lies inside
         * the current band. Fill cannot increase its width. */
        size_t width = 0;
        const size_t *rows = mesh_matrix_rowptr(matrix), *cols = mesh_matrix_colidx(matrix);
        for (size_t i = 0; i < n; ++i) {
            if (rows[i] < rows[i + 1]) {
                size_t last = cols[rows[i + 1] - 1];
                if (last > i && last - i > width)
                    width = last - i;
            }
        }
        const MeshAttr attrs[] = {{"order", MESH_ATTR_U64_LIST, {.u64_list = {order, n}}},
                                  {"width", MESH_ATTR_U64, {.u64 = width}}};
        const MeshRequest req = {"linear.elimination_pattern", attrs, 2};
        const MeshBuiltinRoute route = {.output = MESH_KIND_PATTERN};
        s = mesh_pattern_run(ctx, &route, (const MeshValue *[]){matrix}, &req, &pattern);
    }
    mesh_api_free(ctx, order, order_bytes);
    if (s == MESH_OK) {
        const MeshRequest req = {.operation_id = "linear.ldlt"};
        const MeshBuiltinRoute route = {.output = MESH_KIND_LDLT};
        s = mesh_ldlt_run(ctx, &route, (const MeshValue *[]){matrix, pattern}, &req, &factor);
    }
    mesh_value_release(pattern);
    mesh_value_release(matrix);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_LAPLACIAN, sizeof(Network), 0, 0);
    memcpy(m.layout, factor->meta.layout, sizeof m.layout);
    m.info.terms_upper = factor->meta.info.terms_upper;
    m.info.coefficient_bits_upper = factor->meta.info.coefficient_bits_upper;
    if (!mesh_api_add_size(m.retained_bytes, factor->meta.retained_bytes, &m.retained_bytes) ||
        !mesh_api_add_size(m.info.stored_bytes, factor->meta.info.stored_bytes, &m.info.stored_bytes))
        s = MESH_RANGE;
    if (s == MESH_OK)
        s = mesh_native_new(ctx, &m, sizeof(Network), out);
    if (s == MESH_OK)
        *(Network *)(*out)->data.native.payload = (Network){factor, p->anchor};
    else
        mesh_value_release(factor);
    return s;
}

static const MeshBuiltinRoute solve_route = {.output = MESH_KIND_NUM_VECTOR};
static const MeshRequest solve_request = {.operation_id = "linear.solve"};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    size_t n = in[0]->layout[PATTERN_N], bits = 1;
    if (route->input_count == 1) {
        const MeshAttr *source = mesh_native_attr(req, "source", MESH_ATTR_U64);
        const MeshAttr *sink = mesh_native_attr(req, "sink", MESH_ATTR_U64);
        if (!source || !sink || req->attr_count != 2)
            return MESH_INVALID;
        if (source->as.u64 > n || sink->as.u64 > n)
            return MESH_RANGE;
    } else {
        if (in[1]->info.domain != Q || in[1]->layout[MESH_VECTOR_LENGTH] != n + 1)
            return MESH_INVALID;
        bits = in[1]->info.coefficient_bits_upper;
        if (!strcmp(route->operation_id, "network.potential")) {
            const MeshAttr *vertex = mesh_native_attr(req, "vertex", MESH_ATTR_U64);
            if (!vertex || req->attr_count != 1)
                return MESH_INVALID;
            if (vertex->as.u64 > n)
                return MESH_RANGE;
        } else if (req->attr_count)
            return MESH_INVALID;
    }
    MeshMetadata rhs, solution;
    MeshApiStatus s = mesh_vector_metadata(Q, n, bits, &rhs);
    if (s == MESH_OK)
        s = mesh_ldlt_probe(&solve_route, (const MeshMetadata *[]){in[0], &rhs},
                            &solve_request, &solution, bound);
    if (s != MESH_OK)
        return s;
    /* The S67 minor bound includes the common solution denominator.
     * Multiplying by every load denominator also clears any partial
     * energy sum, including a prefix used to check charge balance. */
    size_t width = solution.info.coefficient_bits_upper, unit, scratch, heap;
    if (!mesh_matrix_matrix_add_work(n + 1, bits, &width) ||
        !mesh_api_add_size(width, mesh_api_ceil_log2(n + 1) + 2, &width) ||
        !mesh_num_bound(Q, width, &unit, &scratch) || !mesh_num_heap_bound(Q, width, 4, &heap))
        return MESH_RANGE;
    *out = mesh_native_scalar_metadata(Q, width);
    if (!out->info.bounds_known || !mesh_api_add_size(bound->work, rhs.info.stored_bytes, &bound->work) ||
        !mesh_matrix_matrix_add_work(n + 1, 256, &bound->work) ||
        !mesh_matrix_matrix_add_work(5 * n + 6, unit, &bound->work) ||
        !mesh_api_add_size(bound->live_bytes, rhs.retained_bytes, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, scratch, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, heap, &bound->live_bytes) ||
        !mesh_api_add_size(bound->live_bytes, out->retained_bytes, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus make_load(MeshContext *ctx, const MeshValue *load, size_t anchor,
                               size_t source, size_t sink, size_t n, MeshValue **rhs)
{
    size_t length;
    const uint64_t *labels = NULL;
    const MeshNum *b = NULL;
    MeshMetadata meta;
    MeshApiStatus s = mesh_vector_metadata(Q, n, load ? load->meta.info.coefficient_bits_upper : 1, &meta);
    if (s == MESH_OK && load)
        s = mesh_vector_view(load, &length, &labels, &b);
    MeshNum *f, sum = {0};
    uint64_t *ids;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, &meta, rhs, &ids, &f);
    for (size_t i = 0; s == MESH_OK && i <= n; ++i) {
        if (b)
            s = labels[i] == i ? accumulate(ctx, &sum, b + i, false) : MESH_INVALID;
        if (s != MESH_OK || i == anchor)
            continue;
        size_t k = grounded(i, anchor);
        ids[k] = k;
        s = b ? mesh_num_copy(ctx, b + i, f + k)
              : mesh_num_i64(ctx, Q, (i == source) - (i == sink), f + k);
    }
    if (s == MESH_OK && !mesh_num_is_zero(Q, &sum))
        s = MESH_INVALID;
    mesh_num_clear(ctx, &sum);
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshValue *load = route->input_count == 2 ? in[1] : NULL;
    const MeshMetadata *im[] = {&in[0]->meta, load ? &load->meta : NULL};
    MeshMetadata result;
    MeshApiBound budget;
    MeshApiStatus s = probe(route, im, req, &result, &budget);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, budget.work, budget.live_bytes);
    if (s != MESH_OK)
        return s;
    const Network *net = in[0]->data.native.payload;
    size_t n = im[0]->layout[PATTERN_N], anchor = net->anchor;
    const MeshAttr *vertex = mesh_native_attr(req, "vertex", MESH_ATTR_U64);
    size_t source = load ? anchor : (size_t)mesh_native_attr(req, "source", MESH_ATTR_U64)->as.u64;
    size_t sink = load ? anchor : (size_t)mesh_native_attr(req, "sink", MESH_ATTR_U64)->as.u64;
    MeshValue *rhs = NULL, *x = NULL;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_expected(net->factor->meta.layout[PATTERN_N] * 64 + 64);
#endif
    s = mesh_api_charge(ctx, (n + 1) * 64);
    if (s == MESH_OK)
        s = make_load(ctx, load, anchor, source, sink, n, &rhs);
    if (s == MESH_OK)
        s = mesh_ldlt_run(ctx, &solve_route, (const MeshValue *[]){net->factor, rhs}, &solve_request, &x);
    const MeshNum *values, *f;
    const uint64_t *ids;
    MeshNum answer = {0};
    if (s == MESH_OK)
        s = mesh_vector_view(x, &n, &ids, &values);
    if (s == MESH_OK && vertex) {
        size_t i = (size_t)vertex->as.u64;
        if (i != anchor)
            s = mesh_num_copy(ctx, values + grounded(i, anchor), &answer);
    } else if (s == MESH_OK) {
        /* With a unit source and sink, b^T x is the voltage drop. */
        s = mesh_vector_view(rhs, &n, &ids, &f);
        for (size_t i = 0; s == MESH_OK && i < n; ++i)
            s = mesh_matrix_add_product(ctx, Q, &answer, f + i, values + i);
    }
    if (s == MESH_OK)
        s = mesh_native_number(ctx, Q, &answer, out);
    mesh_num_clear(ctx, &answer);
    mesh_value_release(x);
    mesh_value_release(rhs);
    return s;
}

static const MeshBuiltinRoute routes[] = {
    {"S75", "S75.network.potential.v1", "network.potential", 2,
     {MESH_KIND_LAPLACIAN, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT, &mesh_laplacian_module, false},
    {"S75", "S75.network.energy.v1", "network.energy", 2,
     {MESH_KIND_LAPLACIAN, MESH_KIND_NUM_VECTOR}, MESH_KIND_NUM_Q,
     MESH_PRECISION_EXACT, &mesh_laplacian_module, false},
    {"S75", "S75.network.resistance.v1", "network.resistance", 1,
     {MESH_KIND_LAPLACIAN}, MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, &mesh_laplacian_module, false}
};

const MeshNativeModule mesh_laplacian_module = {
    routes, sizeof routes / sizeof routes[0], import_network, probe, run, NULL, NULL, destroy, NULL};
