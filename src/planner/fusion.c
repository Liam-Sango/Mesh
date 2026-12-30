/* Fuse only when eliminating a producer preserves observable outputs. The same pattern checks
 * explain skipped opportunities. */
#include "planner/steps.h"
#include "specialists/discrete/discrete.h"
#include "specialists/algebra/symbolic.h"
#include "specialists/linear/tensor.h"
#include <string.h>

Node *mesh_plan_single_consumer(const MeshPlan *plan, MeshNodeId producer, MeshApiStatus *status)
{
    for (size_t i = 0; i < plan->noutputs; ++i) {
        *status = mesh_plan_v2_charge(plan->ctx, 1);
        if (*status != MESH_OK)
            return NULL;
        if (plan->outputs[i] == producer)
            return NULL;
    }
    Node *consumer = NULL;
    for (size_t i = producer + 1; i < plan->count; ++i) {
        *status = mesh_plan_v2_charge(plan->ctx, 1);
        if (*status != MESH_OK)
            return NULL;
        Node *node = &plan->nodes[i];
        if (!node->used)
            continue;
        for (size_t j = 0; j < node->ninputs; ++j) {
            *status = mesh_plan_v2_charge(plan->ctx, 1);
            if (*status != MESH_OK)
                return NULL;
            if (node->inputs[j] != producer)
                continue;
            if (consumer)
                return NULL;
            consumer = node;
        }
    }
    return consumer;
}

static bool shared_normalizer(const MeshPlan *plan, const Node *consumer, MeshApiStatus *status)
{
    if (consumer->fusion || consumer->ninputs != 2 || consumer->req.attr_count ||
        strcmp(consumer->req.operation_id, "distribution.expectation"))
        return false;
    const MeshNodeId producer_id = consumer->inputs[0];
    const Node *producer = &plan->nodes[producer_id];
    return producer->used && !producer->input && mesh_api_certified_unit_mass(&producer->meta) &&
           !strcmp(producer->req.operation_id, "distribution.normalize") &&
           !mesh_plan_single_consumer(plan, producer_id, status) && *status == MESH_OK;
}

static bool exact_inputs(const MeshPlan *plan, const Node *node, MeshKind kind)
{
    for (size_t i = 0; i < node->ninputs; ++i) {
        const MeshMetadata *meta = &plan->nodes[node->inputs[i]].meta;
        if (meta->kind != kind || meta->info.guarantee != MESH_PRECISION_EXACT)
            return false;
    }
    return node->ninputs != 0;
}

typedef enum {
    FUSION_NONE,
    FUSION_MULTIPLY_SUM,
    FUSION_APPLY_CONTRACT,
    FUSION_CONDITION_SUM,
    FUSION_COMPOSE_COMPARE,
    FUSION_NORMALIZE_EXPECTATION,
    FUSION_PROJECT_TILE,
} FusionKind;

typedef struct {
    const char *id, *producer, *consumer;
    size_t producer_arity, consumer_arity, operand;
} FusionPattern;

static const FusionPattern fusion_patterns[] = {
    [FUSION_MULTIPLY_SUM] = {"F01", "function.multiply", "function.sum", 2, 1, 0},
    [FUSION_APPLY_CONTRACT] = {"F02", "linear.apply", "function.contract", 2, 2, 1},
    [FUSION_CONDITION_SUM] = {"F03", "function.condition", "function.sum", 1, 1, 0},
    [FUSION_COMPOSE_COMPARE] = {"F04", "map.compose", "map.compare", 2, 2, 0},
    [FUSION_NORMALIZE_EXPECTATION] = {"F05", "distribution.normalize", "distribution.expectation", 1, 2, 0},
    [FUSION_PROJECT_TILE] = {"F06", "field.project", "field.materialize_tile", 1, 1, 0},
};

