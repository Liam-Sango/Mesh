/* Keep bounded current and next sets of partial plans. Compare states at the same live boundary
 * before dropping dominated alternatives. */
#include "planner/steps.h"
#include "registry/extension.h"
#include <string.h>

typedef struct {
    size_t work, peak, output_bytes, conversions;
} PlanScore;

typedef struct {
    Node *nodes;
    size_t owned_prefix;
    PlanScore score;
} PlanState;

/* States borrow requests but own a reference to each conversion suffix
 * in their evaluated prefix. Unused slots never contain initialized nodes. */
static void release_state_paths(MeshContext *ctx, PlanState *state)
{
    for (size_t i = 0; i < state->owned_prefix; ++i)
        mesh_plan_release_paths(ctx, &state->nodes[i]);
    state->owned_prefix = 0;
}

typedef struct {
    MeshPlan *plan;
    PlanState *next;
    Node *current;
    size_t *last, *released;
    size_t width, count, index, node_bytes;
} PlanFrontier;

static bool score_prefix(PlanFrontier *frontier, PlanScore *score)
{
    const MeshPlan *plan = frontier->plan;
    const Node *nodes = frontier->current;
    size_t *last = frontier->last, *released = frontier->released;
    for (size_t i = 0; i < plan->count; ++i) {
        last[i] = i;
        released[i] = 0;
    }
    for (size_t i = 0; i < plan->count; ++i) {
        const Node *node = &nodes[i];
        if (!node->used || node->input)
            continue;
        for (size_t j = 0; j < node->ninputs; ++j)
            last[node->inputs[j]] = i;
    }
    for (size_t i = 0; i < plan->noutputs; ++i)
        last[plan->outputs[i]] = plan->count;

    size_t live = 0;
    *score = (PlanScore){0};
    for (size_t i = 0; i <= frontier->index; ++i) {
        const Node *node = &nodes[i];
        if (!node->used || node->input)
            continue;
        size_t peak;
        if (!mesh_api_add_size(live, node->bound.live_bytes, &peak) ||
            !mesh_api_add_size(live, node->meta.retained_bytes, &live) ||
            !mesh_api_add_size(score->work, node->bound.work, &score->work))
            return false;
        if (peak > score->peak)
            score->peak = peak;
        if (last[i] < plan->count &&
            !mesh_api_add_size(released[last[i]], node->meta.retained_bytes, &released[last[i]]))
            return false;
        live -= released[i];
        if (node->output &&
            !mesh_api_add_size(score->output_bytes, node->meta.info.stored_bytes, &score->output_bytes))
            return false;
        for (size_t j = 0; j < node->ninputs; ++j)
            if (!mesh_api_add_size(score->conversions, node->conversions[j].count, &score->conversions))
                return false;
    }
    return true;
}

static bool state_better(PlanScore a, const Node *nodes, const PlanState *b, size_t through, bool memory)
{
    if (memory && a.peak != b->score.peak)
        return a.peak < b->score.peak;
    if (a.work != b->score.work)
        return a.work < b->score.work;
    if (a.peak != b->score.peak)
        return a.peak < b->score.peak;
    if (a.output_bytes != b->score.output_bytes)
        return a.output_bytes < b->score.output_bytes;
    if (a.conversions != b->score.conversions)
        return a.conversions < b->score.conversions;
    for (size_t i = 0; i <= through; ++i) {
        const MeshBuiltinRoute *left = nodes[i].route, *right = b->nodes[i].route;
        if (!left || !right) {
            if (left != right)
                return left == NULL;
            continue;
        }
        const int comparison = mesh_plan_compare_implementations(&nodes[i], &b->nodes[i]);
        if (comparison)
            return comparison < 0;
    }
    return false;
}

/* Only merge alternatives whose live values present the same metadata to future consumers. Dead
 * intermediates cannot affect later route selection. */
static bool same_frontier(const PlanFrontier *frontier, const Node *other)
{
    for (size_t i = 0; i < frontier->plan->count; ++i) {
        const Node *left = &frontier->current[i], *right = &other[i];
        if (left->used != right->used || left->fusion != right->fusion || left->ninputs != right->ninputs ||
            memcmp(left->inputs, right->inputs, left->ninputs * sizeof(MeshNodeId)) != 0)
            return false;
        if (i <= frontier->index && left->used && frontier->last[i] > frontier->index &&
            !mesh_api_same_metadata(&left->meta, &right->meta))
            return false;
    }
    return true;
}

