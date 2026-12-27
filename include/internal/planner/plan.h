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
    MAX_CONVERSION_STEPS = MESH_KIND_LIMIT,
};

typedef struct {
    const MeshBuiltinRoute *steps[MAX_CONVERSION_STEPS];
    MeshMetadata meta;
    MeshApiBound bound;
    size_t count;
} Conversion;

/* Graphs and plans own their requests. A plan can replace an unobserved
 * subexpression with a registered contraction. */
typedef struct {
    bool input, used, output;
    size_t slot, ninputs;
    MeshNodeId inputs[MESH_API_INPUTS];
    MeshRequest req;
    const MeshBuiltinRoute *route;
    MeshMetadata meta;
    MeshApiBound bound;
    const char *fusion;
    Conversion conversions[MESH_API_INPUTS];
} Node;

typedef struct {
    MeshMetadata metadata;
    MeshAxisGroup *axes;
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
    bool fusion_retry;
};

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
MESH_PRIVATE bool mesh_plan_matches_signature(const MeshValue *value, const InputSignature *signature);

#endif
