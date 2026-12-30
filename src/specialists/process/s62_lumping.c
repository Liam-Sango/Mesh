/* S62. Strong lumpability of an explicit finite stochastic matrix. */
#include "specialists/process/process_module.h"
#include <mesh/formats/lumping.h>

enum { STATES, BLOCKS };

typedef struct {
    MeshValue *chain;
    size_t block[]; /* n labels followed by the first state of each block */
} Partition;

static void destroy_partition(MeshValue *value)
{
    Partition *p = value->data.native.payload;
    mesh_value_release(p->chain);
}

static MeshApiStatus import_partition(MeshContext *ctx, const char *id, const void *input, size_t size,
                                      MeshValue **out)
{
    if (strcmp(id, "markov.partition@1"))
        return MESH_UNSUPPORTED;
    if (!input || size != sizeof(MeshLumpingInput))
        return MESH_INVALID;
    const MeshLumpingInput *x = input;
    const size_t n = x->chain.states, k = x->blocks;
    if (!x->block || !k || k > n)
        return MESH_INVALID;
    size_t bytes, work, live;
    if (!mesh_api_add_size(n, k, &bytes) || !mesh_api_mul_size(bytes, sizeof(size_t), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Partition), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(MeshValue), &live) || !mesh_api_mul_size(live, 2, &work))
        return MESH_RANGE;

    MeshValue *chain = NULL, *value = NULL;
    MeshApiStatus s = mesh_process_import_markov(ctx, &x->chain, sizeof x->chain, &chain);
    if (s != MESH_OK)
        return s;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_LUMPING, bytes, 0, chain->meta.info.terms_upper);
    m.info.domain = MESH_DOMAIN_Q;
    m.info.coefficient_bits_upper = chain->meta.info.coefficient_bits_upper;
    m.layout[STATES] = n;
    m.layout[BLOCKS] = k;
    m.layout[MARKOV_INITIAL_DENOMINATOR] = chain->meta.layout[MARKOV_INITIAL_DENOMINATOR];
    m.layout[MARKOV_TRANSITION_DENOMINATOR] = chain->meta.layout[MARKOV_TRANSITION_DENOMINATOR];
    if (!mesh_api_add_size(m.retained_bytes, chain->meta.retained_bytes, &m.retained_bytes) ||
        !mesh_api_add_size(bytes, chain->meta.info.stored_bytes, &m.info.stored_bytes))
        s = MESH_RANGE;
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, work, live);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, work);
    if (s == MESH_OK) {
        s = mesh_native_new(ctx, &m, bytes, &value);
        if (s == MESH_OK) {
            Partition *p = value->data.native.payload;
            p->chain = chain;
            chain = NULL;
            size_t *first = p->block + n;
            for (size_t b = 0; b < k; ++b)
                first[b] = n;
            size_t found = 0;
            for (size_t i = 0; i < n; ++i) {
                const size_t b = x->block[i];
                if (b >= k) {
                    s = MESH_INVALID;
                    break;
                }
                p->block[i] = b;
                if (first[b] == n) {
                    first[b] = i;
                    ++found;
                }
            }
            if (found != k)
                s = MESH_INVALID;
        }
        mesh_api_end_kernel(ctx);
    }
    mesh_value_release(chain);
    if (s != MESH_OK)
        mesh_value_release(value);
    else
        *out = value;
    return s;
}

static bool reward_list(const MeshAttr *a, size_t n)
{
    return a && a->as.u64_list.length == n && a->as.u64_list.data;
}

/* All partial block sums lie in [0,1]. Their reduced denominators divide
 * the corresponding common denominator from S37. Retain those two bounds
 * separately so subsequent powers use the quotient dimension. */