static MeshApiStatus consider_state(void *search, const Node *option)
{
    PlanFrontier *frontier = search;
    MeshPlan *plan = frontier->plan;
    size_t work, checks;
    if (!mesh_api_mul_size(frontier->count + 1, 2, &checks) ||
        !mesh_api_mul_size(frontier->node_bytes, checks, &work))
        return MESH_BUDGET;
    const MeshApiStatus status = mesh_api_charge(plan->ctx, work);
    if (status != MESH_OK)
        return status;

    Node *node = &frontier->current[frontier->index];
    const Node original = *node;
    *node = *option;
    PlanScore score;
    if (!score_prefix(frontier, &score)) {
        *node = original;
        return MESH_BUDGET;
    }
    const bool memory = plan->policy.prefer_memory;
    size_t worst = 0, slot = frontier->count;
    for (size_t i = 0; i < frontier->count; ++i) {
        const PlanState *previous = &frontier->next[i];
        if (same_frontier(frontier, previous->nodes)) {
            slot = i;
            break;
        }
        const PlanState *lower = &frontier->next[worst];
        if (state_better(lower->score, lower->nodes, previous, frontier->index, memory))
            worst = i;
    }
    if (slot == frontier->width)
        slot = worst;
    PlanState *selected = &frontier->next[slot];
    if (slot == frontier->count ||
        state_better(score, frontier->current, selected, frontier->index, memory)) {
        release_state_paths(plan->ctx, selected);
        selected->score = score;
        memcpy(selected->nodes, frontier->current, frontier->node_bytes);
        selected->owned_prefix = frontier->index + 1;
        for (size_t i = 0; i < selected->owned_prefix; ++i)
            mesh_plan_retain_paths(&selected->nodes[i]);
        if (slot == frontier->count)
            ++frontier->count;
    }
    *node = original;
    return MESH_OK;
}