static FusionKind match_fusion(const MeshPlan *plan, const Node *consumer, MeshNodeId *producer_id)
{
    for (size_t i = 1; i < sizeof fusion_patterns / sizeof *fusion_patterns; ++i) {
        const FusionPattern *pattern = &fusion_patterns[i];
        if (consumer->ninputs != pattern->consumer_arity ||
            strcmp(consumer->req.operation_id, pattern->consumer))
            continue;
        const MeshNodeId id = consumer->inputs[pattern->operand];
        const Node *producer = &plan->nodes[id];
        if (producer->used && !producer->input && producer->ninputs == pattern->producer_arity &&
            !strcmp(producer->req.operation_id, pattern->producer)) {
            *producer_id = id;
            return (FusionKind)i;
        }
    }
    return FUSION_NONE;
}

typedef struct {
    MeshRequest request;
    MeshAttr attrs[4];
    MeshNodeId inputs[MESH_API_INPUTS];
    size_t ninputs;
} FusionReplacement;

/* The producer's operands already have inferred metadata. This need not
 * admit a soon-to-be-elided value, such as an oversized CP product. */
static bool form_fusion(const MeshPlan *plan, const Node *producer, const Node *consumer, FusionKind kind,
                        FusionReplacement *replacement)
{
    replacement->ninputs = producer->ninputs;
    memcpy(replacement->inputs, producer->inputs, producer->ninputs * sizeof *replacement->inputs);
    replacement->request = (MeshRequest){0};
    if (kind != FUSION_PROJECT_TILE && consumer->req.attr_count)
        return false;
    if (kind != FUSION_PROJECT_TILE && kind != FUSION_CONDITION_SUM && producer->req.attr_count)
        return false;
    switch (kind) {
    case FUSION_MULTIPLY_SUM: {
        const MeshMetadata *left = &plan->nodes[producer->inputs[0]].meta;
        const MeshMetadata *right = &plan->nodes[producer->inputs[1]].meta;
        const bool enclosed = (left->kind == MESH_KIND_CP || left->kind == MESH_KIND_TT) &&
                              right->kind == left->kind && left->info.domain == MESH_DOMAIN_INTERVAL &&
                              right->info.domain == MESH_DOMAIN_INTERVAL &&
                              left->info.guarantee == MESH_PRECISION_ENCLOSED &&
                              right->info.guarantee == MESH_PRECISION_ENCLOSED;
        if (!enclosed && !exact_inputs(plan, producer, MESH_KIND_CP) &&
            !exact_inputs(plan, producer, MESH_KIND_TT))
            return false;
        replacement->request.operation_id = "function.contract";
        return true;
    }
    case FUSION_APPLY_CONTRACT: {
        const MeshMetadata *matrix = &plan->nodes[producer->inputs[0]].meta;
        const MeshMetadata *vector = &plan->nodes[producer->inputs[1]].meta;
        const MeshMetadata *observer = &plan->nodes[consumer->inputs[0]].meta;
        const bool kronecker = matrix->kind == MESH_KIND_KRONECKER && vector->kind == MESH_KIND_CP;
        const bool mpo = matrix->kind == MESH_KIND_MPO && vector->kind == MESH_KIND_TT;
        const bool exact =
            matrix->info.guarantee == MESH_PRECISION_EXACT && vector->info.guarantee == MESH_PRECISION_EXACT;
        const bool enclosed =
            mpo && observer->kind == MESH_KIND_TT && matrix->info.domain == MESH_DOMAIN_INTERVAL &&
            vector->info.domain == MESH_DOMAIN_INTERVAL && observer->info.domain == MESH_DOMAIN_INTERVAL &&
            matrix->info.guarantee == MESH_PRECISION_ENCLOSED &&
            vector->info.guarantee == MESH_PRECISION_ENCLOSED &&
            observer->info.guarantee == MESH_PRECISION_ENCLOSED;
        if ((!kronecker && !mpo) || (!exact && !enclosed))
            return false;
        replacement->request.operation_id = "linear.contract_applied";
        replacement->inputs[0] = consumer->inputs[0];
        replacement->inputs[1] = producer->inputs[0];
        replacement->inputs[2] = producer->inputs[1];
        replacement->ninputs = 3;
        return true;
    }
    case FUSION_CONDITION_SUM: {
        const MeshMetadata *input = &plan->nodes[producer->inputs[0]].meta;
        const bool enclosed_cp = input->kind == MESH_KIND_CP && input->info.domain == MESH_DOMAIN_INTERVAL &&
                                 input->info.guarantee == MESH_PRECISION_ENCLOSED;
        if (!enclosed_cp && !exact_inputs(plan, producer, MESH_KIND_CP) && input->kind != MESH_KIND_TT)
            return false;
        replacement->request = producer->req;
        replacement->request.operation_id = "function.sum_conditioned";
        return true;
    }
    case FUSION_COMPOSE_COMPARE:
        if (!exact_inputs(plan, producer, MESH_KIND_CONTROL_XOR))
            return false;
        replacement->request.operation_id = "map.compare_composed";
        replacement->inputs[replacement->ninputs++] = consumer->inputs[1];
        return true;
    case FUSION_NORMALIZE_EXPECTATION: {
        const MeshMetadata *weights = &plan->nodes[producer->inputs[0]].meta;
        if (weights->kind != MESH_KIND_CP && weights->kind != MESH_KIND_TT &&
            weights->kind != MESH_KIND_FACTOR_GRAPH)
            return false;
        if (weights->info.guarantee != MESH_PRECISION_EXACT &&
            (weights->info.domain != MESH_DOMAIN_INTERVAL ||
             weights->info.guarantee != MESH_PRECISION_ENCLOSED))
            return false;
        replacement->request = consumer->req;
        replacement->inputs[replacement->ninputs++] = consumer->inputs[1];
        return true;
    }
    case FUSION_PROJECT_TILE: {
        const bool wrapper = exact_inputs(plan, producer, MESH_KIND_FIELD_CP_TT);
        if ((!wrapper && !exact_inputs(plan, producer, MESH_KIND_CP) &&
             !exact_inputs(plan, producer, MESH_KIND_TT) &&
             !exact_inputs(plan, producer, MESH_KIND_SEPARABLE_FIELD)) ||
            producer->req.attr_count != (wrapper ? 2u : 1u) || consumer->req.attr_count != 2)
            return false;
        const MeshAttr *axes = mesh_native_attr(&producer->req, "axes", MESH_ATTR_U64_LIST);
        const MeshAttr *starts = mesh_native_attr(&consumer->req, "starts", MESH_ATTR_U64_LIST);
        const MeshAttr *sizes = mesh_native_attr(&consumer->req, "sizes", MESH_ATTR_U64_LIST);
        const MeshAttr *component = mesh_native_attr(&producer->req, "component", MESH_ATTR_U64);
        if (!axes || !starts || !sizes || (wrapper && !component))
            return false;
        replacement->attrs[0] = *axes;
        replacement->attrs[1] = *starts;
        replacement->attrs[2] = *sizes;
        if (wrapper)
            replacement->attrs[3] = *component;
        replacement->request =
            (MeshRequest){"field.materialize_projected_tile", replacement->attrs, wrapper ? 4u : 3u};
        return true;
    }
    case FUSION_NONE:
        return false;
    }
    return false;
}

