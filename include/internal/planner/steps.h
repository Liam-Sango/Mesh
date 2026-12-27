#ifndef MESH_INTERNAL_PLANNER_STEPS_H
#define MESH_INTERNAL_PLANNER_STEPS_H

#include "planner/plan.h"

/* A visitor sees a transient route candidate. Copy the node to keep it.
 * Frontier states may share copied fusion requests until selection finishes. */
typedef MeshApiStatus (*ConsiderRoute)(void *, const Node *);

typedef struct FusedRequest {
    struct FusedRequest *next;
    MeshRequest request;
} FusedRequest;

static inline bool precision_ok(MeshPrecision p, MeshPrecision g)
{
    return p == g || (p == MESH_PRECISION_ENCLOSED && g == MESH_PRECISION_EXACT);
}

static inline bool combine_bound(MeshApiBound left, MeshApiBound right, MeshApiBound *out)
{
    return mesh_api_add_size(left.work, right.work, &out->work) &&
           mesh_api_add_size(left.live_bytes, right.live_bytes, &out->live_bytes);
}

static inline bool tolerance_requested(const MeshPolicy *policy)
{
    return policy->use_abs_tolerance || policy->use_rel_tolerance;
}

static inline bool interval_vector(const MeshMetadata *meta)
{
    return meta->kind == MESH_KIND_NUM_VECTOR && meta->info.domain == MESH_DOMAIN_INTERVAL;
}

/* Return a static pattern ID if the consumer can reuse a shared normalization. */
MESH_PRIVATE const char *mesh_plan_shared_fusion(const MeshPlan *plan, const Node *consumer);
/* Only on a match, report the producer and a static reason. The returned ID is static. */
MESH_PRIVATE const char *mesh_plan_skipped_fusion(const MeshPlan *plan, const Node *node,
                                                  MeshNodeId *producer, const char **reason);
MESH_PRIVATE MeshApiStatus mesh_plan_probe_route(const MeshBuiltinRoute *route,
                                                 const MeshMetadata *const *inputs,
                                                 const MeshRequest *request, MeshMetadata *meta,
                                                 MeshApiBound *bound);
MESH_PRIVATE int mesh_plan_compare_implementations(const Node *left, const Node *right);
MESH_PRIVATE size_t mesh_plan_conversion_steps(const Node *node);
MESH_PRIVATE MeshApiStatus mesh_plan_select_route(MeshContext *ctx, Node *node, Node *nodes,
                                                  const MeshPolicy *policy, const char *pin, size_t *visits,
                                                  const char **why, ConsiderRoute consider, void *state);
MESH_PRIVATE Node *mesh_plan_single_consumer(const MeshPlan *plan, MeshNodeId producer);
MESH_PRIVATE MeshApiStatus mesh_plan_try_fusion(MeshPlan *plan, MeshNodeId producer_id, Node *consumer,
                                                bool *used_fusion, FusedRequest **retained);
MESH_PRIVATE bool mesh_plan_overhead(const MeshPlan *plan, const Node *nodes, MeshApiBound *bound);
MESH_PRIVATE MeshApiStatus mesh_plan_compile_frontier(MeshPlan *plan, const MeshValue *const *inputs,
                                                      size_t width, bool fuse, bool *used_fusion);
MESH_PRIVATE MeshApiStatus mesh_plan_compile_pinned(MeshContext *ctx, const MeshGraph *graph,
                                                    const MeshValue *const *inputs, size_t count,
                                                    const MeshPolicy *policy, const char *pin,
                                                    MeshPlan **out);
MESH_PRIVATE MeshApiStatus mesh_plan_output_tolerance(const MeshValue *value, const MeshMetadata *planned,
                                                      const MeshPolicy *policy);
MESH_PRIVATE bool mesh_plan_metadata_within(const MeshMetadata *actual, const MeshMetadata *limit);

#endif
