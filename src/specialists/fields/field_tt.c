/* Turn a projection, point set or tile into a sequence of core contractions. Only requested
 * output coordinates need to be enumerated. */
#include "api/native.h"
#include "specialists/linear/tensor.h"
#include "core/vector.h"

#include <string.h>

typedef enum { PROJECT, POINTS, TILE, PROJECTED_TILE } Operation;

typedef struct {
    Operation operation;
    const MeshAttr *axes, *points, *starts, *sizes;
    size_t kept, rows;
} Query;

typedef struct {
    MeshTensorTrainView train;
    bool *removed;
    size_t *offset;
    MeshNum *summed;
} Prepared;

static Operation operation(const MeshRequest *request)
{
    if (!strcmp(request->operation_id, "field.project"))
        return PROJECT;
    if (!strcmp(request->operation_id, "field.sample_points"))
        return POINTS;
    if (!strcmp(request->operation_id, "field.materialize_projected_tile"))
        return PROJECTED_TILE;
    return TILE;
}

static MeshApiStatus query_shape(size_t axes, const MeshRequest *request, Query *q)
{
    *q = (Query){.operation = operation(request), .kept = axes, .rows = 1};
    if (q->operation == PROJECT || q->operation == PROJECTED_TILE) {
        q->axes = mesh_native_attr(request, "axes", MESH_ATTR_U64_LIST);
        if (!q->axes || q->axes->as.u64_list.length > axes)
            return MESH_INVALID;
        q->kept -= q->axes->as.u64_list.length;
    }
    if (q->operation == PROJECT)
        return request->attr_count == 1 ? MESH_OK : MESH_INVALID;
    if (q->operation == POINTS) {
        q->points = mesh_native_attr(request, "points", MESH_ATTR_U64_LIST);
        const MeshAttr *count = mesh_native_attr(request, "count", MESH_ATTR_U64);
        size_t elements;
        if (request->attr_count != 2 || !q->points || !count || count->as.u64 > SIZE_MAX ||
            !mesh_api_mul_size(axes, (size_t)count->as.u64, &elements) ||
            elements != q->points->as.u64_list.length)
            return MESH_INVALID;
        q->rows = (size_t)count->as.u64;
    } else {
        q->starts = mesh_native_attr(request, "starts", MESH_ATTR_U64_LIST);
        q->sizes = mesh_native_attr(request, "sizes", MESH_ATTR_U64_LIST);
        if (request->attr_count != (q->axes ? 3u : 2u) || !q->starts || !q->sizes ||
            q->starts->as.u64_list.length != q->kept || q->sizes->as.u64_list.length != q->kept)
            return MESH_INVALID;
        for (size_t i = 0; i < q->kept; ++i) {
            const uint64_t dim = q->sizes->as.u64_list.data[i];
            if (dim > SIZE_MAX || !mesh_api_mul_size(q->rows, (size_t)dim, &q->rows))
                return MESH_BUDGET;
        }
    }
    return MESH_OK;
}