MeshApiStatus mesh_plan_try_fusion(MeshPlan *plan, MeshNodeId producer_id, Node *consumer, bool *used_fusion,
                                   FusedRequest **retained)
{
    MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
    if (status != MESH_OK)
        return status;
    MeshNodeId matched;
    const FusionKind kind = match_fusion(plan, consumer, &matched);
    if (kind == FUSION_NONE || matched != producer_id)
        return MESH_OK;
    Node *producer = &plan->nodes[producer_id];
    FusionReplacement replacement;
    if (!form_fusion(plan, producer, consumer, kind, &replacement))
        return MESH_OK;
    MeshRequest copied;
    status = mesh_plan_copy_request(plan->ctx, &replacement.request, &copied);
    if (status != MESH_OK)
        return status;
    if (retained) {
        status = mesh_plan_charge_pass(plan->ctx, sizeof(FusedRequest));
        FusedRequest *entry = status == MESH_OK ? mesh_api_alloc_storage(plan->ctx, sizeof *entry, &status) : NULL;
        if (!entry) {
            mesh_plan_free_request(plan->ctx, &copied);
            return status;
        }
        *entry = (FusedRequest){.next = *retained, .request = copied};
        *retained = entry;
    } else {
        mesh_plan_free_request(plan->ctx, &consumer->req);
    }
    consumer->req = copied;
    consumer->fusion = fusion_patterns[kind].id;
    consumer->ninputs = replacement.ninputs;
    memcpy(consumer->inputs, replacement.inputs, replacement.ninputs * sizeof *replacement.inputs);
    producer->used = false;
    *used_fusion = true;
    return MESH_OK;
}

