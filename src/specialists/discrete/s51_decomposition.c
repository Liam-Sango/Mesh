/* S51. The raw input owns every scope and coefficient. A checked tree
 * certifies the running-intersection property separately so callers can
 * distinguish malformed storage from an invalid decomposition. */
#include "specialists/discrete/inference.h"

#include <string.h>

/* Record aligned offsets before acquiring the one contiguous payload.
 * A saturated offset is rejected before any pointer is formed. */
static size_t region(size_t *bytes, size_t count, size_t item, size_t alignment)
{
    const size_t pad = (alignment - *bytes % alignment) % alignment;
    const size_t offset = inf_add(*bytes, pad);
    *bytes = inf_add(offset, inf_mul(count, item));
    return offset;
}

static bool contains(const size_t *axes, size_t count, size_t position)
{
    size_t lo = 0, hi = count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (axes[mid] < position)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < count && axes[lo] == position;
}

static MeshApiStatus copy_scope(const Inference *m, const size_t *src, size_t count, size_t *dst,
                                size_t *cells)
{
    size_t product = 1;
    for (size_t j = 0; j < count; ++j) {
        const size_t axis = src[j];
        if (axis >= m->n || (j && src[j - 1] >= axis))
            return MESH_INVALID;
        dst[j] = axis;
        product = inf_mul(product, m->arity[axis]);
    }
    if (product == SIZE_MAX)
        return MESH_RANGE;
    *cells = product;
    return MESH_OK;
}

/* For short lists, insertion sort avoids eight passes over 256 counters.
 * At most 120 shifts fit inside the fixed radix setup allowance. */
static void sort_short_ids(uint64_t *sorted, const uint64_t *ids, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        size_t j = i;
        while (j && sorted[j - 1] > ids[i]) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = ids[i];
    }
}

/* Stable byte passes keep the uniqueness check linear on long narrow
 * trees. Both paths leave the original coordinate order in the model. */
static MeshApiStatus copy_ids(MeshContext *ctx, Inference *m, const uint64_t *ids)
{
    const size_t bytes = m->n * sizeof *ids;
    MeshApiStatus s = mesh_api_charge(ctx, inf_add(4096, inf_mul(48, m->n)));
    if (s != MESH_OK)
        return s;
    void *scratch = NULL;
    s = mesh_api_alloc(ctx, bytes, &scratch);
    if (s != MESH_OK)
        return s;
    const uint64_t *src = ids;
    if (m->n <= 16) {
        sort_short_ids(scratch, ids, m->n);
        src = scratch;
    } else {
        for (unsigned shift = 0; shift < 64; shift += 8) {
            size_t offsets[256] = {0};
            uint64_t *dst = src == m->ids ? scratch : m->ids;
            for (size_t i = 0; i < m->n; ++i)
                ++offsets[(src[i] >> shift) & 255];
            size_t start = 0;
            for (size_t i = 0; i < 256; ++i) {
                const size_t count = offsets[i];
                offsets[i] = start;
                start += count;
            }
            for (size_t i = 0; i < m->n; ++i)
                dst[offsets[(src[i] >> shift) & 255]++] = src[i];
            src = dst;
        }
    }
    for (size_t i = 1; i < m->n; ++i)
        if (src[i] == src[i - 1]) {
            s = MESH_INVALID;
            break;
        }
    mesh_api_free(ctx, scratch, bytes);
    memcpy(m->ids, ids, bytes);
    return s;
}

/* A child stores the offset of its own edge in each directed message
 * array. The root has an empty separator with a single assignment. */
