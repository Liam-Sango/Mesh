/* S94. Index a dense subset table by bit mask. At each stage the lower
 * half of every block is a read-only source for its upper half. */
#include "specialists/linear/dense_q.h"

#define Q MESH_DOMAIN_Q

static const MeshBuiltinRoute routes[] = {
    {"S94", "S94.subset.zeta.v1", "subset.zeta", 1, {MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_subset_module, false},
    {"S94", "S94.subset.mobius.v1", "subset.mobius", 1, {MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_subset_module, false}
};

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    (void)route;
    const size_t n = in[0]->layout[MESH_VECTOR_LENGTH];
    if (req->attr_count || !n || (n & (n - 1)))
        return MESH_INVALID;
    if (in[0]->info.domain != Q)
        return MESH_UNSUPPORTED;

    /* Each cell sums at most n distinct inputs with signs. Clearing
     * denominators costs n input widths, adding terms costs log2(n). */
    size_t levels = 0, steps, bits;
    for (size_t k = n; k > 1; k /= 2)
        ++levels;
    if (!mesh_api_mul_size(n, in[0]->info.coefficient_bits_upper, &bits) ||
        !mesh_api_add_size(bits, levels + 1, &bits) ||
        !mesh_api_mul_size(n, levels + 3, &steps))
        return MESH_RANGE;
    MeshApiStatus s = mesh_vector_metadata(Q, n, bits, out);
    return s == MESH_OK ? dense_bound(out, bits, steps, 1, bound) : s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *in[] = {&inputs[0]->meta};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, in, req, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    const size_t n = in[0]->layout[MESH_VECTOR_LENGTH];
    const MeshNum *source = NULL;
    if (s == MESH_OK)
        s = mesh_api_charge(ctx, n);
    if (s == MESH_OK)
        s = dense_entries(inputs[0], &source);
    if (s != MESH_OK)
        return s;

    MeshValue *result = NULL;
    MeshNum *cells;
    uint64_t *ids;
    s = mesh_vector_new(ctx, &meta, &result, &ids, &cells);
    for (size_t i = 0; s == MESH_OK && i < n; ++i) {
        ids[i] = i;
        s = mesh_num_copy(ctx, source + i, cells + i);
    }
    /* A power-of-two length guarantees 2*step <= n, even at the last stage. */
    for (size_t step = 1; s == MESH_OK && step < n; step *= 2) {
        s = mesh_api_charge(ctx, n / 2);
        for (size_t base = 0; s == MESH_OK && base < n; base += 2 * step)
            for (size_t i = base; s == MESH_OK && i < base + step; ++i) {
                MeshNum next = {0}, *target = cells + i + step;
                s = route == routes ? mesh_num_add(ctx, Q, target, cells + i, &next)
                                    : mesh_num_sub(ctx, Q, target, cells + i, &next);
                if (s == MESH_OK) {
                    mesh_num_clear(ctx, target);
                    *target = next;
                }
            }
    }
    if (s != MESH_OK)
        mesh_value_release(result);
    else {
        dense_measure(result, cells, n);
        *out = result;
    }
    return s;
}

const MeshNativeModule mesh_subset_module = {routes, 2, NULL, probe, run, NULL, NULL, NULL, NULL};
