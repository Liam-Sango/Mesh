/* Compile the live graph under a single candidate allowance. Retry without fusion only with the
 * remaining allowance. */
#include "planner/steps.h"
#include "registry/extension.h"
#include <math.h>
#include <string.h>

static bool policy_valid(const MeshPolicy *p)
{
    return (int)p->precision >= (int)MESH_PRECISION_EXACT && p->precision <= MESH_PRECISION_IEEE64 &&
           (!p->use_abs_tolerance || (isfinite(p->abs_tolerance) && p->abs_tolerance >= 0)) &&
           (!p->use_rel_tolerance || (isfinite(p->rel_tolerance) && p->rel_tolerance >= 0));
}

static MeshApiStatus mark_live(MeshPlan *plan)
{
    for (size_t i = 0; i < plan->count; ++i) {
        const MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
        if (status != MESH_OK)
            return status;
        plan->nodes[i].used = false;
        plan->nodes[i].output = false;
    }
    for (size_t i = 0; i < plan->noutputs; ++i) {
        const MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
        if (status != MESH_OK)
            return status;
        Node *root = &plan->nodes[plan->outputs[i]];
        root->used = true;
        root->output = true;
    }
    for (size_t i = plan->count; i-- > 0;) {
        MeshApiStatus status = mesh_plan_v2_charge(plan->ctx, 1);
        if (status != MESH_OK)
            return status;
        const Node *node = &plan->nodes[i];
        if (!node->used || node->input)
            continue;
        status = mesh_plan_v2_charge(plan->ctx, node->ninputs);
        if (status != MESH_OK)
            return status;
        for (size_t j = 0; j < node->ninputs; ++j)
            plan->nodes[node->inputs[j]].used = true;
    }
    return MESH_OK;
}

static void free_plan(MeshPlan *plan)
{
    MeshContext *ctx = plan->ctx;
    mesh_plan_free_nodes(ctx, plan->nodes, plan->count);
    mesh_api_free(ctx, plan->outputs, plan->noutputs * sizeof *plan->outputs);
    if (plan->signatures) {
        for (size_t i = 0; i < plan->slots; ++i) {
            if (mesh_source_bound_kind(plan->signatures[i].metadata.kind))
                mesh_value_release(plan->signatures[i].source);
            else
                mesh_api_free(ctx, plan->signatures[i].axes, plan->signatures[i].bytes);
        }
        mesh_api_free(ctx, plan->signatures, plan->slots * sizeof *plan->signatures);
    }
    mesh_plan_free_string(ctx, plan->policy.result_format);
    mesh_api_free(ctx, plan, sizeof *plan);
}

static MeshApiStatus compile_single_state(MeshPlan *plan, const MeshValue *const *inputs, const char *pin,
                                          bool fuse, bool *used_fusion)
{
    MeshContext *ctx = plan->ctx;
    size_t live = 0;
    /* An output can alias an input declared after the operation. Account
     * for its tolerance checks before reserving a complete direct route. */
    for (size_t i = 0; i < plan->count; ++i) {
        MeshApiStatus visit = mesh_plan_v2_charge(ctx, 1);
        if (visit != MESH_OK)
            return visit;
        Node *node = &plan->nodes[i];
        if (node->used && node->input)
            node->meta = inputs[node->slot]->meta;
    }
    for (size_t i = 0; i < plan->count; ++i) {
        MeshApiStatus visit = mesh_plan_v2_charge(ctx, 1);
        if (visit != MESH_OK)
            return visit;
        Node *node = &plan->nodes[i];
        if (!node->used || node->input)
            continue;
        Node *consumer = fuse ? mesh_plan_single_consumer(plan, (MeshNodeId)i, &visit) : NULL;
        if (visit != MESH_OK)
            return visit;
        if (consumer) {
            const MeshApiStatus status =
                mesh_plan_try_fusion(plan, (MeshNodeId)i, consumer, used_fusion, NULL);
            if (status != MESH_OK)
                return status;
            if (!node->used)
                continue;
        }
        MeshPolicy policy = plan->policy;
        if (!node->output)
            policy.result_format = NULL;
        const char *why;
        const MeshApiStatus status =
            mesh_plan_select_route(plan, node, plan->nodes, &policy, pin, &why, NULL, NULL);
        if (status != MESH_OK)
            return mesh_api_fail(ctx, status, (MeshNodeId)i, node->req.operation_id, NULL, why);
        size_t peak;
        if (!mesh_api_add_size(live, node->bound.live_bytes, &peak) ||
            !mesh_api_add_size(live, node->meta.retained_bytes, &live) ||
            !mesh_plan_sum_node_work(plan, node))
            return MESH_BUDGET;
        if (peak > plan->peak)
            plan->peak = peak;
        for (size_t j = 0; j <= i; ++j) {
            visit = mesh_plan_v2_charge(ctx, 1);
            if (visit != MESH_OK)
                return visit;
            const Node *value = &plan->nodes[j];
            if (!value->used || value->input || value->output)
                continue;
            size_t last = j;
            for (size_t k = j + 1; k < plan->count; ++k) {
                visit = mesh_plan_v2_charge(ctx, 1);
                if (visit != MESH_OK)
                    return visit;
                const Node *later_node = &plan->nodes[k];
                if (!later_node->used)
                    continue;
                visit = mesh_plan_v2_charge(ctx, later_node->ninputs);
                if (visit != MESH_OK)
                    return visit;
                for (size_t h = 0; h < later_node->ninputs; ++h)
                    if (later_node->inputs[h] == j)
                        last = k;
            }
            if (last == i)
                live -= value->meta.retained_bytes;
        }
    }
    return MESH_OK;
}