static MeshApiStatus field_tt_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *request, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const MeshMetadata *tt = in[0];
    const size_t n = tt->layout[MESH_TRAIN_AXES], length = tt->layout[MESH_TRAIN_CELLS],
                 rank = tt->layout[MESH_TRAIN_MAX_RANK];
    const MeshDomain d = tt->info.domain;
    if (d != MESH_DOMAIN_Q && d != MESH_DOMAIN_Z && d != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    Query query;
    MeshApiStatus status = query_shape(n, request, &query);
    if (status != MESH_OK)
        return status;
    if (query.operation == PROJECT && query.kept == n) {
        *out = *tt;
        *bound = (MeshApiBound){1, 0};
        return MESH_OK;
    }
    size_t bits = 64, count, ops, square, scratch, step, temp, heap;
    if (!mesh_api_mul_size(rank, rank, &square) ||
        (d != MESH_DOMAIN_INTERVAL && !mesh_tensor_tt_reduction_bits(tt, NULL, &bits)))
        return MESH_BUDGET;
    /* Projection seeds a gap or scalar transfer with one. Point and tile
     * queries do the same for each requested row of a nonempty train. */
    if (n && query.rows && !bits)
        bits = 1;
    if (query.operation == PROJECT) {
        /* A retained core absorbs the gap on its left. Its right bond
         * survives or becomes one at the trailing boundary. Thus only
         * the left bond can grow, by at most rank. The two dense gap
         * matrices are accounted for separately in scratch below. */
        if (!mesh_api_mul_size(length, rank, &count) || !mesh_api_mul_size(count, square, &ops))
            return MESH_BUDGET;
        if (!query.kept)
            count = 1;
        status = mesh_tensor_tt_metadata(d, query.kept, count, query.kept > 1 ? rank : 1, bits, out);
    } else {
        if (!mesh_api_add_size(query.rows, 1, &ops) || !mesh_api_mul_size(ops, length, &ops))
            return MESH_BUDGET;
        status = mesh_vector_metadata(d, query.rows, bits, out);
    }
    if (status != MESH_OK)
        return status;
    /* Each requested axis starts a fresh search through the axis IDs. */
    size_t searches;
    if (!mesh_api_mul_size(n, n - query.kept, &searches) ||
        !mesh_api_mul_size(square, 2, &scratch) || !mesh_api_add_size(scratch, length, &scratch) ||
        !mesh_api_add_size(scratch, 3 * rank, &scratch) || !mesh_num_heap_bound(d, bits, scratch, &heap) ||
        !mesh_api_mul_size(scratch, sizeof(MeshNum), &scratch) ||
        !mesh_api_add_size(scratch, heap, &scratch) || !mesh_api_mul_size(n, 9 * sizeof(uint64_t), &temp) ||
        !mesh_api_add_size(scratch, temp, &scratch) || !mesh_num_bound(d, bits, &step, &temp) ||
        !mesh_api_add_size(ops, length, &ops) || !mesh_api_add_size(ops, n, &ops) ||
        !mesh_api_add_size(ops, 1, &ops) || !mesh_api_mul_size(ops, 8, &ops) ||
        !mesh_api_mul_size(ops, step, &bound->work) ||
        !mesh_api_add_size(bound->work, searches, &bound->work) ||
        !mesh_api_add_size(bound->work, scratch, &bound->work) ||
        !mesh_api_add_size(bound->work, out->retained_bytes, &bound->work) ||
        !mesh_api_add_size(bound->work, 1024, &bound->work) || !mesh_api_mul_size(temp, 8, &temp) ||
        !mesh_api_add_size(scratch, temp, &scratch) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &bound->live_bytes))
        return MESH_BUDGET;
    return MESH_OK;
}

static void *array(MeshContext *ctx, size_t count, size_t width, MeshApiStatus *s)
{
    if (*s != MESH_OK || !count)
        return NULL;
    size_t bytes;
    if (!mesh_api_mul_size(count, width, &bytes)) {
        *s = MESH_BUDGET;
        return NULL;
    }
    void *out = NULL;
    *s = mesh_api_charge(ctx, bytes);
    if (*s == MESH_OK)
        *s = mesh_api_alloc(ctx, bytes, &out);
    if (*s == MESH_OK)
        memset(out, 0, bytes);
    return out;
}

static void clear(MeshContext *ctx, MeshNum *values, size_t count)
{
    if (values)
        for (size_t i = 0; i < count; ++i)
            mesh_num_clear(ctx, &values[i]);
}

static void free_nums(MeshContext *ctx, MeshNum *values, size_t count)
{
    clear(ctx, values, count);
    mesh_api_free(ctx, values, count * sizeof *values);
}

