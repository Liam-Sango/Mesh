/* Render selected routes and skipped fusions without changing the plan. Account for temporary
 * formatting and the returned blob separately. */
#include "planner/steps.h"
#include "api/blob.h"
#include <stdio.h>
#include <string.h>

static MeshApiStatus mesh_plan_explain_impl(MeshContext *c, const MeshPlan *p, MeshBlob *out)
{
    if (!c || !p || p->ctx != c || !out)
        return MESH_INVALID;
    mesh_api_work_phase(c, UINT32_MAX, "explain");
    MeshApiStatus alloc_status = mesh_api_charge(c, p->count);
    if (alloc_status != MESH_OK)
        return alloc_status;
    const bool v2 = mesh_api_v2(c);
    size_t estimate = 0;
    bool estimate_known = true;
    bool converted = false, routed = false, fused = false, dense = false;
    size_t steps = 0, unfused = 0;
    for (size_t i = 0; i < p->count; ++i) {
        const Node *node = &p->nodes[i];
        if (node->used && !node->input) {
            size_t predicted;
            if (v2 && estimate_known)
                estimate_known = mesh_plan_predict(node, &predicted) &&
                                 mesh_api_add_size(estimate, predicted, &estimate);
            converted |= !strncmp(node->req.operation_id, "convert.", 8);
            fused |= node->fusion != NULL;
            unfused += node->fusion == NULL;
            dense |= node->route->dense;
            for (size_t j = 0; j < node->ninputs; ++j)
                for (size_t k = 0; k < node->conversions[j].count; ++k)
                    dense |= mesh_plan_step(&node->conversions[j], k)->dense;
            const size_t count = mesh_plan_conversion_steps(node);
            routed |= count != 0;
            if (!mesh_api_add_size(steps, count, &steps))
                return MESH_BUDGET;
        }
    }
    /* Each candidate uses at most one extra line and one use scan. */
    size_t size = v2 ? 1536 : 512, bytes, fusion_work = 0;
    if (unfused > 1) {
        size_t uses, work_per_node;
        if (!mesh_api_mul_size(p->count, MESH_API_INPUTS + 1u, &uses) ||
            !mesh_api_add_size(uses, p->noutputs, &uses) || !mesh_api_add_size(uses, 512, &work_per_node) ||
            !mesh_api_mul_size(unfused, work_per_node, &fusion_work) ||
            !mesh_api_mul_size(unfused, 128, &bytes) || !mesh_api_add_size(size, bytes, &size))
            return MESH_BUDGET;
    }
    if (!mesh_api_mul_size(p->count, 1024, &bytes) || !mesh_api_add_size(size, bytes, &size) ||
        !mesh_api_mul_size(p->noutputs, 64, &bytes) || !mesh_api_add_size(size, bytes, &size) ||
        !mesh_api_mul_size(steps, 160, &bytes) || !mesh_api_add_size(size, bytes, &size))
        return MESH_BUDGET;
    if (!mesh_api_add_size(size, fusion_work, &bytes))
        return MESH_BUDGET;
    alloc_status = mesh_plan_charge_pass(c, bytes);
    if (alloc_status != MESH_OK)
        return alloc_status;
    char *buf = mesh_api_alloc_storage(c, size, &alloc_status);
    if (!buf)
        return alloc_status;
    size_t pos = 0;
    int n;
    if (v2) {
        const MeshBudget *limit = &c->config.budget;
        char prediction[32];
        if (estimate_known)
            snprintf(prediction, sizeof prediction, "%zu", estimate);
        else
            memcpy(prediction, "unknown", sizeof "unknown");
        char upper[32];
        if (p->work_overflow)
            memcpy(upper, "overflow", sizeof "overflow");
        else
            snprintf(upper, sizeof upper, "%zu", p->work);
        n = snprintf(buf, size,
                     "work_model=mesh.work.v2 policy=%s E=%s D=%s U=%s H=1 peak_extra=%zu "
                     "candidates=%zu search_limit=%zu search=%s state_limit=%zu conversion_limit=%zu "
                     "work_limit=%zu live_limit=%zu output_limit=%zu coefficient_limit=%zu rank_limit=%zu "
                     "term_limit=%zu context_limit=%zu conversions=%s fusion=%s fallback=%s\n",
                     mesh_api_incremental(c) ? "incremental" : "guaranteed", prediction, upper,
                     upper, p->peak, p->candidates, limit->max_plan_candidates,
                     p->search_truncated ? "incomplete" : "complete", limit->max_plan_states,
                     limit->max_conversion_depth, limit->work_units, limit->live_bytes, limit->output_bytes,
                     limit->max_coefficient_bits, limit->max_rank, limit->max_terms, limit->max_context_bits,
                     routed ? "routed" : converted ? "explicit" : "none",
                     fused ? "selected" : p->policy.disable_fusion ? "disabled" : "none",
                     dense ? "dense" : "none");
    } else
        n = snprintf(buf, size,
                     "work_model=mesh.work.v1 work_upper=%zu peak_extra=%zu candidates=%zu search_limit=%zu "
                     "conversions=%s fusion=%s fallback=%s\n",
                     p->work, p->peak, p->candidates, c->config.budget.max_plan_candidates,
                     routed      ? "routed"
                     : converted ? "explicit"
                                 : "none",
                     fused                      ? "selected"
                     : p->policy.disable_fusion ? "disabled"
                                                : "none",
                     dense ? "dense" : "none");
    if (n < 0 || (size_t)n >= size) {
        mesh_api_free(c, buf, size);
        return MESH_INTERNAL;
    }
    pos = (size_t)n;
    for (size_t i = 0; i < p->count; i++) {
        const Node *x = &p->nodes[i];
        if (!x->used)
            continue;
        char work[32];
        if (x->work_overflow)
            memcpy(work, "overflow", sizeof "overflow");
        else
            snprintf(work, sizeof work, "%zu", x->bound.work);
        if (x->input)
            n = snprintf(buf + pos, size - pos, "node=%zu input_slot=%zu format=%s domain=%d\n", i, x->slot,
                         x->meta.info.format_id, (int)x->meta.info.domain);
        else
            n = snprintf(buf + pos, size - pos,
                         "node=%zu operation=%s specialist=%s implementation=%s output=%s domain=%d "
                         "guarantee=%d guard=probe bound=upper work=%s peak_extra=%zu fusion=%s\n",
                         i, x->req.operation_id, x->route->specialist_id, x->route->implementation_id,
                         x->meta.info.format_id, (int)x->meta.info.domain, (int)x->meta.info.guarantee,
                         work, x->bound.live_bytes, x->fusion ? x->fusion : "none");
        if (n < 0 || (size_t)n >= size - pos) {
            mesh_api_free(c, buf, size);
            return MESH_INTERNAL;
        }
        pos += (size_t)n;
        if (v2 && !x->input) {
            size_t predicted;
            char prediction[32];
            if (mesh_plan_predict(x, &predicted))
                snprintf(prediction, sizeof prediction, "%zu", predicted);
            else
                memcpy(prediction, "unknown", sizeof "unknown");
            n = snprintf(buf + pos, size - pos,
                         "node=%zu E=%s D=%s U=%s coefficient_bits=%zu terms=%zu rank=%zu "
                         "context_bits=%zu integer_entries=%d unit_mass=%d\n",
                         i, prediction, work, work, x->meta.info.coefficient_bits_upper,
                         x->meta.info.terms_upper, x->meta.info.rank_upper, x->meta.info.context_bits_upper,
                         x->meta.integer_entries, x->meta.unit_mass);
            if (n < 0 || (size_t)n >= size - pos) {
                mesh_api_free(c, buf, size);
                return MESH_INTERNAL;
            }
            pos += (size_t)n;
        }
    }
    for (size_t i = 0; i < p->count; ++i) {
        const Node *node = &p->nodes[i];
        if (!node->used || node->input)
            continue;
        MeshNodeId producer_id = 0;
        const char *reason = NULL;
        const char *pattern = unfused > 1 && !node->fusion
                                  ? mesh_plan_skipped_fusion(p, node, &producer_id, &reason, &alloc_status)
                                  : NULL;
        if (alloc_status != MESH_OK) {
            mesh_api_free(c, buf, size);
            return alloc_status;
        }
        if (pattern) {
            n = snprintf(buf + pos, size - pos, "node=%zu fusion_candidate=%s producer=%u reason=%s\n", i,
                         pattern, producer_id, reason);
            if (n < 0 || (size_t)n >= size - pos) {
                mesh_api_free(c, buf, size);
                return MESH_INTERNAL;
            }
            pos += (size_t)n;
        }
        for (size_t j = 0; j < node->ninputs; ++j) {
            const Conversion *conversion = &node->conversions[j];
            for (size_t k = 0; k < conversion->count; ++k) {
                n = snprintf(buf + pos, size - pos, "node=%zu operand=%zu step=%zu conversion=%s\n", i, j, k,
                             mesh_plan_step(conversion, k)->implementation_id);
                if (n < 0 || (size_t)n >= size - pos) {
                    mesh_api_free(c, buf, size);
                    return MESH_INTERNAL;
                }
                pos += (size_t)n;
            }
        }
    }
    for (size_t i = 0; i < p->noutputs; i++) {
        n = snprintf(buf + pos, size - pos, "result[%zu]=node %u\n", i, p->outputs[i]);
        if (n < 0 || (size_t)n >= size - pos) {
            mesh_api_free(c, buf, size);
            return MESH_INTERNAL;
        }
        pos += (size_t)n;
    }
    MeshApiStatus s = mesh_api_blob(c, buf, pos, out);
    mesh_api_free(c, buf, size);
    return s;
}

MeshApiStatus mesh_plan_explain(MeshContext *c, const MeshPlan *p, MeshBlob *out)
{
    mesh_api_work_enter(c);
    mesh_api_clear_diagnostic(c);
    return mesh_api_work_leave(c, mesh_plan_finish(c, mesh_plan_explain_impl(c, p, out)));
}