static MeshApiStatus plan(const MeshBuiltinRoute *route, const MeshMetadata *m, const MeshRequest *req,
                          MeshMetadata *chain, MeshMetadata *out, MeshApiBound *bound)
{
    const size_t n = m->layout[STATES], k = m->layout[BLOCKS];
    const size_t initial = m->layout[MARKOV_INITIAL_DENOMINATOR];
    const size_t transition = m->layout[MARKOV_TRANSITION_DENOMINATOR];
    const bool rewards = route->output == MESH_KIND_NUM_VECTOR;
    if (rewards) {
        const MeshAttr *sign = mesh_native_attr(req, "negative", MESH_ATTR_U64_LIST);
        if (req->attr_count != (sign ? 3u : 2u) || (sign && !reward_list(sign, n)) ||
            !reward_list(mesh_native_attr(req, "numerators", MESH_ATTR_U64_LIST), n) ||
            !reward_list(mesh_native_attr(req, "denominators", MESH_ATTR_U64_LIST), n))
            return MESH_INVALID;
    } else if (req->attr_count)
        return MESH_INVALID;

    size_t bits, cells, bytes, heap;
    if (!mesh_api_add_size(initial > transition ? initial : transition, 1, &bits) ||
        !mesh_api_mul_size(k, k, &cells) || !mesh_api_add_size(cells, k, &cells) ||
        !mesh_api_mul_size(cells, sizeof(MeshNum), &bytes) ||
        !mesh_api_add_size(bytes, sizeof(Markov), &bytes) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, cells, &heap))
        return MESH_RANGE;
    *chain = mesh_api_metadata(MESH_KIND_MARKOV, bytes, 0, cells);
    chain->info.domain = MESH_DOMAIN_Q;
    chain->info.coefficient_bits_upper = bits;
    chain->layout[0] = k;
    chain->layout[MARKOV_INITIAL_DENOMINATOR] = initial;
    chain->layout[MARKOV_TRANSITION_DENOMINATOR] = transition;
    if (!mesh_api_add_size(chain->retained_bytes, heap, &chain->retained_bytes))
        return MESH_RANGE;
    *out = *chain;
    if (rewards) {
        MeshApiStatus s = mesh_vector_metadata(MESH_DOMAIN_Q, k, 64, out);
        if (s != MESH_OK)
            return s;
    }

    size_t ops, unit, scratch, row, work, live;
    if (!mesh_num_bound(MESH_DOMAIN_Q, bits, &unit, &scratch) ||
        !mesh_api_mul_size(n, n, &ops) || !mesh_api_add_size(ops, n, &ops) ||
        !mesh_api_mul_size(ops, 4, &ops) || !mesh_api_mul_size(ops, unit, &work) ||
        !mesh_api_mul_size(k, sizeof(MeshNum), &row) ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, k, &heap) ||
        !mesh_api_add_size(chain->retained_bytes, row, &live) ||
        !mesh_api_add_size(live, heap, &live) || !mesh_api_add_size(live, scratch, &live) ||
        !mesh_api_add_size(live, 8192, &live))
        return MESH_RANGE;
    if (rewards && (!mesh_num_bound(MESH_DOMAIN_Q, 64, &unit, &scratch) ||
                    !mesh_api_mul_size(n, 8, &ops) || !mesh_api_mul_size(ops, unit, &ops) ||
                    !mesh_api_add_size(work, ops, &work) ||
                    !mesh_api_add_size(live, out->retained_bytes, &live) ||
                    !mesh_api_add_size(live, scratch, &live)))
        return MESH_RANGE;
    if (!mesh_api_add_size(work, live, &work))
        return MESH_RANGE;
    *bound = (MeshApiBound){work, live};
    return MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    MeshMetadata chain;
    return plan(route, in[0], req, &chain, out, bound);
}

static MeshApiStatus equal(MeshContext *ctx, const MeshNum *a, const MeshNum *b)
{
    int cmp = 0;
    MeshApiStatus s = mesh_num_compare(ctx, MESH_DOMAIN_Q, a, b, &cmp);
    return s == MESH_OK && cmp ? MESH_INVALID : s;
}