static MeshApiStatus copy_bags(Inference *m, const MeshInferenceBag *bags, size_t **storage)
{
    for (size_t i = 0; i < m->bags; ++i) {
        const MeshInferenceBag *src = &bags[i];
        InferenceBag *b = &m->bag[i];
        b->parent = src->parent;
        b->child = b->sibling = b->factor = SIZE_MAX;
        b->count = src->axis_count;
        b->axes = *storage;
        *storage += b->count;
        b->separator = *storage;
        *storage += b->count;
        MeshApiStatus s = copy_scope(m, src->axes, b->count, b->axes, &b->cells);
        if (s != MESH_OK)
            return s;
        b->offset = m->cells;
        m->cells = inf_add(m->cells, b->cells);
        if (b->count && b->count - 1 > m->width)
            m->width = b->count - 1;
        if (b->cells > m->largest)
            m->largest = b->cells;
        b->states = 1;
        if (i) {
            InferenceBag *parent = &m->bag[b->parent];
            b->sibling = parent->child;
            parent->child = i;
            ++parent->degree;
            ++b->degree;
            for (size_t j = 0; j < b->count; ++j) {
                const size_t axis = b->axes[j];
                if (contains(parent->axes, parent->count, axis)) {
                    b->separator[b->shared++] = axis;
                    b->states *= m->arity[axis]; /* At most b->cells. */
                }
            }
        }
        b->edge = m->edges;
        m->edges = inf_add(m->edges, b->states);
    }
    return m->cells == SIZE_MAX || m->edges == SIZE_MAX ? MESH_RANGE : MESH_OK;
}

/* Each table row stores (weight, weight*observation[0], ...). Track
 * exactly the initialized prefix for release after a failed import. */
static MeshApiStatus copy_table(MeshContext *ctx, Inference *m, const MeshInferenceFactor *src,
                                size_t *stat_bits)
{
    MeshDenominatorBound denominator = {.lcm = 1};
    size_t width = 0;
    for (size_t j = 0; j < src->entry_count; ++j) {
        MeshNum *weight = &m->table[m->initialized];
        MeshApiStatus s = mesh_num_import(ctx, m->domain, src->entries + j, weight);
        if (s != MESH_OK)
            return s;
        ++m->initialized;
        if (m->domain == MESH_DOMAIN_Q) {
            if (weight->numerator.sign < 0)
                return MESH_INVALID;
            mesh_num_denominator_add(&denominator, weight);
        }
        if (m->domain == MESH_DOMAIN_MINPLUS && !weight->positive_infinity) {
            int64_t cost;
            if (mesh_num_get_i64(m->domain, weight, &cost) != MESH_OK)
                return MESH_RANGE;
        }
        const size_t bits = mesh_num_bits(m->domain, weight);
        if (bits > width)
            width = bits;
        for (size_t h = 0; h < m->stride - 1; ++h) {
            const int64_t x = src->statistics[j * (m->stride - 1) + h];
            MeshNum statistic = {0};
            s = mesh_num_i64(ctx, m->domain, x, &statistic);
            if (s != MESH_OK)
                return s;
            const size_t sb = mesh_num_bits(m->domain, &statistic);
            if (sb > *stat_bits)
                *stat_bits = sb;
            s = mesh_num_mul(ctx, m->domain, weight, &statistic, &m->table[m->initialized]);
            mesh_num_clear(ctx, &statistic);
            if (s != MESH_OK)
                return s;
            ++m->initialized;
        }
    }
    /* Every assignment uses one denominator per factor. Lifting to this
     * common multiple also bounds sums of different assignments. */
    m->bits = inf_add(m->bits, inf_add(width, mesh_num_denominator_log2(denominator)));
    return MESH_OK;
}

