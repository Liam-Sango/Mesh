#ifndef MESH_INTERNAL_PLAN_H
#define MESH_INTERNAL_PLAN_H

/* Compilation owns copied requests and signatures. Route pointers refer to registry storage.
 * Recheck generation and input compatibility before executing a reusable plan. */

#include "core/visibility.h"
#include "api/native.h"

enum {
    PROBE_WORK = 512,
    RUN_NODE_WORK = 512,
    RUN_OUTPUT_WORK = 128,
    CHECK_INTERVAL_WORK = 64,
    INLINE_CONVERSION_STEPS = 2,
    MAX_CONVERSION_STEPS = MESH_KIND_LIMIT,
};

_Static_assert(MAX_CONVERSION_STEPS <= UINT8_MAX, "conversion step count fits in uint8_t");

/* The default search depth fits inline. Longer paths share their suffix
 * while frontier states compete. Only the search may mutate a unique suffix. */
typedef struct {
    size_t references, bytes;
    const MeshBuiltinRoute *steps[];
} ConversionTail;

typedef struct {
    const MeshBuiltinRoute *steps[INLINE_CONVERSION_STEPS];
    ConversionTail *tail;
    MeshMetadata meta;
    MeshApiBound bound;
    /* Keep the overflow flag in the old size_t count slot. */
    uint8_t count;
    bool work_overflow;
} Conversion;

static inline const MeshBuiltinRoute *mesh_plan_step(const Conversion *path, size_t i)
{
    return i < INLINE_CONVERSION_STEPS ? path->steps[i] : path->tail->steps[i - INLINE_CONVERSION_STEPS];
}

/* Graphs and plans own their requests. A plan can replace an unobserved
 * subexpression with a registered contraction. */
typedef struct {
    bool input, used, output, work_overflow;
    size_t slot, ninputs;
    MeshNodeId inputs[MESH_API_INPUTS];
    MeshRequest req;
    const MeshBuiltinRoute *route;
    MeshMetadata meta;
    MeshApiBound bound;
    const char *fusion;
    Conversion conversions[MESH_API_INPUTS];
} Node;

/* A tail belongs to one operand of one node. Its owners can only be the
 * current search, the best candidate, the allocated frontier slots and the
 * final plan. The slot allocation bound keeps the reference count in range. */
static inline void mesh_plan_retain_paths(const Node *node)
{
    for (size_t i = 0; i < node->ninputs; ++i)
        if (node->conversions[i].tail)
            ++node->conversions[i].tail->references;
}

static inline void mesh_plan_release_tail(MeshContext *ctx, Conversion *path)
{
    ConversionTail *tail = path->tail;
    if (tail && !--tail->references)
        mesh_api_free(ctx, tail, tail->bytes);
    path->tail = NULL;
}

static inline void mesh_plan_release_paths(MeshContext *ctx, Node *node)
{
    for (size_t i = 0; i < node->ninputs; ++i)
        mesh_plan_release_tail(ctx, &node->conversions[i]);
}

typedef struct {
    MeshMetadata metadata;
    union {
        MeshAxisGroup *axes;
        MeshValue *source;
    };
    size_t first_count, second_count, bytes;
    const char *first_space, *second_space;
} InputSignature;

/* The builder stores only dependencies and owned requests. Conversion
 * paths, metadata and execution bounds belong to the compiled plan. */
typedef struct {
    bool input;
    size_t slot, ninputs;
    MeshNodeId inputs[MESH_API_INPUTS];
    MeshRequest req;
} GraphNode;

struct MeshGraph {
    MeshContext *ctx;
    GraphNode *nodes;
    size_t count, capacity, slots;
    MeshNodeId *outputs;
    size_t noutputs;
};
struct MeshPlan {
    MeshContext *ctx;
    uint64_t generation;
    Node *nodes;
    size_t count, slots;
    MeshNodeId *outputs;
    size_t noutputs;
    InputSignature *signatures;
    MeshPolicy policy;
    size_t work, peak, candidates, signature_work;
    bool fusion_retry, search_truncated, work_overflow;
};

/* Only aggregate work may overflow under incremental execution. Every
 * individual conversion and kernel still has a finite probe and bounded phases. */
static inline bool mesh_plan_sum_work(MeshPlan *plan, size_t units)
{
    if (plan->work_overflow || mesh_api_add_size(plan->work, units, &plan->work))
        return true;
    if (!mesh_api_incremental(plan->ctx))
        return false;
    plan->work_overflow = true;
    return true;
}

static inline bool mesh_plan_sum_node_work(MeshPlan *plan, const Node *node)
{
    if (node->work_overflow) {
        if (!mesh_api_incremental(plan->ctx))
            return false;
        plan->work_overflow = true;
    }
    return mesh_plan_sum_work(plan, node->bound.work);
}

static inline MeshApiStatus mesh_plan_charge_pass(MeshContext *ctx, size_t bytes)
{
    return mesh_api_charge(ctx, mesh_api_v2(ctx) ? mesh_api_byte_work(bytes) : bytes);
}

static inline MeshApiStatus mesh_plan_v2_charge(MeshContext *ctx, size_t events)
{
    return mesh_api_v2(ctx) ? mesh_api_charge(ctx, events) : MESH_OK;
}

static inline void *mesh_plan_alloc(MeshContext *c, size_t n, MeshApiStatus *status)
{
    void *p = NULL;
    *status = mesh_api_alloc(c, n, &p);
    return p;
}

/* Publish a diagnostic for every fallible public graph and plan operation. */
static inline MeshApiStatus mesh_plan_finish(MeshContext *c, MeshApiStatus status)
{
    if (status == MESH_OK) {
        mesh_api_clear_diagnostic(c);
        return status;
    }
    if (!c || c->diagnostic.code == MESH_OK)
        return mesh_api_fail(c, status, UINT32_MAX, NULL, NULL, NULL);
    return status;
}

MESH_PRIVATE MeshApiStatus mesh_plan_text_length(MeshContext *c, const char *s, size_t *length);
MESH_PRIVATE char *mesh_plan_copy_string(MeshContext *c, const char *s, MeshApiStatus *status);
MESH_PRIVATE void mesh_plan_free_string(MeshContext *c, const char *s);
MESH_PRIVATE void mesh_plan_free_request(MeshContext *ctx, MeshRequest *request);
MESH_PRIVATE MeshApiStatus mesh_plan_copy_request(MeshContext *ctx, const MeshRequest *src, MeshRequest *dst);
MESH_PRIVATE void mesh_plan_free_nodes(MeshContext *c, Node *n, size_t count);
MESH_PRIVATE MeshApiStatus mesh_plan_copy_signatures(MeshPlan *plan, const MeshValue *const *inputs);
MESH_PRIVATE bool mesh_plan_relation_bounds_fit(const MeshMetadata *value, const MeshMetadata *limit);
MESH_PRIVATE bool mesh_plan_tt_bounds_fit(const MeshMetadata *value, const MeshMetadata *limit);
MESH_PRIVATE MeshApiStatus mesh_plan_validate_signature(MeshContext *ctx, const MeshValue *value,
                                                        const InputSignature *signature);

#endif