static MeshApiStatus add(MeshContext *ctx, MeshDomain d, MeshNum *total, const MeshNum *b)
{
    MeshNum sum = {0};
    MeshApiStatus s = mesh_num_add(ctx, d, total, b, &sum);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, total);
        *total = sum;
    }
    return s;
}

static MeshApiStatus multiply_add(MeshContext *ctx, MeshDomain d, MeshNum *total, const MeshNum *a,
                                  const MeshNum *b)
{
    MeshNum product = {0};
    MeshApiStatus s = mesh_num_mul(ctx, d, a, b, &product);
    if (s == MESH_OK)
        s = add(ctx, d, total, &product);
    mesh_num_clear(ctx, &product);
    return s;
}

static MeshApiStatus prepare(MeshContext *ctx, MeshDomain d, Prepared *p, const Query *query)
{
    const MeshTensorTrainView *tt = &p->train;
    const size_t n = tt->axis_count;
    MeshApiStatus s = MESH_OK;
    p->removed = array(ctx, n, sizeof *p->removed, &s);
    p->offset = array(ctx, n, sizeof *p->offset, &s);
    if (query->axes && query->axes->as.u64_list.length)
        p->summed = array(ctx, tt->coefficient_count, sizeof *p->summed, &s);
    if (s != MESH_OK)
        return s;
    for (size_t k = 0; query->axes && k < query->axes->as.u64_list.length; ++k) {
        const uint64_t id = query->axes->as.u64_list.data[k];
        size_t i = 0;
        while (i < n && tt->axis_ids[i] != id)
            ++i;
        if (i == n || p->removed[i])
            return MESH_INVALID;
        p->removed[i] = true;
    }
    for (size_t i = 0, offset = 0; s == MESH_OK && i < n; ++i) {
        p->offset[i] = offset;
        const size_t dim = (size_t)tt->arities[i], left = (size_t)tt->ranks[i],
                     right = (size_t)tt->ranks[i + 1];
        if (p->removed[i]) {
            for (size_t l = 0; s == MESH_OK && l < left; ++l) {
                for (size_t x = 0; s == MESH_OK && x < dim; ++x) {
                    for (size_t r = 0; s == MESH_OK && r < right; ++r) {
                        s = add(ctx, d, &p->summed[offset + l * right + r],
                                &tt->coefficients[offset + (l * dim + x) * right + r]);
                    }
                }
            }
        }
        offset += left * dim * right;
    }
    return s;
}

static MeshApiStatus sample(MeshContext *ctx, MeshDomain d, const Prepared *p, const uint64_t *coordinates,
                            MeshNum *a, MeshNum *b, size_t rank, MeshNum *out)
{
    const MeshTensorTrainView *tt = &p->train;
    if (!tt->axis_count)
        return mesh_num_copy(ctx, tt->coefficients, out);
    MeshApiStatus s = mesh_num_i64(ctx, d, 1, &a[0]);
    size_t at = 0;
    for (size_t i = 0; s == MESH_OK && i < tt->axis_count; ++i) {
        const size_t left = (size_t)tt->ranks[i], right = (size_t)tt->ranks[i + 1];
        const size_t dim = (size_t)tt->arities[i], offset = p->offset[i];
        const size_t x = p->removed[i] ? 0 : (size_t)coordinates[at++];
        for (size_t l = 0; s == MESH_OK && l < left; ++l) {
            for (size_t r = 0; s == MESH_OK && r < right; ++r) {
                const MeshNum *cell = p->removed[i] ? &p->summed[offset + l * right + r]
                                                    : &tt->coefficients[offset + (l * dim + x) * right + r];
                s = multiply_add(ctx, d, &b[r], &a[l], cell);
            }
        }
        clear(ctx, a, rank);
        MeshNum *saved = a;
        a = b;
        b = saved;
    }
    if (s == MESH_OK) {
        *out = a[0];
        a[0] = (MeshNum){0};
    }
    clear(ctx, a, rank);
    clear(ctx, b, rank);
    return s;
}