static MeshApiStatus fill_model(MeshContext *ctx, const MeshInferenceInput *x, Inference *m, size_t *storage)
{
    MeshApiStatus s = copy_ids(ctx, m, x->axis_ids);
    if (s != MESH_OK)
        return s;
    m->bits = 1;
    for (size_t i = 0; i < m->n; ++i) {
        if (!x->arities[i])
            return MESH_INVALID;
        m->arity[i] = x->arities[i];
        m->bits = inf_add(m->bits, mesh_api_ceil_log2(m->arity[i]));
    }
    s = copy_scope(m, x->cutset, m->cuts, m->cut, &m->cases);
    if (s != MESH_OK)
        return s;
    s = copy_bags(m, x->bags, &storage);
    if (s != MESH_OK)
        return s;
    if (m->largest > ctx->config.budget.max_terms)
        return MESH_BUDGET;

    size_t row = 0, stat_bits = 0;
    for (size_t i = 0; i < m->factors; ++i) {
        const MeshInferenceFactor *src = &x->factors[i];
        InferenceFactor *factor = &m->factor[i];
        InferenceBag *owner = &m->bag[src->owner];
        factor->next = owner->factor;
        owner->factor = i;
        factor->start = row;
        factor->count = src->axis_count;
        factor->axes = storage;
        storage += factor->count;
        size_t cells;
        s = copy_scope(m, src->axes, factor->count, factor->axes, &cells);
        if (s != MESH_OK)
            return s;
        if (cells != src->entry_count)
            return MESH_INVALID;
        row += cells;
        s = copy_table(ctx, m, src, &stat_bits);
        if (s != MESH_OK)
            return s;
    }
    if (m->stride > 1)
        m->bits = inf_add(m->bits, inf_add(stat_bits, mesh_api_ceil_log2(m->factors)));
    if (m->domain == MESH_DOMAIN_BOOL)
        m->bits = 1;
    for (size_t i = 0; i < m->bags; ++i) {
        const InferenceBag *b = &m->bag[i];
        if (b->degree > m->max_degree)
            m->max_degree = b->degree;
        size_t cost = 1 + b->count;
        for (size_t f = b->factor; f != SIZE_MAX; f = m->factor[f].next)
            cost = inf_add(cost, 1 + m->factor[f].count);
        for (size_t child = b->child; child != SIZE_MAX; child = m->bag[child].sibling)
            cost = inf_add(cost, 1 + m->bag[child].shared);
        m->visits = inf_add(m->visits, inf_mul(b->cells, cost));
    }
    return m->bits == SIZE_MAX || m->visits == SIZE_MAX ? MESH_RANGE : MESH_OK;
}