static MeshApiStatus compile_variant(MeshContext *c, const MeshGraph *g, const MeshValue *const *inputs,
                                     size_t n, const MeshPolicy *policy, const char *pin, bool allow_fusion,
                                     bool *used_fusion, size_t *visits, MeshPlan **out)
{
    if (!c || !g || g->ctx != c || !out || n != g->slots || (n && !inputs) || !g->noutputs)
        return MESH_INVALID;
    MeshApiStatus s;
    size_t planning_work, root_work, node_bytes;
    if (!mesh_api_mul_size(g->count, sizeof(Node), &node_bytes))
        return MESH_BUDGET;
    if (mesh_api_v2(c)) {
        mesh_api_work_phase(c, UINT32_MAX, "compile");
        s = mesh_api_charge(c, 1);
    } else {
        if (!mesh_api_mul_size(g->count, g->count, &root_work) ||
            !mesh_api_mul_size(root_work, g->noutputs, &root_work) ||
            !mesh_api_mul_size(g->count, g->count, &planning_work) ||
            !mesh_api_mul_size(planning_work, g->count, &planning_work) ||
            !mesh_api_mul_size(planning_work, 4, &planning_work) ||
            !mesh_api_add_size(planning_work, g->count, &planning_work) ||
            !mesh_api_add_size(planning_work, root_work, &planning_work) ||
            !mesh_api_add_size(planning_work, n, &planning_work) ||
            !mesh_api_add_size(planning_work, node_bytes, &planning_work))
            return MESH_BUDGET;
        s = mesh_api_charge(c, planning_work);
    }
    if (s != MESH_OK)
        return s;
    MeshPolicy pol = policy ? *policy : mesh_policy_default();
    if (!policy_valid(&pol))
        return MESH_INVALID;
    for (size_t i = 0; i < n; i++) {
        s = mesh_plan_v2_charge(c, 1);
        if (s != MESH_OK)
            return s;
        if (!inputs[i] || inputs[i]->context != c)
            return MESH_INVALID;
    }
    MeshPlan *p = mesh_api_alloc_storage(c, sizeof *p, &s);
    if (!p)
        return s;
    *p = (MeshPlan){.ctx = c,
                    .generation = c->generation,
                    .count = g->count,
                    .slots = n,
                    .noutputs = g->noutputs,
                    .policy = pol};
    p->policy.result_format = NULL;
    s = MESH_OK;
    if (pol.result_format && !(p->policy.result_format = mesh_plan_copy_string(c, pol.result_format, &s)))
        goto fail;
    s = mesh_plan_v2_charge(c, mesh_api_byte_work(node_bytes));
    if (s != MESH_OK)
        goto fail;
    p->nodes = mesh_api_alloc_storage(c, node_bytes, &s);
    if (!p->nodes)
        goto fail;
    for (size_t i = 0; i < p->count; ++i)
        p->nodes[i] = (Node){0};
    p->outputs = mesh_api_alloc_storage(c, p->noutputs * sizeof *p->outputs, &s);
    if (!p->outputs)
        goto fail;
    s = mesh_plan_v2_charge(c, mesh_api_byte_work(p->noutputs * sizeof *p->outputs));
    if (s != MESH_OK)
        goto fail;
    memcpy(p->outputs, g->outputs, p->noutputs * sizeof *p->outputs);
    s = mesh_plan_copy_signatures(p, inputs);
    if (s != MESH_OK)
        goto fail;
    for (size_t i = 0; i < p->count; i++) {
        s = mesh_plan_v2_charge(c, 1 + mesh_api_byte_work(sizeof p->nodes[i].inputs));
        if (s != MESH_OK)
            goto fail;
        const GraphNode *src = &g->nodes[i];
        Node *dst = &p->nodes[i];
        dst->input = src->input;
        dst->slot = src->slot;
        dst->ninputs = src->ninputs;
        memcpy(dst->inputs, src->inputs, sizeof dst->inputs);
        if (!src->input) {
            s = mesh_plan_copy_request(c, &src->req, &dst->req);
            if (s != MESH_OK)
                goto fail;
        }
    }
    s = mark_live(p);
    if (s != MESH_OK)
        goto fail;
    p->candidates = *visits;
    const bool use_fusion =
        allow_fusion && !pin && !pol.disable_fusion && pol.precision != MESH_PRECISION_IEEE64;
    size_t operations = 0;
    for (size_t i = 0; i < p->count; ++i) {
        s = mesh_plan_v2_charge(c, 1);
        if (s != MESH_OK)
            goto fail;
        const Node *node = &p->nodes[i];
        if (!node->used || node->input)
            continue;
        ++operations;
        /* Keep first-order expression plans reusable across different Hessian bounds. */
        if (node->ninputs == 3 && !strcmp(node->req.operation_id, "calculus.hvp")) {
            const Node *source = &p->nodes[node->inputs[0]];
            if (source->input && source->slot < p->slots)
                p->signatures[source->slot].metadata.factor_table_bits_upper =
                    inputs[source->slot]->meta.factor_table_bits_upper;
        }
    }
    size_t width = c->config.budget.max_plan_states;
    if (width > c->config.budget.max_plan_candidates)
        width = c->config.budget.max_plan_candidates;
    if (!pin && (operations > 1 || (mesh_api_v2(c) && operations)) && width)
        s = mesh_plan_compile_frontier(p, inputs, width, use_fusion, used_fusion);
    else
        s = compile_single_state(p, inputs, pin, use_fusion, used_fusion);
    *visits = p->candidates;
    if (s != MESH_OK)
        goto fail;
    p->fusion_retry = !allow_fusion;
    for (size_t i = 0; i < p->noutputs; i++) {
        s = mesh_plan_v2_charge(c, 1);
        if (s != MESH_OK)
            goto fail;
        const MeshMetadata *m = &p->nodes[p->outputs[i]].meta;
        if (!precision_ok(p->policy.precision, m->info.guarantee)) {
            s = MESH_GUARANTEE;
            goto fail;
        }
        if (p->policy.result_format && strcmp(p->policy.result_format, m->info.format_id)) {
            s = MESH_NO_ROUTE;
            goto fail;
        }
    }
    MeshApiBound overhead;
    size_t overhead_visits;
    if (!mesh_api_add_size(p->count, p->noutputs, &overhead_visits)) {
        s = MESH_BUDGET;
        goto fail;
    }
    s = mesh_plan_v2_charge(c, overhead_visits);
    if (s != MESH_OK)
        goto fail;
    if (!mesh_plan_overhead(p, p->nodes, &overhead) ||
        !mesh_api_add_size(p->peak, overhead.live_bytes, &p->peak) ||
        !mesh_plan_sum_work(p, overhead.work)) {
        s = MESH_BUDGET;
        goto fail;
    }
    const size_t required_work = mesh_plan_admission_work(c, p->work);
    s = mesh_api_admit(c, required_work, p->peak);
    if (s == MESH_BUDGET && mesh_api_v2(c)) {
        const size_t available = mesh_api_work_available(c);
        if (required_work > available)
            mesh_api_resource_failure(c, MESH_RESOURCE_WORK, required_work, available);
        else {
            const size_t live = c->config.budget.live_bytes - mesh_context_usage(c).live_bytes;
            mesh_api_resource_failure(c, MESH_RESOURCE_LIVE_MEMORY, p->peak, live);
        }
    }
    if (s != MESH_OK)
        goto fail;
    c->handles++;
    *out = p;
    return MESH_OK;
fail:
    free_plan(p);
    return s;
}