MeshApiStatus mesh_plan_compile_frontier(MeshPlan *plan, const MeshValue *const *inputs, size_t width,
                                         bool fuse, bool *used_fusion)
{
    MeshContext *ctx = plan->ctx;
    size_t slots, node_bytes, all_nodes, all_states, aux_bytes, initialized = 0;
    if (!mesh_api_mul_size(width, 2, &slots) || !mesh_api_mul_size(plan->count, sizeof(Node), &node_bytes) ||
        !mesh_api_mul_size(slots, node_bytes, &all_nodes) ||
        !mesh_api_mul_size(slots, sizeof(PlanState), &all_states) ||
        !mesh_api_mul_size(plan->count, 2 * sizeof(size_t), &aux_bytes))
        return MESH_BUDGET;
    MeshApiStatus status = MESH_OK;
    Node *nodes = mesh_plan_alloc(ctx, all_nodes, &status);
    PlanState *states = nodes ? mesh_plan_alloc(ctx, all_states, &status) : NULL;
    size_t *aux = states ? mesh_plan_alloc(ctx, aux_bytes, &status) : NULL;
    FusedRequest *retained = NULL;
    if (!aux)
        goto done;
    status = mesh_api_charge(ctx, all_states);
    if (status != MESH_OK)
        goto done;
    for (size_t i = 0; i < slots; ++i)
        states[i] = (PlanState){.nodes = nodes + i * plan->count};
    initialized = slots;
    PlanState *current = states;
    PlanFrontier frontier = {.plan = plan,
                             .next = states + width,
                             .width = width,
                             .last = aux,
                             .released = aux + plan->count,
                             .node_bytes = node_bytes};
    memcpy(current[0].nodes, plan->nodes, node_bytes);
    size_t count = 1;
    for (size_t i = 0; i < plan->count; ++i) {
        frontier.index = i;
        frontier.count = 0;
        const char *reason = "unsupported";
        MeshApiStatus rejection = MESH_NO_ROUTE;
        for (size_t j = 0; j < count; ++j) {
            frontier.current = current[j].nodes;
            Node *node = &frontier.current[i];
            if (node->used && node->input)
                node->meta = inputs[node->slot]->meta;
            if (fuse && node->used && !node->input) {
                MeshPlan variant = *plan;
                variant.nodes = frontier.current;
                Node *consumer = mesh_plan_single_consumer(&variant, (MeshNodeId)i);
                if (consumer) {
                    const Node original = *consumer;
                    status = mesh_plan_try_fusion(&variant, (MeshNodeId)i, consumer, used_fusion, &retained);
                    if (status != MESH_OK)
                        goto done;
                    if (!node->used) {
                        /* The frontier owns a copy of the fused graph state.
                         * Restore the source state before probing the producer. */
                        status = consider_state(&frontier, node);
                        *consumer = original;
                        node->used = true;
                        if (status != MESH_OK)
                            goto done;
                    }
                }
            }
            if (!node->used || node->input) {
                status = consider_state(&frontier, node);
                if (status != MESH_OK)
                    goto done;
                continue;
            }
            MeshPolicy policy = plan->policy;
            if (!node->output)
                policy.result_format = NULL;
            const char *why;
            if (fuse) {
                MeshPlan variant = *plan;
                variant.nodes = frontier.current;
                const char *pattern = mesh_plan_shared_fusion(&variant, node);
                if (pattern) {
                    const Node original = *node;
                    node->req.operation_id = MESH_UNIT_MASS_EXPECTATION;
                    node->fusion = pattern;
                    *used_fusion = true;
                    status = mesh_plan_select_route(plan, node, frontier.current, &policy, NULL,
                                                    &why, consider_state, &frontier);
                    *node = original;
                    if (status == MESH_NOMEM)
                        goto done;
                }
            }
            status = mesh_plan_select_route(plan, node, frontier.current, &policy, NULL, &why,
                                            consider_state, &frontier);
            if (status == MESH_NOMEM)
                goto done;
            if (status != MESH_OK && (j == 0 || status != MESH_NO_ROUTE || !strcmp(why, "search_limit"))) {
                rejection = status;
                reason = why;
            }
        }
        if (!frontier.count) {
            status =
                mesh_api_fail(ctx, rejection, (MeshNodeId)i, plan->nodes[i].req.operation_id, NULL, reason);
            goto done;
        }
        for (size_t j = 0; j < count; ++j)
            release_state_paths(ctx, &current[j]);
        PlanState *previous = current;
        current = frontier.next;
        frontier.next = previous;
        count = frontier.count;
    }

    const MeshAccounting usage = mesh_context_usage(ctx);
    const size_t remaining_work = ctx->config.budget.work_units - usage.charged_work;
    const size_t resident = usage.live_bytes - all_nodes - all_states - aux_bytes;
    const size_t remaining_live = ctx->config.budget.live_bytes - resident;
    const PlanState *best = NULL;
    for (size_t i = 0; i < count; ++i) {
        const PlanScore score = current[i].score;
        MeshApiBound overhead;
        if (!mesh_plan_overhead(plan, current[i].nodes, &overhead) || overhead.work > remaining_work ||
            score.work > remaining_work - overhead.work || overhead.live_bytes > remaining_live ||
            score.peak > remaining_live - overhead.live_bytes)
            continue;
        if (!best || state_better(score, current[i].nodes, best, plan->count - 1, plan->policy.prefer_memory))
            best = &current[i];
    }
    if (!best) {
        status = MESH_BUDGET;
        goto done;
    }
    plan->work = best->score.work;
    plan->peak = best->score.peak;
    for (size_t i = 0; i < plan->count; ++i) {
        const Node *selected = &best->nodes[i];
        /* Candidates borrow request storage while competing. Preserve the original owner or copy the
         * chosen rewrite before releasing the temporary fusion list. */
        MeshRequest owned = plan->nodes[i].req;
        if (selected->fusion) {
            status = mesh_plan_copy_request(ctx, &selected->req, &owned);
            if (status != MESH_OK)
                goto done;
            mesh_plan_free_request(ctx, &plan->nodes[i].req);
        }
        plan->nodes[i] = *selected;
        plan->nodes[i].req = owned;
        mesh_plan_retain_paths(&plan->nodes[i]);
    }
    status = MESH_OK;

done:
    for (size_t i = 0; i < initialized; ++i)
        release_state_paths(ctx, &states[i]);
    while (retained) {
        FusedRequest *entry = retained;
        retained = entry->next;
        mesh_plan_free_request(ctx, &entry->request);
        mesh_api_free(ctx, entry, sizeof *entry);
    }
    mesh_api_free(ctx, aux, aux_bytes);
    mesh_api_free(ctx, states, all_states);
    mesh_api_free(ctx, nodes, all_nodes);
    return status;
}