MeshApiStatus inf_import(MeshContext *ctx, const MeshInferenceInput *x, MeshValue **out)
{
    if (!x || !x->axis_count || !x->axis_ids || !x->arities || !x->bag_count || !x->bags ||
        (x->factor_count && !x->factors) || x->cutset_count > x->axis_count ||
        (x->cutset_count && !x->cutset) || (x->statistic_count && x->domain != MESH_DOMAIN_Q))
        return MESH_INVALID;
    if (x->domain != MESH_DOMAIN_BOOL && x->domain != MESH_DOMAIN_NAT &&
        x->domain != MESH_DOMAIN_Q && x->domain != MESH_DOMAIN_MINPLUS)
        return MESH_UNSUPPORTED;
    const size_t limit = ctx->config.budget.max_terms;
    const size_t stride = inf_add(x->statistic_count, 1);
    if (x->axis_count > limit || x->bag_count > limit || x->factor_count > limit ||
        stride == SIZE_MAX || stride > limit)
        return MESH_BUDGET;
    const size_t lists = inf_add(x->bag_count, x->factor_count);
    const size_t scan = inf_mul(16, lists);
    if (scan == SIZE_MAX)
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    size_t bag_axes = 0, factor_axes = 0, rows = 0;
    for (size_t i = 0; i < x->bag_count; ++i) {
        const MeshInferenceBag *b = &x->bags[i];
        if ((i ? b->parent >= i : b->parent != 0) || b->axis_count > x->axis_count ||
            (b->axis_count && !b->axes))
            return MESH_INVALID;
        bag_axes = inf_add(bag_axes, b->axis_count);
    }
    for (size_t i = 0; i < x->factor_count; ++i) {
        const MeshInferenceFactor *f = &x->factors[i];
        if (f->owner >= x->bag_count || f->axis_count > x->axis_count || (f->axis_count && !f->axes) ||
            !f->entry_count || !f->entries || (x->statistic_count && !f->statistics))
            return MESH_INVALID;
        factor_axes = inf_add(factor_axes, f->axis_count);
        rows = inf_add(rows, f->entry_count);
    }
    const size_t entries = inf_mul(rows, stride);
    if (entries > limit)
        return MESH_BUDGET;
    const size_t incidences = inf_add(bag_axes, factor_axes);
    const size_t indices = inf_add(inf_add(x->axis_count, x->cutset_count), inf_add(bag_axes, incidences));
    size_t bytes = sizeof(Inference);
    const size_t ids = region(&bytes, x->axis_count, sizeof(uint64_t), _Alignof(uint64_t));
    const size_t bags = region(&bytes, x->bag_count, sizeof(InferenceBag), _Alignof(InferenceBag));
    const size_t factors = region(&bytes, x->factor_count, sizeof(InferenceFactor), _Alignof(InferenceFactor));
    const size_t table = region(&bytes, entries, sizeof(MeshNum), _Alignof(MeshNum));
    const size_t axes = region(&bytes, indices, sizeof(size_t), _Alignof(size_t));
    /* One bounded membership search per incidence. Include the structural
     * scans, all cut positions, coefficient bookkeeping and input copies. */
    const size_t validation = inf_add(inf_mul(16, inf_add(lists, x->axis_count)),
                                      inf_mul(incidences, 16 + 4 * mesh_api_ceil_log2(x->axis_count)));
    const size_t work = inf_add(inf_add(validation, bytes), inf_add(inf_mul(128, entries),
                                                                    inf_mul(64, x->axis_count)));
    if (work == SIZE_MAX)
        return MESH_RANGE;
    s = mesh_api_charge(ctx, work);
    if (s != MESH_OK)
        return s;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_INFERENCE_INPUT, bytes, x->axis_count, x->axis_count);
    meta.info.domain = x->domain;
    meta.info.terms_upper = entries;
    meta.info.coefficient_bits_upper = 0;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        return s;
    unsigned char *base = v->data.native.payload;
    Inference *m = (Inference *)(void *)base;
    *m = (Inference){.domain = x->domain, .n = x->axis_count, .bags = x->bag_count,
                     .factors = x->factor_count, .cuts = x->cutset_count, .stride = stride,
                     .ids = (void *)(base + ids), .bag = (void *)(base + bags),
                     .factor = (void *)(base + factors), .table = (void *)(base + table),
                     .arity = (void *)(base + axes), .rows = rows, .validation = validation,
                     .incidences = incidences};
    m->cut = m->arity + m->n;
    v->meta.inference = m;
    s = fill_model(ctx, x, m, m->cut + m->cuts);
    if (s == MESH_OK) {
        for (size_t i = 0; i < m->initialized; ++i) {
            const size_t bits = mesh_num_bits(m->domain, &m->table[i]);
            if (bits > v->meta.info.coefficient_bits_upper)
                v->meta.info.coefficient_bits_upper = bits;
            v->meta.retained_bytes = inf_add(v->meta.retained_bytes, mesh_num_heap_bytes(&m->table[i]));
        }
        s = v->meta.retained_bytes == SIZE_MAX ? MESH_RANGE : mesh_api_check_metadata(ctx, &v->meta);
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

/* In parent-first order, every occurrence after the first must include
 * the axis in the separator with its parent. This is equivalent to the
 * bags carrying that axis inducing one connected subtree. */
MeshApiStatus inf_validate(MeshContext *ctx, const Inference *m)
{
    MeshApiStatus s = mesh_api_charge(ctx, m->validation);
    void *storage = NULL;
    if (s == MESH_OK)
        s = mesh_api_alloc(ctx, m->n, &storage);
    if (s != MESH_OK)
        return s;
    enum { ABSENT, PRESENT, CONDITIONED };
    unsigned char *seen = storage;
    memset(seen, ABSENT, m->n);
    for (size_t i = 0; i < m->cuts; ++i)
        seen[m->cut[i]] = CONDITIONED;
    s = MESH_INVALID;
    for (size_t i = 0; i < m->bags; ++i) {
        const InferenceBag *b = &m->bag[i];
        for (size_t j = 0; j < b->count; ++j) {
            const size_t a = b->axes[j];
            if (seen[a] == CONDITIONED ||
                (seen[a] == PRESENT && !contains(b->separator, b->shared, a)))
                goto done;
            seen[a] = PRESENT;
        }
        for (size_t f = b->factor; f != SIZE_MAX; f = m->factor[f].next)
            for (size_t j = 0; j < m->factor[f].count; ++j) {
                const size_t a = m->factor[f].axes[j];
                if (seen[a] != CONDITIONED && !contains(b->axes, b->count, a))
                    goto done;
            }
    }
    for (size_t i = 0; i < m->n; ++i)
        if (seen[i] == ABSENT)
            goto done;
    s = MESH_OK;
done:
    mesh_api_free(ctx, storage, m->n);
    return s;
}

MeshApiStatus inf_bag(MeshContext *ctx, const Inference *m, size_t index, MeshValue **out)
{
    if (index >= m->bags)
        return MESH_INVALID;
    const InferenceBag *b = &m->bag[index];
    const size_t length = inf_add(5, b->shared), bytes = inf_mul(length, sizeof(uint64_t));
    if (bytes == SIZE_MAX)
        return MESH_RANGE;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
    meta.layout[MESH_VECTOR_LENGTH] = length;
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_native_new(ctx, &meta, bytes, &v);
    if (s != MESH_OK)
        return s;
    uint64_t *words = v->data.native.payload;
    words[0] = m->width;
    words[1] = m->largest;
    words[2] = b->cells;
    words[3] = b->states;
    words[4] = b->shared;
    for (size_t i = 0; i < b->shared; ++i)
        words[5 + i] = b->separator[i];
    *out = v;
    return MESH_OK;
}

/* S33 uses bitmasks in increasing position order. Retain the table order
 * and replace elimination instructions with explicit bag ownership. */
MeshApiStatus inf_bridge(MeshContext *ctx, const MeshInferenceGraphInput *x, MeshValue **out)
{
    if (!x || !x->graph || x->graph->axis_count > 63 ||
        (x->graph->factor_count && (!x->owners || !x->graph->factors)))
        return MESH_INVALID;
    const MeshFactorGraphInput *g = x->graph;
    if (g->factor_count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    const size_t scratch = inf_mul(g->factor_count, inf_add(sizeof(MeshInferenceFactor),
                                                          inf_mul(g->axis_count, sizeof(size_t))));
    const size_t work = inf_add(scratch, inf_mul(g->factor_count, g->axis_count + 1));
    if (work == SIZE_MAX)
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, work);
    void *storage = NULL;
    if (s == MESH_OK && scratch)
        s = mesh_api_alloc(ctx, scratch, &storage);
    if (s != MESH_OK)
        return s;
    MeshInferenceFactor *factors = storage;
    size_t *axes = scratch ? (void *)(factors + g->factor_count) : NULL;
    for (size_t i = 0; i < g->factor_count; ++i) {
        const MeshFactorInput *src = &g->factors[i];
        if (src->scope >> g->axis_count) {
            s = MESH_INVALID;
            goto done;
        }
        size_t count = 0;
        for (size_t j = 0; j < g->axis_count; ++j)
            if (src->scope & (UINT64_C(1) << j))
                axes[count++] = j;
        factors[i] = (MeshInferenceFactor){x->owners[i], count, axes, src->entry_count, src->entries, NULL};
        axes += count;
    }
    const MeshInferenceInput input = {g->domain, g->axis_count, g->axis_ids, g->arities, x->bag_count,
                                      x->bags, g->factor_count, factors, 0, NULL, 0};
    s = inf_import(ctx, &input, out);
done:
    mesh_api_free(ctx, storage, scratch);
    return s;
}