size_t mesh_plan_output_count(const MeshPlan *p)
{
    return p ? p->noutputs : 0;
}

void mesh_plan_release(MeshPlan *p)
{
    if (!p)
        return;
    MeshContext *c = p->ctx;
    free_plan(p);
    c->handles--;
}

MeshApiStatus mesh_plan_compile_pinned(MeshContext *ctx, const MeshGraph *graph,
                                       const MeshValue *const *inputs, size_t count, const MeshPolicy *policy,
                                       const char *pin, MeshPlan **out)
{
    bool fused = false;
    size_t visits = 0;
    MeshApiStatus status =
        compile_variant(ctx, graph, inputs, count, policy, pin, true, &fused, &visits, out);
    /* Retry without fusion using only the remaining candidate allowance. */
    if (fused && visits < ctx->config.budget.max_plan_candidates &&
        (status == MESH_BUDGET || status == MESH_INVALID || status == MESH_NO_ROUTE ||
         status == MESH_GUARANTEE)) {
        mesh_api_clear_diagnostic(ctx);
        status = compile_variant(ctx, graph, inputs, count, policy, pin, false, &fused, &visits, out);
    }
    return status;
}

MeshApiStatus mesh_plan_compile(MeshContext *c, const MeshGraph *g, const MeshValue *const *in, size_t n,
                                const MeshPolicy *pol, MeshPlan **out)
{
    mesh_api_work_enter(c);
    mesh_api_clear_diagnostic(c);
    return mesh_api_work_leave(c, mesh_plan_finish(c, mesh_plan_compile_pinned(c, g, in, n, pol, NULL, out)));
}
