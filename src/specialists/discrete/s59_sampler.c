/* S59. For ordered masses w[j], store w[j] / sum(w[j..end]).
 * Sequential conditional choices telescope to w[j] / sum(w). No draw
 * uses floating point or reduces a random word modulo the denominator. */
#include "specialists/discrete/circuit.h"
#include <mesh/mesh.h>
#include <string.h>

typedef struct {
    MeshNum probability;
    size_t width;
} Choice;

typedef struct {
    MeshValue *circuit;
    size_t count, expected;
    Choice choices[];
} Sampler;

typedef struct {
    MeshRandomBit read;
    void *user;
    size_t used, limit;
} Stream;

static unsigned bit_at(const MeshInteger *x, size_t position)
{
    const uint32_t *digits = x->heap ? x->heap : x->small;
    return position / 32 < x->size ? (digits[position / 32] >> (position % 32)) & 1u : 0;
}

/* ceil(log2(denominator)). A canonical denominator of one is implicit.
 * Only nontrivial probabilities require randomness. */
static size_t draw_width(const MeshNum *p)
{
    if (!p->denominator.size)
        return 0;
    MeshNum den = {.numerator = p->denominator};
    size_t bits = mesh_num_bits(MESH_DOMAIN_NAT, &den);
    for (size_t i = 0; i + 1 < bits; ++i)
        if (bit_at(&p->denominator, i))
            return bits;
    return bits - 1;
}

static MeshApiStatus distribution(MeshContext *ctx, Sampler *sampler, const MeshNum *weights,
                                  Choice *choices, size_t count)
{
    MeshNum suffix = {0};
    MeshApiStatus status = MESH_OK;
    for (size_t j = count; j && status == MESH_OK;) {
        --j;
        if (!weights[j].numerator.sign)
            continue;
        MeshNum sum = {0};
        status = mesh_num_add(ctx, MESH_DOMAIN_Q, weights + j, &suffix, &sum);
        mesh_num_clear(ctx, &suffix);
        suffix = sum;
        if (status == MESH_OK)
            status = mesh_num_div(ctx, MESH_DOMAIN_Q, weights + j, &suffix, &choices[j].probability);
        if (status == MESH_OK) {
            choices[j].width = draw_width(&choices[j].probability);
            /* Each attempt succeeds with probability greater than 1/2.
             * Count every potentially visited nontrivial choice once. */
            sampler->expected = circuit_add(sampler->expected, circuit_mul(2, choices[j].width));
            if (sampler->expected == SIZE_MAX)
                status = MESH_BUDGET;
        }
    }
    mesh_num_clear(ctx, &suffix);
    return status;
}

