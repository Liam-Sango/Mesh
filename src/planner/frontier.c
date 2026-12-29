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

/* States borrow requests from the plan or the temporary fusion list and
 * own one reference per operand suffix in their evaluated prefix. The
 * suffix of the node array can carry future rewrites, but owns no paths. */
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

static MeshApiStatus score_prefix(PlanFrontier *frontier, PlanScore *score)
{
    const MeshPlan *plan = frontier->plan;
    const Node *nodes = frontier->current;
    size_t *last = frontier->last, *released = frontier->released;
    for (size_t i = 0; i < plan->count; ++i) {
        const MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
        if (status != MESH_OK)
            return status;
        last[i] = i;
        released[i] = 0;
    }
    for (size_t i = 0; i < plan->count; ++i) {
        const MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
        if (status != MESH_OK)
            return status;
        const Node *node = &nodes[i];
        if (!node->used || node->input)
            continue;
        const MeshApiStatus edges = mesh_plan_v2_charge(plan->ctx, node->ninputs);
        if (edges != MESH_OK)
            return edges;
        for (size_t j = 0; j < node->ninputs; ++j)
            last[node->inputs[j]] = i;
    }
    const MeshApiStatus outputs = mesh_plan_v2_charge(plan->ctx, plan->noutputs);
    if (outputs != MESH_OK)
        return outputs;
    for (size_t i = 0; i < plan->noutputs; ++i)
        last[plan->outputs[i]] = plan->count;

    size_t live = 0;
    *score = (PlanScore){0};
    for (size_t i = 0; i <= frontier->index; ++i) {
        const MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
        if (status != MESH_OK)
            return status;
        const Node *node = &nodes[i];
        if (!node->used || node->input)
            continue;
        size_t peak;
        if (!mesh_api_add_size(live, node->bound.live_bytes, &peak) ||
            !mesh_api_add_size(live, node->meta.retained_bytes, &live) ||
            (!mesh_api_incremental(plan->ctx) &&
             !mesh_api_add_size(score->work, node->bound.work, &score->work)))
            return MESH_BUDGET;
        if (peak > score->peak)
            score->peak = peak;
        if (last[i] < plan->count &&
            !mesh_api_add_size(released[last[i]], node->meta.retained_bytes, &released[last[i]]))
            return MESH_BUDGET;
        live -= released[i];
        if (node->output &&
            !mesh_api_add_size(score->output_bytes, node->meta.info.stored_bytes, &score->output_bytes))
            return MESH_BUDGET;
        const MeshApiStatus edges = mesh_plan_v2_charge(plan->ctx, node->ninputs);
        if (edges != MESH_OK)
            return edges;
        for (size_t j = 0; j < node->ninputs; ++j)
            if (!mesh_api_add_size(score->conversions, node->conversions[j].count, &score->conversions))
                return MESH_BUDGET;
    }
    return MESH_OK;
}

