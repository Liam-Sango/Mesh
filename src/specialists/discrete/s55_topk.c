/* S55 — bounded traceback on a validated tree. For each separator assignment
 * keep the best k residual assignments. Replacing a discarded prefix with
 * any of the k better ones preserves feasibility and order for a fixed
 * completion, since the only shared coordinates are the fixed separator.
 *
 * A list stores a count followed by rows [signed cost modulo 2^64, x0,...].
 * An axis is written only in its highest bag, or at the root for a cut axis.
 * Zero elsewhere lets disjoint subtrees join without a missing-value code.
 * Equal costs compare coordinates in original axis order, even when the
 * traversal or the public axis IDs have a different order. */
#include "specialists/discrete/inference.h"

#include <string.h>

typedef struct {
    size_t k, width, stride;
    uint64_t *lists, *partial, *joined, *best, *candidate;
    size_t *assignment;
} Trace;

/* One list per separator cell, two alternating join lists, one global list
 * across cutset cases and one row for the pair being considered. The global
 * list already has the public encoding, so no serialization copy is needed. */
size_t inf_trace_bytes(const Inference *m, size_t k)
{
    const size_t width = inf_add(1, m->n);
    const size_t stride = inf_add(1, inf_mul(k, width));
    const size_t words = inf_add(inf_mul(inf_add(m->edges, 3), stride), width);
    return inf_add(inf_mul(words, sizeof(uint64_t)), inf_mul(m->n, sizeof(size_t)));
}

static bool trace_sum(uint64_t left, uint64_t right, uint64_t *out)
{
    /* Unsigned addition has defined wraparound. A signed overflow occurs
     * precisely when equal operand signs differ from the sum's sign. */
    const uint64_t sum = left + right;
    if (((left ^ sum) & (right ^ sum)) >> 63)
        return false;
    *out = sum;
    return true;
}

static bool trace_before(const uint64_t *a, const uint64_t *b, size_t width)
{
    if (a[0] != b[0]) {
        const uint64_t sign = UINT64_C(1) << 63;
        return (a[0] ^ sign) < (b[0] ^ sign);
    }
    for (size_t i = 1; i < width; ++i)
        if (a[i] != b[i])
            return a[i] < b[i];
    return false;
}

static void trace_insert(const Trace *t, uint64_t *list, const uint64_t *row)
{
    const size_t count = (size_t)list[0];
    size_t pos = 0;
    while (pos < count && !trace_before(row, list + 1 + pos * t->width, t->width))
        ++pos;
    if (pos == t->k)
        return;
    const size_t kept = count < t->k ? count + 1 : count;
    uint64_t *dest = list + 1 + pos * t->width;
    const size_t bytes = t->width * sizeof *dest;
    memmove(dest + t->width, dest, (kept - pos - 1) * bytes);
    memcpy(dest, row, bytes);
    list[0] = kept;
}

/* At most k^2 pairs and k row comparisons or shifts per insertion. */
static MeshApiStatus trace_join(Trace *t, const uint64_t *child)
{
    t->joined[0] = 0;
    for (size_t i = 0; i < t->partial[0]; ++i) {
        const uint64_t *a = t->partial + 1 + i * t->width;
        for (size_t j = 0; j < child[0]; ++j) {
            const uint64_t *b = child + 1 + j * t->width;
            if (!trace_sum(a[0], b[0], t->candidate))
                return MESH_RANGE;
            for (size_t axis = 1; axis < t->width; ++axis)
                t->candidate[axis] = a[axis] | b[axis];
            trace_insert(t, t->joined, t->candidate);
        }
    }
    uint64_t *swap = t->partial;
    t->partial = t->joined;
    t->joined = swap;
    return MESH_OK;
}

static uint64_t *trace_list(const Inference *m, const Trace *t, const InferenceBag *bag)
{
    const size_t row = inf_index(m, bag->shared, bag->separator, t->assignment);
    return t->lists + (bag->edge + row) * t->stride;
}