static MeshApiStatus prepare(MeshContext *ctx, const MeshValue *input, const MeshMetadata *meta,
                             MeshValue **out)
{
    const Circuit *g = input->data.native.payload;
    if (g->total.numerator.sign <= 0)
        return MESH_INVALID;
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_native_new(ctx, meta, meta->info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    Sampler *sampler = v->data.native.payload;
    s = mesh_value_retain((MeshValue *)input);
    if (s == MESH_OK) {
        sampler->circuit = (MeshValue *)input;
        sampler->count = g->edges + g->values;
    }
    for (size_t i = 0; i < g->nodes && s == MESH_OK; ++i) {
        const MeshCircuitNode *node = g->node + i;
        if (node->op == MESH_CIRCUIT_DECISION)
            s = distribution(ctx, sampler, g->branch + g->start[i],
                             sampler->choices + g->start[i], node->count);
    }
    for (size_t a = 0; a < g->n && s == MESH_OK; ++a)
        s = distribution(ctx, sampler, g->weight + g->offset[a],
                         sampler->choices + g->edges + g->offset[a], g->offset[a + 1] - g->offset[a]);
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

/* Compare the random integer with both bounds as bits arrive, most
 * significant first. Rejections consume the entire candidate. */
static MeshApiStatus choose(Stream *stream, const Choice *choices, size_t count, uint64_t *coordinate)
{
    for (size_t i = 0; i < count; ++i) {
        const MeshNum *p = &choices[i].probability;
        if (!p->numerator.sign)
            continue;
        size_t width = choices[i].width;
        int numerator, denominator;
        do {
            numerator = width ? 0 : -1;
            denominator = !width || bit_at(&p->denominator, width) ? -1 : 0;
            for (size_t j = width; j;) {
                if (stream->used == stream->limit)
                    return MESH_BUFFER_SMALL;
                uint8_t bit = 2;
                MeshApiStatus s = stream->read(stream->user, &bit);
                if (s != MESH_OK)
                    return s;
                ++stream->used;
                if (bit > 1)
                    return MESH_INVALID;
                --j;
                if (!numerator)
                    numerator = (int)bit - (int)bit_at(&p->numerator, j);
                if (!denominator)
                    denominator = (int)bit - (int)bit_at(&p->denominator, j);
            }
        } while (denominator >= 0);
        if (numerator < 0) {
            *coordinate = i;
            return MESH_OK;
        }
    }
    return MESH_INTERNAL; /* A positive-mass path always has a positive last option. */
}

static MeshApiStatus draw(MeshContext *ctx, const Sampler *sampler, Stream *stream,
                          const MeshMetadata *meta, MeshValue **out)
{
    const Circuit *g = sampler->circuit->data.native.payload;
    MeshValue *v = NULL;
    MeshApiStatus s = mesh_native_new(ctx, meta, meta->info.stored_bytes, &v);
    if (s != MESH_OK)
        return s;
    void *storage = NULL;
    s = mesh_api_alloc(ctx, g->nodes, &storage);
    if (s != MESH_OK) {
        mesh_value_release(v);
        return s;
    }
    unsigned char *active = storage;
    memset(active, 0, g->nodes);
    active[g->nodes - 1] = 1;
    uint64_t *words = v->data.native.payload, *x = words + 2;
    for (size_t a = 0; a < g->n; ++a)
        x[a] = UINT64_MAX;

    /* Reverse topological order visits a shared suffix only once. AND
     * siblings cannot share a nonempty scope. At a decision exactly one
     * child is active. A positive path cannot reach FALSE. */
    for (size_t i = g->nodes; i && s == MESH_OK;) {
        --i;
        if (!active[i])
            continue;
        const MeshCircuitNode *node = g->node + i;
        if (node->op == MESH_CIRCUIT_AND) {
            for (size_t j = 0; j < node->count; ++j)
                active[node->children[j]] = 1;
        } else if (node->op == MESH_CIRCUIT_DECISION) {
            s = choose(stream, sampler->choices + g->start[i], node->count, x + node->axis);
            if (s == MESH_OK)
                active[node->children[x[node->axis]]] = 1;
        } else if (node->op != MESH_CIRCUIT_TRUE)
            s = MESH_INTERNAL;
    }
    for (size_t a = 0; a < g->n && s == MESH_OK; ++a)
        if (x[a] == UINT64_MAX)
            s = choose(stream, sampler->choices + g->edges + g->offset[a],
                       g->offset[a + 1] - g->offset[a], x + a);
    mesh_api_free(ctx, storage, g->nodes);
    if (s == MESH_OK) {
        words[0] = stream->used;
        words[1] = sampler->expected;
        *out = v;
    } else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus draw_bound(const MeshMetadata *input, size_t limit, MeshMetadata *out,
                                MeshApiBound *bound)
{
    const size_t *shape = input->layout;
    size_t words = circuit_add(shape[0], 2), bytes = circuit_mul(words, sizeof(uint64_t));
    if (bytes == SIZE_MAX)
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, bytes, 0, 0);
    out->layout[MESH_VECTOR_LENGTH] = words;
    bound->live_bytes = circuit_add(out->retained_bytes, shape[1]);
    size_t visits = circuit_add(shape[1], circuit_add(shape[2], shape[3]));
    bound->work = circuit_add(circuit_mul(2, bytes), circuit_mul(32, circuit_add(visits, limit)));
    return bound->live_bytes == SIZE_MAX || bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus probe(const MeshBuiltinRoute *route, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *input = inputs[0];
    if (route->output == MESH_KIND_U64_VECTOR) {
        const MeshAttr *bits = mesh_native_attr(req, "bits", MESH_ATTR_U64_LIST);
        if (!bits || req->attr_count != 1 ||
            (bits->as.u64_list.length && !bits->as.u64_list.data))
            return MESH_INVALID;
        return draw_bound(input, bits->as.u64_list.length, out, bound);
    }
    if (req->attr_count)
        return MESH_INVALID;
    /* Each suffix sum has the same common-denominator bound as its
     * decision. Dividing two such numbers adds their widths. */
    size_t count = circuit_add(input->layout[2], input->layout[3]);
    size_t bits = circuit_mul(2, input->factor_table_bits_upper);
    size_t bytes = circuit_add(sizeof(Sampler), circuit_mul(count, sizeof(Choice)));
    size_t heap, unit, scratch;
    if (!bits || bytes == SIZE_MAX || bits == SIZE_MAX ||
        !mesh_num_heap_bound(MESH_DOMAIN_Q, bits, count, &heap) ||
        !mesh_num_bound(MESH_DOMAIN_Q, bits, &unit, &scratch))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_SAMPLER, bytes, input->layout[0], input->layout[0]);
    memcpy(out->layout, input->layout, sizeof out->layout);
    out->info.terms_upper = count;
    out->info.coefficient_bits_upper = bits;
    size_t local = circuit_add(out->retained_bytes, heap);
    out->retained_bytes = circuit_add(local, input->retained_bytes);
    bound->live_bytes = circuit_add(local, circuit_mul(2, scratch));
    bound->work = circuit_add(circuit_mul(2, bound->live_bytes),
                              circuit_add(input->layout[1], circuit_mul(3, circuit_mul(unit, count))));
    return out->retained_bytes == SIZE_MAX || bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus begin(MeshContext *ctx, const MeshMetadata *result, const MeshApiBound *bound)
{
    MeshApiStatus s = mesh_api_check_metadata(ctx, result);
    if (s == MESH_OK)
        s = mesh_api_admit(ctx, bound->work, bound->live_bytes);
    return s == MESH_OK ? mesh_api_begin_kernel(ctx, bound->work) : s;
}

static MeshApiStatus next_word(void *user, uint8_t *bit)
{
    const uint64_t **cursor = user;
    *bit = (uint8_t)*(*cursor)++;
    return MESH_OK;
}

static MeshApiStatus run(MeshContext *ctx, const MeshBuiltinRoute *route,
                         const MeshValue *const *inputs, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *input = &inputs[0]->meta;
    MeshMetadata result;
    MeshApiBound bound;
    MeshApiStatus s = probe(route, &input, req, &result, &bound);
    if (s == MESH_OK)
        s = begin(ctx, &result, &bound);
    if (s != MESH_OK)
        return s;
    if (route->output == MESH_KIND_SAMPLER)
        s = prepare(ctx, inputs[0], &result, out);
    else {
        const MeshAttr *attr = mesh_native_attr(req, "bits", MESH_ATTR_U64_LIST);
        const uint64_t *cursor = attr->as.u64_list.data;
        Stream stream = {next_word, &cursor, 0, attr->as.u64_list.length};
        for (size_t i = 0; i < stream.limit; ++i)
            if (cursor[i] > 1) {
                s = MESH_INVALID;
                break;
            }
        if (s == MESH_OK)
            s = draw(ctx, inputs[0]->data.native.payload, &stream, &result, out);
    }
    mesh_api_end_kernel(ctx);
    return s;
}

MeshApiStatus mesh_sampler_draw(MeshContext *ctx, const MeshValue *value, MeshRandomBit read_bit,
                                void *user, size_t bit_limit, MeshValue **out)
{
    const char *operation = "circuit.sample";
    if (!ctx || !value || value->context != ctx || value->meta.kind != MESH_KIND_SAMPLER ||
        !read_bit || !out)
        return mesh_api_fail(ctx, MESH_INVALID, UINT32_MAX, operation, NULL, NULL);
    mesh_api_clear_diagnostic(ctx);
    MeshMetadata result;
    MeshApiBound bound;
    MeshApiStatus s = draw_bound(&value->meta, bit_limit, &result, &bound);
    if (s == MESH_OK)
        s = begin(ctx, &result, &bound);
    if (s == MESH_OK) {
        Stream stream = {read_bit, user, 0, bit_limit};
        s = draw(ctx, value->data.native.payload, &stream, &result, out);
        mesh_api_end_kernel(ctx);
    }
    return s == MESH_OK ? s : mesh_api_fail(ctx, s, UINT32_MAX, operation, NULL, NULL);
}

static MeshApiStatus axis(const MeshValue *value, const char *space, size_t i, MeshAxisGroup *out)
{
    const Sampler *sampler = value->data.native.payload;
    return mesh_value_axis_group(sampler->circuit, space, i, out);
}

static void destroy(MeshValue *v)
{
    Sampler *sampler = v->data.native.payload;
    if (!sampler)
        return;
    for (size_t i = 0; i < sampler->count; ++i)
        mesh_num_clear(v->context, &sampler->choices[i].probability);
    mesh_value_release(sampler->circuit);
}

static const MeshBuiltinRoute routes[] = {
    {"S59", "S59.circuit.prepare.v1", "circuit.prepare", 1, {MESH_KIND_CIRCUIT}, MESH_KIND_SAMPLER,
     MESH_PRECISION_EXACT, &mesh_sampler_module, false},
    {"S59", "S59.circuit.sample.v1", "circuit.sample", 1, {MESH_KIND_SAMPLER}, MESH_KIND_U64_VECTOR,
     MESH_PRECISION_EXACT, &mesh_sampler_module, false}
};

const MeshNativeModule mesh_sampler_module = {
    .routes = routes, .route_count = sizeof routes / sizeof routes[0], .probe = probe,
    .run = run, .axis = axis, .destroy = destroy
};