typedef enum {
    FUSION_SKIPPED_DISABLED = 1,
    FUSION_SKIPPED_IEEE,
    FUSION_SKIPPED_OBSERVED,
    FUSION_SKIPPED_SHARED,
    FUSION_SKIPPED_GUARD,
    FUSION_SKIPPED_RETRY,
    FUSION_SKIPPED_ALTERNATIVE,
} FusionSkipReason;

static const char *const fusion_skip_reasons[] = {
    [FUSION_SKIPPED_DISABLED] = "disabled_by_policy",
    [FUSION_SKIPPED_IEEE] = "ieee_operation_order",
    [FUSION_SKIPPED_OBSERVED] = "intermediate_observed",
    [FUSION_SKIPPED_SHARED] = "intermediate_shared",
    [FUSION_SKIPPED_GUARD] = "input_guard",
    [FUSION_SKIPPED_RETRY] = "unfused_retry",
    [FUSION_SKIPPED_ALTERNATIVE] = "alternative_not_selected",
};

/* Describe the surviving graph with its selected metadata. A skipped
 * alternative may have been rejected, pruned, or scored lower. */
static FusionSkipReason fusion_skip_reason(const MeshPlan *plan, const Node *consumer, MeshNodeId producer_id,
                                           FusionKind kind, MeshApiStatus *status)
{
    if (plan->policy.disable_fusion)
        return FUSION_SKIPPED_DISABLED;
    if (plan->policy.precision == MESH_PRECISION_IEEE64)
        return FUSION_SKIPPED_IEEE;
    const Node *producer = &plan->nodes[producer_id];
    const bool single = mesh_plan_single_consumer(plan, producer_id, status) == consumer;
    const bool shared_mass = kind == FUSION_NORMALIZE_EXPECTATION && !single && !consumer->req.attr_count &&
                             mesh_api_certified_unit_mass(&producer->meta);
    if (!single && !shared_mass)
        return producer->output ? FUSION_SKIPPED_OBSERVED : FUSION_SKIPPED_SHARED;
    FusionReplacement replacement;
    if (!shared_mass && !form_fusion(plan, producer, consumer, kind, &replacement))
        return FUSION_SKIPPED_GUARD;
    return plan->fusion_retry ? FUSION_SKIPPED_RETRY : FUSION_SKIPPED_ALTERNATIVE;
}

const char *mesh_plan_skipped_fusion(const MeshPlan *plan, const Node *node, MeshNodeId *producer,
                                     const char **reason, MeshApiStatus *status)
{
    const FusionKind kind = match_fusion(plan, node, producer);
    if (kind == FUSION_NONE)
        return NULL;
    *reason = fusion_skip_reasons[fusion_skip_reason(plan, node, *producer, kind, status)];
    return fusion_patterns[kind].id;
}

/* A shared normalization stays live for its other consumers. Only the
 * expectation can switch to the certified-unit-mass route. */
const char *mesh_plan_shared_fusion(const MeshPlan *plan, const Node *consumer, MeshApiStatus *status)
{
    return shared_normalizer(plan, consumer, status) ? fusion_patterns[FUSION_NORMALIZE_EXPECTATION].id : NULL;
}