static MeshApiStatus trace_cell(const Inference *m, Trace *t, size_t index)
{
    const InferenceBag *bag = m->bag + index;
    uint64_t *row = t->partial + 1;
    memset(row, 0, t->width * sizeof *row);
    for (size_t f = bag->factor; f != SIZE_MAX; f = m->factor[f].next) {
        const InferenceFactor *factor = m->factor + f;
        const size_t cell = factor->start + inf_index(m, factor->count, factor->axes, t->assignment);
        const MeshNum *entry = m->table + cell * m->stride;
        if (mesh_num_is_zero(m->domain, entry))
            return MESH_OK; /* false or positive infinity */
        if (m->domain == MESH_DOMAIN_MINPLUS) {
            int64_t value;
            MeshApiStatus status = mesh_num_get_i64(m->domain, entry, &value);
            if (status != MESH_OK)
                return status;
            if (!trace_sum(row[0], (uint64_t)value, row))
                return MESH_RANGE;
        }
    }

    size_t shared = 0;
    for (size_t i = 0; i < bag->count; ++i) {
        const size_t axis = bag->axes[i];
        if (shared < bag->shared && bag->separator[shared] == axis)
            ++shared;
        else
            row[axis + 1] = t->assignment[axis];
    }
    if (!index)
        for (size_t i = 0; i < m->cuts; ++i)
            row[m->cut[i] + 1] = t->assignment[m->cut[i]];

    t->partial[0] = 1;
    for (size_t child = bag->child; child != SIZE_MAX; child = m->bag[child].sibling) {
        MeshApiStatus status = trace_join(t, trace_list(m, t, m->bag + child));
        if (status != MESH_OK || !t->partial[0])
            return status;
    }
    uint64_t *dest = trace_list(m, t, bag);
    for (size_t i = 0; i < t->partial[0]; ++i)
        trace_insert(t, dest, t->partial + 1 + i * t->width);
    return MESH_OK;
}

static MeshApiStatus trace_cases(const Inference *m, Trace *t)
{
    t->best[0] = 0;
    for (size_t cut = 0; cut < m->cases; ++cut) {
        inf_decode(m, m->cuts, m->cut, cut, t->assignment);
        /* Parents always precede children. Reverse order makes every
         * child list complete before it participates in a parent join. */
        for (size_t i = m->bags; i-- > 0;) {
            const InferenceBag *bag = m->bag + i;
            for (size_t j = 0; j < bag->states; ++j)
                t->lists[(bag->edge + j) * t->stride] = 0;
            for (size_t cell = 0; cell < bag->cells; ++cell) {
                inf_decode(m, bag->count, bag->axes, cell, t->assignment);
                MeshApiStatus status = trace_cell(m, t, i);
                if (status != MESH_OK)
                    return status;
            }
        }
        const uint64_t *root = trace_list(m, t, m->bag);
        for (size_t i = 0; i < root[0]; ++i)
            trace_insert(t, t->best, root + 1 + i * t->width);
    }
    return MESH_OK;
}

MeshApiStatus inf_trace(MeshContext *ctx, const Inference *m, size_t k, MeshValue **out)
{
    if (!k || (m->domain != MESH_DOMAIN_BOOL && m->domain != MESH_DOMAIN_MINPLUS))
        return MESH_INVALID;
    const size_t bytes = inf_trace_bytes(m, k);
    if (bytes == SIZE_MAX)
        return MESH_BUDGET;
    const size_t axes = m->n * sizeof(size_t);
    void *assignment = NULL, *storage = NULL;
    MeshApiStatus status = mesh_api_alloc(ctx, axes, &assignment);
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, bytes - axes, &storage);
    if (status == MESH_OK) {
        Trace t = {.k = k, .width = m->n + 1, .stride = 1 + k * (m->n + 1),
                   .assignment = assignment, .lists = storage};
        t.partial = t.lists + m->edges * t.stride;
        t.joined = t.partial + t.stride;
        t.best = t.joined + t.stride;
        t.candidate = t.best + t.stride;
        status = trace_cases(m, &t);
        if (status == MESH_OK)
            status = mesh_native_u64_vector(ctx, t.best, 1 + (size_t)t.best[0] * t.width, out);
    }
    mesh_api_free(ctx, storage, bytes - axes);
    mesh_api_free(ctx, assignment, axes);
    return status;
}