static MeshApiStatus aggregate(MeshContext *ctx, const Partition *p, Markov *q)
{
    const Markov *source = p->chain->data.native.payload;
    const size_t n = source->n, k = q->n, bytes = k * sizeof(MeshNum);
    const size_t *first = p->block + n;
    MeshNum *scratch = NULL;
    MeshApiStatus s;
    scratch = mesh_api_alloc_storage(ctx, bytes, &s);
    if (s != MESH_OK)
        return s;
    memset(scratch, 0, bytes);
    /* Row zero aggregates initial masses. The first state of each block
     * builds its quotient row in place. Check every subsequent row against it. */
    for (size_t r = 0; r <= n && s == MESH_OK; ++r) {
        const size_t b = r ? p->block[r - 1] : 0;
        MeshNum *target = q->values + (r ? (b + 1) * k : 0);
        MeshNum *row = r && first[b] != r - 1 ? scratch : target;
        for (size_t j = 0; j < n && s == MESH_OK; ++j) {
            MeshNum *sum = &row[p->block[j]], next = {0};
            s = mesh_num_add(ctx, MESH_DOMAIN_Q, sum, &source->values[r * n + j], &next);
            mesh_num_clear(ctx, sum);
            *sum = next;
        }
        if (row == scratch) {
            for (size_t j = 0; j < k && s == MESH_OK; ++j)
                s = equal(ctx, &row[j], &target[j]);
            mesh_process_clear_nums(ctx, scratch, k);
        }
    }
    mesh_api_free(ctx, scratch, bytes);
    return s;
}

static MeshApiStatus lump_rewards(MeshContext *ctx, const Partition *p, const MeshRequest *req,
                                  const MeshMetadata *meta, MeshValue **out)
{
    const size_t n = p->chain->meta.layout[STATES];
    const size_t *first = p->block + n;
    const MeshAttr *num = mesh_native_attr(req, "numerators", MESH_ATTR_U64_LIST);
    const MeshAttr *den = mesh_native_attr(req, "denominators", MESH_ATTR_U64_LIST);
    const MeshAttr *sign = mesh_native_attr(req, "negative", MESH_ATTR_U64_LIST);
    uint64_t *ids;
    MeshNum *entries;
    MeshApiStatus s = mesh_vector_new(ctx, meta, out, &ids, &entries);
    for (size_t i = 0; i < n && s == MESH_OK; ++i) {
        const size_t b = p->block[i];
        const uint64_t negative = sign ? sign->as.u64_list.data[i] : 0;
        if (negative > 1)
            return MESH_INVALID;
        MeshNum reward = {0};
        s = mesh_process_rational_u64(ctx, num->as.u64_list.data[i], den->as.u64_list.data[i], &reward);
        if (s == MESH_OK && negative) {
            MeshNum neg = {0};
            s = mesh_num_neg(ctx, MESH_DOMAIN_Q, &reward, &neg);
            mesh_num_clear(ctx, &reward);
            reward = neg;
        }
        if (s == MESH_OK && first[b] == i) {
            ids[b] = b;
            entries[b] = reward;
        } else {
            if (s == MESH_OK)
                s = equal(ctx, &reward, &entries[b]);
            mesh_num_clear(ctx, &reward);
        }
    }
    return s;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    MeshMetadata chain, meta;
    MeshApiBound bound;
    MeshApiStatus s = plan(route, &in[0]->meta, req, &chain, &meta, &bound);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(ctx, bound.work);
    if (s != MESH_OK)
        return s;
    const Partition *p = in[0]->data.native.payload;
    MeshValue *result = NULL;
    s = mesh_native_new(ctx, &chain, chain.info.stored_bytes, &result);
    if (s == MESH_OK) {
        Markov *q = result->data.native.payload;
        q->n = chain.layout[0];
        s = aggregate(ctx, p, q);
    }
    if (s == MESH_OK && meta.kind == MESH_KIND_NUM_VECTOR) {
        mesh_value_release(result);
        result = NULL;
        s = lump_rewards(ctx, p, req, &meta, &result);
    }
    if (s == MESH_OK)
        *out = result;
    else
        mesh_value_release(result);
    mesh_api_end_kernel(ctx);
    return s;
}

static const MeshBuiltinRoute routes[] = {
    {"S62", "S62.lumping.quotient.v1", "distribution.quotient", 1, {MESH_KIND_LUMPING, 0, 0},
     MESH_KIND_MARKOV, MESH_PRECISION_EXACT, &mesh_lumping_module, false},
    {"S62", "S62.lumping.rewards.v1", "distribution.lump_rewards", 1, {MESH_KIND_LUMPING, 0, 0},
     MESH_KIND_NUM_VECTOR, MESH_PRECISION_EXACT, &mesh_lumping_module, false},
};

const MeshNativeModule mesh_lumping_module = {routes, sizeof routes / sizeof routes[0], import_partition,
                                             probe, run, NULL, NULL, destroy_partition, NULL};
