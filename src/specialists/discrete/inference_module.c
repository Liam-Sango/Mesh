/* Probes use the immutable model retained by inputs and plan signatures. */
#include "specialists/discrete/inference.h"
#include <string.h>

typedef enum {
    VALIDATE, BAG, PREPARE, TOTAL, MARGINAL, CONDITION, WITNESS, STATISTICS, NORMALIZE, TOPK
} Operation;

#define ROUTE(id, name, in, out) \
    {id, id ".inference." name ".v1", "inference." name, 1, {MESH_KIND_##in}, MESH_KIND_##out, \
     MESH_PRECISION_EXACT, &mesh_inference_module, false}

static const MeshBuiltinRoute routes[] = {
    [VALIDATE] = ROUTE("S51", "validate", INFERENCE_INPUT, DECOMPOSITION),
    [BAG] = ROUTE("S51", "bag", DECOMPOSITION, U64_VECTOR),
    [PREPARE] = ROUTE("S52", "prepare", DECOMPOSITION, MESSAGES),
    [TOTAL] = ROUTE("S52", "total", MESSAGES, NUM_NAT),
    [MARGINAL] = ROUTE("S52", "marginal", MESSAGES, NUM_VECTOR),
    [CONDITION] = ROUTE("S53", "condition", DECOMPOSITION, NUM_NAT),
    [WITNESS] = ROUTE("S53", "witness", DECOMPOSITION, U64_VECTOR),
    [STATISTICS] = ROUTE("S54", "statistics", MESSAGES, NUM_VECTOR),
    [NORMALIZE] = ROUTE("S54", "normalize", MESSAGES, NUM_VECTOR),
    [TOPK] = ROUTE("S55", "topk", DECOMPOSITION, U64_VECTOR)
};
#undef ROUTE

static size_t cache_count(const Inference *m)
{
    return inf_mul(inf_add(inf_mul(2, m->edges), m->cells), m->stride);
}

static size_t scratch_count(const Inference *m, bool condition)
{
    return inf_add(inf_workspace(m), condition ? inf_mul(m->edges, m->stride) : 0);
}

static size_t scratch_bytes(const Inference *m, bool condition)
{
    return inf_add(inf_mul(scratch_count(m, condition), sizeof(MeshNum)),
                   inf_mul(inf_add(m->n, m->max_degree), sizeof(size_t)));
}

static MeshApiStatus options(Operation op, const Inference *m, const MeshRequest *req, size_t *index)
{
    const MeshAttr *a;
    *index = 0;
    if (op == BAG || op == MARGINAL) {
        a = mesh_native_attr(req, "bag", MESH_ATTR_U64);
        if (!a || a->as.u64 >= m->bags || req->attr_count != (op == BAG ? 1u : 2u))
            return MESH_INVALID;
        *index = (size_t)a->as.u64;
        if (op == MARGINAL) {
            a = mesh_native_attr(req, "length", MESH_ATTR_U64);
            if (!a || a->as.u64 != m->bag[*index].cells)
                return MESH_INVALID;
        }
    } else if (op == TOPK) {
        a = mesh_native_attr(req, "k", MESH_ATTR_U64);
        if (!a || !a->as.u64 || a->as.u64 > SIZE_MAX || req->attr_count != 1 ||
            m->domain != MESH_DOMAIN_MINPLUS || m->cuts)
            return MESH_INVALID;
        *index = (size_t)a->as.u64;
    } else if (req->attr_count || (op == PREPARE && m->cuts) ||
               ((op == STATISTICS || op == NORMALIZE) && m->stride == 1) ||
               (op == WITNESS && m->domain != MESH_DOMAIN_BOOL && m->domain != MESH_DOMAIN_MINPLUS))
        return MESH_INVALID;
    return MESH_OK;
}

static MeshApiStatus describe_cache(const MeshMetadata *input, bool prepare, MeshMetadata *out)
{
    const Inference *m = input->inference;
    size_t count = prepare ? cache_count(m) : 0;
    size_t bytes = inf_add(sizeof(InferenceCache), inf_mul(count, sizeof(MeshNum))), heap;
    if (bytes == SIZE_MAX || !mesh_num_heap_bound(m->domain, m->bits, count, &heap))
        return MESH_BUDGET;
    *out = mesh_api_metadata(prepare ? MESH_KIND_MESSAGES : MESH_KIND_DECOMPOSITION, bytes, m->n, m->n);
    out->inference = m;
    out->info.domain = m->domain;
    out->info.coefficient_bits_upper = prepare ? m->bits : input->info.coefficient_bits_upper;
    out->info.terms_upper = prepare ? count : input->info.terms_upper;
    out->retained_bytes = inf_add(out->retained_bytes, inf_add(input->retained_bytes, heap));
    return out->retained_bytes == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

/* The same checked envelope is used for probing, direct preparation on
 * import and execution. Retained input storage is already live at entry. */
static MeshApiStatus probe(const MeshBuiltinRoute *r, const MeshMetadata *const *inputs,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *input = inputs[0];
    const Inference *m = input->inference;
    if (!m)
        return MESH_INVALID;
    Operation op = (Operation)(r - routes);
    size_t index;
    MeshApiStatus s = options(op, m, req, &index);
    if (s != MESH_OK)
        return s;
    size_t work = 256, extra = 0, ops = 0, bits = m->bits, retained = 0;
    if (op == VALIDATE || op == PREPARE) {
        s = describe_cache(input, op == PREPARE, out);
        if (s != MESH_OK)
            return s;
        retained = input->retained_bytes;
        if (op == VALIDATE) {
            work = inf_add(work, m->validation);
            extra = m->n;
        }
    } else if (op == WITNESS || op == TOPK || op == BAG) {
        size_t length;
        if (op == BAG)
            length = inf_add(5, m->bag[index].shared);
        else {
            size_t k = op == WITNESS ? 1 : index;
            size_t width = inf_add(m->n, 1), slots = inf_add(k, 1);
            length = inf_add(1, inf_mul(width, k));
            extra = inf_trace_bytes(m, k);
            size_t joins = inf_mul(inf_mul(slots, slots), slots);
            work = inf_mul(inf_mul(m->visits, m->cases), inf_mul(joins, inf_mul(16, width)));
        }
        *out = mesh_api_metadata(MESH_KIND_U64_VECTOR, inf_mul(length, sizeof(uint64_t)), 0, 0);
        out->layout[MESH_VECTOR_LENGTH] = length;
    } else if (op == TOTAL || op == CONDITION) {
        *out = mesh_native_scalar_metadata(m->domain, bits);
        ops = 1;
    } else {
        size_t length = op == MARGINAL ? m->bag[index].cells : m->stride;
        if (op == NORMALIZE) {
            --length;
            bits = inf_mul(2, bits);
        }
        s = mesh_vector_metadata(m->domain, length, bits, out);
        if (s != MESH_OK)
            return s;
        ops = length;
    }
    if (op == PREPARE || op == CONDITION) {
        bool condition = op == CONDITION;
        size_t heap, scratch = scratch_count(m, condition);
        if (!mesh_num_heap_bound(m->domain, bits, inf_add(scratch, 8), &heap))
            return MESH_BUDGET;
        extra = inf_add(heap, scratch_bytes(m, condition));
        size_t visits = inf_add(m->visits, m->cuts);
        ops = inf_mul(inf_mul(m->cases, visits), inf_mul(m->stride, condition ? 4 : 16));
    }
    if (ops) {
        size_t unit, temp;
        if (!mesh_num_bound(m->domain, bits, &unit, &temp))
            return MESH_BUDGET;
        extra = inf_add(extra, temp);
        work = inf_add(work, inf_mul(unit, ops));
    }
    if (!out->info.bounds_known || out->retained_bytes < retained)
        return MESH_BUDGET;
    bound->live_bytes = inf_add(out->retained_bytes - retained, extra);
    bound->work = inf_add(work, inf_mul(2, bound->live_bytes));
    return bound->work == SIZE_MAX ? MESH_BUDGET : MESH_OK;
}

static MeshApiStatus sweep(MeshContext *c, const Inference *m, InferenceCache *cache, MeshValue **out)
{
    size_t bytes = scratch_bytes(m, !cache);
    size_t count = scratch_count(m, !cache);
    void *storage;
    MeshApiStatus s = mesh_api_alloc(c, bytes, &storage);
    if (s != MESH_OK)
        return s;
    memset(storage, 0, bytes);
    MeshNum *work = storage;
    if (cache) {
        size_t *x = (size_t *)(void *)(work + count) + m->max_degree;
        s = inf_pass(c, m, x, cache->cells, cache->cells + m->stride * m->edges, work);
    } else {
        s = inf_condition(c, m, work, out);
    }
    for (size_t i = 0; i < count; ++i)
        mesh_num_clear(c, work + i);
    mesh_api_free(c, storage, bytes);
    return s;
}

static MeshApiStatus build(MeshContext *c, const MeshValue *source, const MeshMetadata *meta,
                           MeshValue **out)
{
    const Inference *m = meta->inference;
    bool prepare = meta->kind == MESH_KIND_MESSAGES;
    MeshApiStatus s = prepare ? MESH_OK : inf_validate(c, m);
    MeshValue *v = NULL;
    if (s == MESH_OK)
        s = mesh_native_new(c, meta, meta->info.stored_bytes, &v);
    if (s == MESH_OK)
        s = mesh_value_retain((MeshValue *)source);
    if (s == MESH_OK) {
        InferenceCache *cache = v->data.native.payload;
        cache->source = (MeshValue *)source;
        if (prepare) {
            cache->count = cache_count(m);
            s = sweep(c, m, cache, NULL);
        }
    }
    if (s == MESH_OK)
        *out = v;
    else
        mesh_value_release(v);
    return s;
}

static MeshApiStatus run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *inputs,
                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *input = &inputs[0]->meta;
    const Inference *m = input->inference;
    Operation op = (Operation)(r - routes);
    MeshMetadata result;
    MeshApiBound bound;
    size_t index = 0;
    MeshApiStatus s = probe(r, &input, req, &result, &bound);
    if (s == MESH_OK)
        s = options(op, m, req, &index);
    if (s == MESH_OK)
        s = mesh_api_check_metadata(c, &result);
    if (s == MESH_OK)
        s = mesh_api_admit(c, bound.work, bound.live_bytes);
    if (s == MESH_OK)
        s = mesh_api_begin_kernel(c, bound.work);
    if (s != MESH_OK)
        return s;

    const InferenceCache *cache = inputs[0]->data.native.payload;
    switch (op) {
    case VALIDATE:
    case PREPARE:
        s = build(c, inputs[0], &result, out);
        break;
    case BAG:
        s = inf_bag(c, m, index, out);
        break;
    case WITNESS:
    case TOPK:
        s = inf_trace(c, m, op == WITNESS ? 1 : index, out);
        break;
    case CONDITION:
        s = sweep(c, m, NULL, out);
        break;
    case TOTAL:
        s = mesh_native_number(c, m->domain, cache->cells, out);
        break;
    case MARGINAL: {
        size_t base = 2 * m->edges + m->bag[index].offset;
        s = inf_vector(c, &result, cache->cells + base * m->stride, m->stride, false, out);
        break;
    }
    case STATISTICS:
    case NORMALIZE:
        s = inf_vector(c, &result, cache->cells, 1, op == NORMALIZE, out);
        break;
    }
    mesh_api_end_kernel(c);
    return s;
}

/* Convenience imports share exactly the same verifier and preparation
 * kernels as a sequence of calls on the raw model. */
static MeshApiStatus import_model(MeshContext *c, const char *format, const void *data, size_t bytes,
                                  MeshValue **out)
{
    if (!strcmp(format, "inference.input@1/from-factor-graph"))
        return bytes == sizeof(MeshInferenceGraphInput) ? inf_bridge(c, data, out) : MESH_INVALID;
    bool prepare = !strcmp(format, "inference.messages@1");
    bool validate = prepare || !strcmp(format, "inference.tree@1");
    if (!validate && strcmp(format, "inference.input@1"))
        return MESH_UNSUPPORTED;
    if (bytes != sizeof(MeshInferenceInput))
        return MESH_INVALID;
    MeshValue *value = NULL;
    MeshApiStatus s = inf_import(c, data, &value);
    const Operation steps[] = {VALIDATE, PREPARE};
    for (size_t i = 0; s == MESH_OK && i < (prepare ? 2u : validate ? 1u : 0u); ++i) {
        const MeshBuiltinRoute *r = routes + steps[i];
        const MeshValue *input = value;
        MeshRequest req = {.operation_id = r->operation_id};
        value = NULL;
        s = run(c, r, &input, &req, &value);
        mesh_value_release((MeshValue *)input);
    }
    if (s == MESH_OK)
        *out = value;
    return s;
}

static void destroy(MeshValue *v)
{
    if (!v->data.native.payload)
        return;
    if (v->meta.kind == MESH_KIND_INFERENCE_INPUT) {
        Inference *m = v->data.native.payload;
        for (size_t i = 0; i < m->initialized; ++i)
            mesh_num_clear(v->context, m->table + i);
    } else {
        InferenceCache *cache = v->data.native.payload;
        for (size_t i = 0; i < cache->count; ++i)
            mesh_num_clear(v->context, cache->cells + i);
        mesh_value_release(cache->source);
    }
}

static MeshApiStatus axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    const Inference *m = v->meta.inference;
    if (strcmp(space, "domain") || i >= m->n)
        return MESH_INVALID;
    *out = (MeshAxisGroup){m->ids[i], 1, m->arity[i]};
    return MESH_OK;
}

const MeshNativeModule mesh_inference_module = {
    .routes = routes, .route_count = sizeof routes / sizeof routes[0], .import = import_model,
    .probe = probe, .run = run, .destroy = destroy, .axis = axis
};