static MeshApiStatus sample_output(MeshContext *ctx, const MeshMetadata *meta, const Prepared *p,
                                   const Query *query, size_t rank, MeshValue **out)
{
    const MeshTensorTrainView *tt = &p->train;
    const bool points = query->operation == POINTS;
    size_t n = tt->axis_count;
    if (points) {
        for (size_t j = 0; j < query->rows; ++j) {
            for (size_t i = 0; i < n; ++i)
                if (query->points->as.u64_list.data[j * n + i] >= tt->arities[i])
                    return MESH_INVALID;
        }
    } else {
        for (size_t i = 0, j = 0; i < n; ++i) {
            if (p->removed[i])
                continue;
            const uint64_t start = query->starts->as.u64_list.data[j],
                           size = query->sizes->as.u64_list.data[j];
            if (start > tt->arities[i] || size > tt->arities[i] - start)
                return MESH_INVALID;
            ++j;
        }
    }
    MeshApiStatus s = MESH_OK;
    MeshNum *a = array(ctx, rank, sizeof *a, &s);
    MeshNum *b = array(ctx, rank, sizeof *b, &s);
    uint64_t *coordinates = points ? NULL : array(ctx, query->kept, sizeof *coordinates, &s);
    MeshValue *result = NULL;
    MeshNum *values;
    uint64_t *labels;
    if (s == MESH_OK)
        s = mesh_vector_new(ctx, meta, &result, &labels, &values);
    for (size_t j = 0; s == MESH_OK && j < query->rows; ++j) {
        labels[j] = j;
        if (!points) {
            size_t remainder = j;
            for (size_t i = query->kept; i-- > 0;) {
                const size_t size = (size_t)query->sizes->as.u64_list.data[i];
                coordinates[i] = query->starts->as.u64_list.data[i] + remainder % size;
                remainder /= size;
            }
        }
        const uint64_t *point = points && n ? query->points->as.u64_list.data + j * n : coordinates;
        s = sample(ctx, meta->info.domain, p, point, a, b, rank, &values[j]);
    }
    if (s == MESH_OK)
        s = mesh_api_emit(ctx, meta->retained_bytes);
    if (s == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    free_nums(ctx, a, rank);
    free_nums(ctx, b, rank);
    mesh_api_free(ctx, coordinates, query->kept * sizeof *coordinates);
    return s;
}

static MeshApiStatus gap(MeshContext *ctx, MeshDomain d, const Prepared *p, size_t first, size_t end,
                         size_t square, MeshNum *a, MeshNum *b, MeshNum **out)
{
    const MeshTensorTrainView *tt = &p->train;
    const size_t rows = (size_t)tt->ranks[first];
    clear(ctx, a, square);
    clear(ctx, b, square);
    MeshApiStatus s = MESH_OK;
    for (size_t i = 0; s == MESH_OK && i < rows; ++i)
        s = mesh_num_i64(ctx, d, 1, &a[i * rows + i]);
    for (size_t i = first; s == MESH_OK && i < end; ++i) {
        const size_t common = (size_t)tt->ranks[i], cols = (size_t)tt->ranks[i + 1];
        const MeshNum *core = p->summed + p->offset[i];
        for (size_t l = 0; s == MESH_OK && l < rows; ++l) {
            for (size_t r = 0; s == MESH_OK && r < cols; ++r) {
                for (size_t k = 0; s == MESH_OK && k < common; ++k)
                    s = multiply_add(ctx, d, &b[l * cols + r], &a[l * common + k], &core[k * cols + r]);
            }
        }
        clear(ctx, a, square);
        MeshNum *saved = a;
        a = b;
        b = saved;
    }
    if (s == MESH_OK)
        *out = a;
    return s;
}

static MeshApiStatus project_scalar(MeshContext *ctx, const MeshMetadata *meta, const Prepared *p,
                                    size_t rank, MeshValue **out)
{
    const MeshDomain d = meta->info.domain;
    const uint64_t one = 1;
    MeshValue *value = NULL;
    MeshNum *coefficient = NULL;
    MeshApiStatus s = mesh_tensor_tt_new(ctx, meta, NULL, NULL, &one, &value, &coefficient);
    MeshNum *a = array(ctx, rank, sizeof *a, &s);
    MeshNum *b = array(ctx, rank, sizeof *b, &s);
    if (s == MESH_OK)
        s = sample(ctx, d, p, NULL, a, b, rank, coefficient);
    free_nums(ctx, a, rank);
    free_nums(ctx, b, rank);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}

static MeshApiStatus project(MeshContext *ctx, const MeshMetadata *meta, const Prepared *p,
                             const Query *query, size_t rank, MeshValue **out)
{
    if (!query->kept)
        return project_scalar(ctx, meta, p, rank, out);
    const MeshTensorTrainView *tt = &p->train;
    const MeshDomain d = meta->info.domain;
    const size_t kept = query->kept, square = rank * rank;
    MeshApiStatus s = MESH_OK;
    uint64_t *ids = array(ctx, kept, sizeof *ids, &s);
    uint64_t *dims = array(ctx, kept, sizeof *dims, &s);
    uint64_t *ranks = array(ctx, kept + 1, sizeof *ranks, &s);
    size_t *old = array(ctx, kept, sizeof *old, &s);
    MeshNum *a = array(ctx, square, sizeof *a, &s);
    MeshNum *b = array(ctx, square, sizeof *b, &s);
    MeshNum *tail = array(ctx, rank, sizeof *tail, &s);
    MeshValue *value = NULL;
    size_t count = 0, output_rank = 1;
    if (s != MESH_OK)
        goto cleanup;
    ranks[0] = ranks[kept] = 1;
    for (size_t i = 0, j = 0; i < tt->axis_count; ++i) {
        if (p->removed[i])
            continue;
        old[j] = i;
        ids[j] = tt->axis_ids[i];
        dims[j] = tt->arities[i];
        if (j + 1 < kept)
            ranks[j + 1] = tt->ranks[i + 1];
        if (ranks[j + 1] > output_rank)
            output_rank = (size_t)ranks[j + 1];
        count += (size_t)(ranks[j] * dims[j] * ranks[j + 1]);
        ++j;
    }
    MeshMetadata actual;
    s = mesh_tensor_tt_metadata(d, kept, count, output_rank, meta->info.coefficient_bits_upper, &actual);
    MeshNum *result = NULL, *carry = NULL;
    if (s == MESH_OK)
        s = mesh_tensor_tt_new(ctx, &actual, ids, dims, ranks, &value, &result);
    const size_t suffix = old[kept - 1] + 1;
    if (s == MESH_OK)
        s = gap(ctx, d, p, suffix, tt->axis_count, square, a, b, &carry);
    for (size_t i = 0; s == MESH_OK && i < tt->ranks[suffix]; ++i)
        s = mesh_num_copy(ctx, &carry[i], &tail[i]);

    for (size_t j = 0, offset = 0; s == MESH_OK && j < kept; ++j) {
        const size_t k = old[j], first = j ? old[j - 1] + 1 : 0;
        const size_t left = (size_t)tt->ranks[k], right = (size_t)tt->ranks[k + 1];
        const size_t nl = (size_t)ranks[j], nr = (size_t)ranks[j + 1], dim = (size_t)dims[j];
        const MeshNum *source = tt->coefficients + p->offset[k];
        s = gap(ctx, d, p, first, k, square, a, b, &carry);
        for (size_t l = 0; s == MESH_OK && l < nl; ++l) {
            for (size_t x = 0; s == MESH_OK && x < dim; ++x) {
                for (size_t r = 0; s == MESH_OK && r < right; ++r) {
                    MeshNum entry = {0};
                    for (size_t h = 0; s == MESH_OK && h < left; ++h)
                        s = multiply_add(ctx, d, &entry, &carry[l * left + h],
                                         &source[(h * dim + x) * right + r]);
                    if (s == MESH_OK && j + 1 == kept) {
                        s = multiply_add(ctx, d, &result[offset + l * dim + x], &entry, &tail[r]);
                    } else if (s == MESH_OK) {
                        result[offset + (l * dim + x) * nr + r] = entry;
                        entry = (MeshNum){0};
                    }
                    mesh_num_clear(ctx, &entry);
                }
            }
        }
        offset += nl * dim * nr;
    }
cleanup:
    mesh_api_free(ctx, ids, kept * sizeof *ids);
    mesh_api_free(ctx, dims, kept * sizeof *dims);
    mesh_api_free(ctx, ranks, (kept + 1) * sizeof *ranks);
    mesh_api_free(ctx, old, kept * sizeof *old);
    free_nums(ctx, a, square);
    free_nums(ctx, b, square);
    free_nums(ctx, tail, rank);
    if (s == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return s;
}

static MeshApiStatus field_tt_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *request, MeshValue **out)
{
    const MeshMetadata *metadata[] = {&in[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = field_tt_probe(route, metadata, request, &meta, &bound);
    if (s != MESH_OK)
        return s;
    if (meta.kind == MESH_KIND_NUM_VECTOR &&
        meta.retained_bytes > ctx->config.budget.output_bytes - ctx->emitted_bytes)
        return MESH_BUDGET;
    Query query;
    s = query_shape(in[0]->meta.layout[MESH_TRAIN_AXES], request, &query);
    if (s == MESH_OK && query.operation == PROJECT && query.kept == in[0]->meta.layout[MESH_TRAIN_AXES]) {
        s = mesh_api_charge(ctx, 1);
        if (s == MESH_OK)
            s = mesh_value_retain((MeshValue *)in[0]);
        if (s == MESH_OK)
            *out = (MeshValue *)in[0];
        return s;
    }
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    Prepared p = {0};
    s = mesh_tensor_tt_view(in[0], &p.train);
    if (s == MESH_OK)
        s = prepare(ctx, meta.info.domain, &p, &query);
    if (s == MESH_OK) {
        const size_t rank = in[0]->meta.layout[MESH_TRAIN_MAX_RANK];
        s = query.operation == PROJECT ? project(ctx, &meta, &p, &query, rank, out)
                                       : sample_output(ctx, &meta, &p, &query, rank, out);
    }
    mesh_api_free(ctx, p.removed, p.train.axis_count * sizeof *p.removed);
    mesh_api_free(ctx, p.offset, p.train.axis_count * sizeof *p.offset);
    free_nums(ctx, p.summed, p.train.coefficient_count);
    mesh_api_end_kernel(ctx);
    return s;
}

#define R(IMPL, OP, OUT)                                                                                     \
    {"S49",                                                                                                  \
     "S49.field.tt." IMPL ".v1",                                                                             \
     OP,                                                                                                     \
     1,                                                                                                      \
     {MESH_KIND_TT},                                                                                         \
     MESH_KIND_##OUT,                                                                                        \
     MESH_PRECISION_EXACT,                                                                                   \
     &mesh_field_tt_module,                                                                                  \
     false}

/* These requests explicitly select the bounded block to emit. They do not
 * use dense fallback to materialize an implicit tensor domain. */
static const MeshBuiltinRoute routes[] = {
    R("project", "field.project", TT),
    R("sample", "field.sample_points", NUM_VECTOR),
    R("tile", "field.materialize_tile", NUM_VECTOR),
    R("projected_tile", "field.materialize_projected_tile", NUM_VECTOR),
};
#undef R

const MeshNativeModule mesh_field_tt_module = {
    .routes = routes,
    .route_count = sizeof routes / sizeof routes[0],
    .probe = field_tt_probe,
    .run = field_tt_run,
};