static bool state_better(PlanScore a, const Node *nodes, const PlanState *b, size_t through, bool memory, bool v2)
{
    if (memory && a.peak != b->score.peak)
        return a.peak < b->score.peak;
    if (v2) {
        size_t x = 0, y = 0;
        bool known_x = true, known_y = true;
        for (size_t i = 0; i <= through; ++i) {
            size_t estimate;
            if (known_x && nodes[i].route)
                known_x = mesh_plan_predict(&nodes[i], &estimate) && mesh_api_add_size(x, estimate, &x);
            if (known_y && b->nodes[i].route)
                known_y = mesh_plan_predict(&b->nodes[i], &estimate) && mesh_api_add_size(y, estimate, &y);
        }
        if (known_x != known_y)
            return known_x;
        if (known_x && x != y)
            return x < y;
    }
    if (!v2 && a.work != b->score.work)
        return a.work < b->score.work;
    if (a.peak != b->score.peak)
        return a.peak < b->score.peak;
    if (!v2 && a.output_bytes != b->score.output_bytes)
        return a.output_bytes < b->score.output_bytes;
    if (!v2 && a.conversions != b->score.conversions)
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
static bool same_frontier(const PlanFrontier *frontier, const Node *other, bool v2,
                          MeshApiStatus *status)
{
    for (size_t i = 0; i < frontier->plan->count; ++i) {
        *status = mesh_plan_v2_charge(frontier->plan->ctx, 1);
        if (*status != MESH_OK)
            return false;
        const Node *left = &frontier->current[i], *right = &other[i];
        if (left->used != right->used || left->fusion != right->fusion || left->ninputs != right->ninputs ||
            memcmp(left->inputs, right->inputs, left->ninputs * sizeof(MeshNodeId)) != 0)
            return false;
        /* Require matching route semantics before comparing visible metadata. */
        if (v2 && i <= frontier->index &&
            (left->route != right->route ||
             (left->route && mesh_plan_compare_implementations(left, right) != 0)))
            return false;
        if (v2 && i <= frontier->index && left->route) {
            if (left->work_overflow != right->work_overflow)
                return false;
            for (size_t j = 0; j < left->ninputs; ++j) {
                *status = mesh_api_charge(frontier->plan->ctx, 1);
                if (*status != MESH_OK)
                    return false;
                const Conversion *a = &left->conversions[j], *b = &right->conversions[j];
                if (a->count != b->count || a->work_overflow != b->work_overflow ||
                    a->bound.work != b->bound.work ||
                    a->bound.live_bytes != b->bound.live_bytes ||
                    (a->count && !mesh_api_same_metadata(&a->meta, &b->meta)))
                    return false;
            }
        }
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
    const bool v2 = mesh_api_v2(plan->ctx);
    MeshApiStatus status;
    if (!v2) {
        size_t work, checks;
        if (!mesh_api_mul_size(frontier->count + 1, 2, &checks) ||
            !mesh_api_mul_size(frontier->node_bytes, checks, &work))
            return MESH_BUDGET;
        status = mesh_api_charge(plan->ctx, work);
        if (status != MESH_OK)
            return status;
    }

    Node *node = &frontier->current[frontier->index];
    const Node original = *node;
    *node = *option;
    PlanScore score;
    status = score_prefix(frontier, &score);
    if (status != MESH_OK)
        goto restore;
    const bool memory = plan->policy.prefer_memory;
    size_t worst = 0, slot = frontier->count;
    for (size_t i = 0; i < frontier->count; ++i) {
        const PlanState *previous = &frontier->next[i];
        if (same_frontier(frontier, previous->nodes, v2, &status) &&
            (!v2 || (score.work == previous->score.work && score.peak == previous->score.peak &&
                     score.output_bytes == previous->score.output_bytes))) {
            slot = i;
            break;
        }
        if (status != MESH_OK)
            goto restore;
        const PlanState *lower = &frontier->next[worst];
        if (state_better(lower->score, lower->nodes, previous, frontier->index, memory, v2))
            worst = i;
    }
    if (slot == frontier->width) {
        plan->search_truncated = true;
        slot = worst;
    }
    PlanState *selected = &frontier->next[slot];
    if (slot == frontier->count ||
        state_better(score, frontier->current, selected, frontier->index, memory, v2)) {
        status = mesh_plan_v2_charge(plan->ctx, mesh_api_byte_work(frontier->node_bytes) +
                                                 (frontier->index + 1) * 2);
        if (status != MESH_OK)
            goto restore;
        release_state_paths(plan->ctx, selected);
        selected->score = score;
        memcpy(selected->nodes, frontier->current, frontier->node_bytes);
        selected->owned_prefix = frontier->index + 1;
        for (size_t i = 0; i < selected->owned_prefix; ++i)
            mesh_plan_retain_paths(&selected->nodes[i]);
        if (slot == frontier->count)
            ++frontier->count;
    }
restore:
    *node = original;
    return status;
}

/* The banks and liveness arrays are freed before execution. Budget the run
 * against the remaining resident allocations while those arrays still exist. */
static MeshApiStatus select_winner(MeshPlan *plan, const PlanState *current, size_t count,
                                   size_t scratch_bytes, const PlanState **winner)
{
    MeshContext *ctx = plan->ctx;
    MeshApiStatus status;
    const bool v2 = mesh_api_v2(ctx);
    if (v2) {
        mesh_api_work_phase(ctx, UINT32_MAX, "plan_selection");
        size_t visits;
        if (!mesh_api_add_size(plan->count, plan->noutputs, &visits) ||
            !mesh_api_mul_size(visits, count, &visits))
            return MESH_BUDGET;
        status = mesh_api_charge(ctx, visits);
        if (status != MESH_OK)
            return status;
    }
    const MeshAccounting usage = mesh_context_usage(ctx);
    const bool incremental = mesh_api_incremental(ctx);
    const size_t remaining_work = v2 ? mesh_api_work_available(ctx)
                                     : ctx->config.budget.work_units - usage.charged_work;
    const size_t resident = usage.live_bytes - scratch_bytes;
    const size_t remaining_live = ctx->config.budget.live_bytes - resident;
    const PlanState *best = NULL;
    MeshResourceKind refused = MESH_RESOURCE_ARITHMETIC_RANGE;
    size_t requested = 0, available = 0;
    for (size_t i = 0; i < count; ++i) {
        const PlanScore score = current[i].score;
        MeshApiBound overhead;
        size_t work, live;
        if (!mesh_plan_overhead(plan, current[i].nodes, &overhead) ||
            !mesh_api_add_size(overhead.live_bytes, score.peak, &live) ||
            !mesh_api_add_size(overhead.work, score.work, &work))
            continue;
        /* Compilation still visits each output and recomputes overhead
         * after selection. Leave capacity for those events and the run. */
        if (v2) {
            size_t pending;
            if (!mesh_api_add_size(plan->count, plan->noutputs, &pending) ||
                !mesh_api_add_size(pending, plan->noutputs, &pending) ||
                !mesh_api_add_size(pending, plan->count, &pending) ||
                !mesh_api_add_size(pending, incremental ? 1 : work, &work))
                continue;
        }
        if (live > remaining_live || work > remaining_work) {
            const bool memory = live > remaining_live;
            refused = memory ? MESH_RESOURCE_LIVE_MEMORY : MESH_RESOURCE_WORK;
            requested = memory ? live : work;
            available = memory ? remaining_live : remaining_work;
            continue;
        }
        if (!best || state_better(score, current[i].nodes, best, plan->count - 1, plan->policy.prefer_memory, v2))
            best = &current[i];
    }
    if (!best) {
        if (v2) {
            if (plan->search_truncated)
                mesh_api_resource_failure(ctx, MESH_RESOURCE_SEARCH, 1, 0);
            else
                mesh_api_resource_failure(ctx, refused, requested, available);
        }
        return plan->search_truncated && v2
                   ? mesh_api_fail(ctx, MESH_NO_ROUTE, UINT32_MAX, NULL, NULL, "search_limit")
                   : MESH_BUDGET;
    }
    *winner = best;
    return MESH_OK;
}

/* Transfer the selected prefix node by node. Each installed node owns its
 * request and paths immediately so normal plan teardown handles partial adoption. */
static MeshApiStatus adopt_winner(MeshPlan *plan, const PlanState *best)
{
    MeshContext *ctx = plan->ctx;
    const bool incremental = mesh_api_incremental(ctx);
    MeshApiStatus status;
    plan->work = best->score.work;
    plan->peak = best->score.peak;
    for (size_t i = 0; i < plan->count; ++i) {
        const Node *selected = &best->nodes[i];
        status = mesh_plan_v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (incremental && selected->used && !selected->input)
            (void)mesh_plan_sum_node_work(plan, selected);
        /* Candidates borrow request storage while competing. Preserve the original owner or copy the
         * chosen rewrite before releasing the temporary fusion list. */
        MeshRequest owned = plan->nodes[i].req;
        if (selected->fusion) {
            status = mesh_plan_copy_request(ctx, &selected->req, &owned);
            if (status != MESH_OK)
                return status;
            mesh_plan_free_request(ctx, &plan->nodes[i].req);
        }
        plan->nodes[i] = *selected;
        plan->nodes[i].req = owned;
        mesh_plan_retain_paths(&plan->nodes[i]);
    }
    return MESH_OK;
}

/* Grow the next bank by one graph node. Route rejections can be superseded
 * by another candidate, while graph rewrite and allocation failures abort. */
static MeshApiStatus expand_frontier(PlanFrontier *frontier, PlanState *current, size_t count,
                                     const MeshValue *const *inputs, bool fuse, bool *used_fusion,
                                     FusedRequest **retained)
{
    MeshPlan *plan = frontier->plan;
    MeshContext *ctx = plan->ctx;
    MeshApiStatus status;
    const char *reason = "unsupported";
    MeshApiStatus rejection = MESH_NO_ROUTE;
    for (size_t j = 0; j < count; ++j) {
        status = mesh_plan_v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        frontier->current = current[j].nodes;
        Node *node = &frontier->current[frontier->index];
        if (node->used && node->input)
            node->meta = inputs[node->slot]->meta;
        if (fuse && node->used && !node->input) {
            MeshPlan variant = *plan;
            variant.nodes = frontier->current;
            status = MESH_OK;
            Node *consumer = mesh_plan_single_consumer(&variant, (MeshNodeId)frontier->index, &status);
            if (status != MESH_OK)
                return status;
            if (consumer) {
                const Node original = *consumer;
                status = mesh_plan_try_fusion(&variant, (MeshNodeId)frontier->index, consumer,
                                              used_fusion, retained);
                if (status != MESH_OK)
                    return status;
                if (!node->used) {
                    /* The frontier owns a copy of the fused graph state.
                     * Restore the source state before probing the producer. */
                    status = consider_state(frontier, node);
                    *consumer = original;
                    node->used = true;
                    if (status != MESH_OK)
                        return status;
                }
            }
        }
        if (!node->used || node->input) {
            status = consider_state(frontier, node);
            if (status != MESH_OK)
                return status;
            continue;
        }
        MeshPolicy policy = plan->policy;
        if (!node->output)
            policy.result_format = NULL;
        const char *why;
        if (fuse) {
            MeshPlan variant = *plan;
            variant.nodes = frontier->current;
            status = MESH_OK;
            const char *pattern = mesh_plan_shared_fusion(&variant, node, &status);
            if (status != MESH_OK)
                return status;
            if (pattern) {
                const Node original = *node;
                node->req.operation_id = MESH_UNIT_MASS_EXPECTATION;
                node->fusion = pattern;
                *used_fusion = true;
                status = mesh_plan_select_route(plan, node, frontier->current, &policy, NULL,
                                                &why, consider_state, frontier);
                *node = original;
                if (status == MESH_NOMEM || (mesh_api_v2(ctx) && status == MESH_INTERNAL))
                    return status;
            }
        }
        status = mesh_plan_select_route(plan, node, frontier->current, &policy, NULL, &why,
                                        consider_state, frontier);
        if (status == MESH_NOMEM || (mesh_api_v2(ctx) && status == MESH_INTERNAL))
            return status;
        if (status != MESH_OK && (j == 0 || status != MESH_NO_ROUTE || !strcmp(why, "search_limit"))) {
            rejection = status;
            reason = why;
        }
    }
    if (!frontier->count) {
        if (mesh_api_v2(ctx) && plan->search_truncated &&
            (rejection == MESH_NO_ROUTE || rejection == MESH_GUARANTEE)) {
            mesh_api_resource_failure(ctx, MESH_RESOURCE_SEARCH, 1, 0);
            rejection = MESH_NO_ROUTE;
            reason = "search_limit";
        }
        return mesh_api_fail(ctx, rejection, (MeshNodeId)frontier->index,
                             plan->nodes[frontier->index].req.operation_id, NULL, reason);
    }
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
    Node *nodes = mesh_api_alloc_storage(ctx, all_nodes, &status);
    PlanState *states = nodes ? mesh_api_alloc_storage(ctx, all_states, &status) : NULL;
    size_t *aux = states ? mesh_api_alloc_storage(ctx, aux_bytes, &status) : NULL;
    FusedRequest *retained = NULL;
    if (!aux)
        goto done;
    status = mesh_plan_charge_pass(ctx, all_states);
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
    status = mesh_plan_v2_charge(ctx, mesh_api_byte_work(node_bytes));
    if (status != MESH_OK)
        goto done;
    memcpy(current[0].nodes, plan->nodes, node_bytes);
    size_t count = 1;
    for (size_t i = 0; i < plan->count; ++i) {
        status = mesh_plan_v2_charge(ctx, 1);
        if (status != MESH_OK)
            goto done;
        frontier.index = i;
        frontier.count = 0;
        status = expand_frontier(&frontier, current, count, inputs, fuse, used_fusion, &retained);
        if (status != MESH_OK)
            goto done;
        /* Retire the old bank only after every next state has retained
         * its paths. The next expansion can reuse the emptied bank. */
        for (size_t j = 0; j < count; ++j)
            release_state_paths(ctx, &current[j]);
        PlanState *previous = current;
        current = frontier.next;
        frontier.next = previous;
        count = frontier.count;
    }

    const PlanState *best = NULL;
    status = select_winner(plan, current, count, all_nodes + all_states + aux_bytes, &best);
    if (status == MESH_OK)
        status = adopt_winner(plan, best);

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
