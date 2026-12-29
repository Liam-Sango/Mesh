/* Recheck each conversion and kernel against its planned envelope. Stage retained outputs until
 * every requested guarantee has passed. */
#include "planner/steps.h"
#include "core/execution.h"
#include "specialists/legacy/routes.h"
#include "registry/extension.h"
#include <string.h>

/* A selected route becoming incompatible invalidates the plan. Keep
 * genuine probe failures (including exhausted work) distinguishable. */
static MeshApiStatus reprobe_status(MeshContext *ctx, MeshApiStatus status)
{
    return mesh_api_v2(ctx) && (status == MESH_NO_ROUTE || status == MESH_UNSUPPORTED)
               ? MESH_STALE_PLAN : status;
}

static MeshApiStatus run_route(MeshContext *ctx, const MeshBuiltinRoute *route,
                               const MeshValue *const *inputs, const MeshRequest *request,
                               const MeshMetadata *metadata, const MeshApiBound *bound, MeshValue **out)
{
    MeshValue *value = NULL;
    MeshApiStatus status;
    if (mesh_extension_kind(route->output))
        status = mesh_extension_run(ctx, route, inputs, request, metadata, bound, &value);
    else if (route->module)
        status = route->module->run(ctx, route, inputs, request, &value);
    else
        status = mesh_api_run_builtin(ctx, route, inputs, request, metadata, bound, &value);

    /* A successful dispatch transfers one owned result from this context. Keep failed
     * dispatches out of both the conversion argument list and the graph value slots. */
    if (status == MESH_OK && (!value || value->context != ctx))
        status = MESH_INTERNAL;
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

/* Arguments initially borrow the graph's values. Each non-null converted entry
 * owns the latest value of one path, including on failure. */
static MeshApiStatus convert_arguments(MeshContext *ctx, const Node *node, const MeshValue **args,
                                       const MeshPolicy *policy, MeshNodeId id, MeshValue **converted,
                                       const MeshMetadata **meta, AggregateBound *total)
{
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = MESH_OK;
    MeshPolicy conversion_policy = *policy;
    conversion_policy.result_format = NULL;
    for (size_t j = 0; j < node->ninputs; ++j) {
        status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
        if (status != MESH_OK)
            return status;
        const Conversion *conversion = &node->conversions[j];
        if (!conversion->count) {
            meta[j] = &args[j]->meta;
            continue;
        }
        AggregateBound path = {0};
        for (size_t k = 0; k < conversion->count; ++k) {
            const MeshBuiltinRoute *step = mesh_plan_step(conversion, k);
            const MeshRequest request = {.operation_id = step->operation_id};
            const MeshValue *input[] = {args[j]};
            const MeshMetadata *input_meta[] = {&args[j]->meta};
            MeshValue *next = NULL;
            const bool extension = mesh_extension_kind(step->output);
            MeshMetadata inferred;
            MeshApiBound estimate;
            if (v2)
                mesh_api_work_phase(ctx, id, "conversion_probe");
            status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
            if (status != MESH_OK)
                return status;
            status = extension ? mesh_extension_probe(ctx, step, input_meta, &request, &conversion_policy,
                                                      &inferred, &estimate)
                               : mesh_plan_probe_route(ctx, step, input_meta, &request, &inferred, &estimate);
            status = reprobe_status(ctx, status);
            if (status != MESH_OK)
                return status;
            if (!combine_aggregate_bound(ctx, path, probed_bound(ctx, step, estimate), &path) ||
                !aggregate_work_fits(path, conversion->bound, conversion->work_overflow) ||
                path.bound.live_bytes > conversion->bound.live_bytes ||
                !precision_ok(policy->precision, inferred.info.guarantee))
                return MESH_STALE_PLAN;
            if (v2)
                mesh_api_work_phase(ctx, id, "conversion");
            status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
            if (status != MESH_OK)
                return status;
            status = run_route(ctx, step, input, &request, &inferred, &estimate, &next);
            if (status != MESH_OK)
                return status;
            if (v2 && !mesh_plan_metadata_within(&next->meta, &inferred)) {
                mesh_value_release(next);
                return MESH_STALE_PLAN;
            }
            mesh_value_release(converted[j]);
            converted[j] = next;
            args[j] = next;
        }
        if (!combine_aggregate_bound(ctx, *total, path, total))
            return MESH_STALE_PLAN;
        meta[j] = &args[j]->meta;
        if (!mesh_plan_metadata_within(meta[j], &conversion->meta))
            return MESH_STALE_PLAN;
    }
    return MESH_OK;
}

static MeshApiStatus run_checked_kernel(MeshContext *ctx, const Node *node, const MeshValue **args,
                                        const MeshPolicy *policy, MeshNodeId id, const MeshMetadata **meta,
                                        AggregateBound conversions, MeshValue **out)
{
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status;
    MeshMetadata actual;
    MeshApiBound bound;
    const bool extension = mesh_extension_kind(node->route->output);
    if (v2)
        mesh_api_work_phase(ctx, id, "probe");
    status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return status;
    status = extension ? mesh_extension_probe(ctx, node->route, meta, &node->req, policy, &actual, &bound)
                       : mesh_plan_probe_route(ctx, node->route, meta, &node->req, &actual, &bound);
    status = reprobe_status(ctx, status);
    if (status != MESH_OK)
        return status;
    const bool same_envelope = node->route->module ? mesh_plan_metadata_within(&actual, &node->meta)
                                                   : mesh_api_same_metadata(&node->meta, &actual);
    AggregateBound required;
    if (!same_envelope ||
        !combine_aggregate_bound(ctx, probed_bound(ctx, node->route, bound), conversions, &required) ||
        !aggregate_work_fits(required, node->bound, node->work_overflow) ||
        required.bound.live_bytes > node->bound.live_bytes)
        return MESH_STALE_PLAN;
    if (v2)
        mesh_api_work_phase(ctx, id, "kernel");
    status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return status;
    status = run_route(ctx, node->route, args, &node->req, &actual, &bound, out);
    if (status == MESH_OK && v2 &&
        (!mesh_plan_metadata_within(&(*out)->meta, &actual) ||
         !mesh_plan_metadata_within(&(*out)->meta, &node->meta)))
        status = MESH_STALE_PLAN;
    return status;
}

static MeshApiStatus run_node(MeshContext *ctx, const Node *node, const MeshValue **args,
                              const MeshPolicy *policy, MeshNodeId id, MeshValue **out)
{
    const MeshMetadata *meta[MESH_API_INPUTS];
    MeshValue *converted[MESH_API_INPUTS] = {0};
    AggregateBound conversions = {0};
    MeshApiStatus status = convert_arguments(ctx, node, args, policy, id, converted, meta, &conversions);
    if (status == MESH_OK)
        status = run_checked_kernel(ctx, node, args, policy, id, meta, conversions, out);
    for (size_t j = 0; j < node->ninputs; ++j)
        if (converted[j])
            mesh_value_release(converted[j]);
    return status;
}

/* Every consumer edge and output position pins its value independently. */
static MeshApiStatus count_uses(MeshContext *c, const MeshPlan *p, size_t *uses)
{
    const bool v2 = mesh_api_v2(c);
    MeshApiStatus status;
    status = v2 ? mesh_api_charge(c, p->noutputs) : MESH_OK;
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < p->noutputs; ++i)
        ++uses[p->outputs[i]];
    for (size_t i = 0; i < p->count; ++i) {
        status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
        if (status != MESH_OK)
            return status;
        if (p->nodes[i].used && !p->nodes[i].input) {
            status = v2 ? mesh_api_charge(c, p->nodes[i].ninputs) : MESH_OK;
            if (status != MESH_OK)
                return status;
            for (size_t j = 0; j < p->nodes[i].ninputs; ++j)
                ++uses[p->nodes[i].inputs[j]];
        }
    }
    return MESH_OK;
}

/* Input slots borrow values. Other populated slots own one reference until
 * their last consumer finishes or the run releases the staging arrays. */
static MeshApiStatus evaluate_nodes(MeshContext *c, const MeshPlan *p,
                                    const MeshValue *const *inputs, MeshValue **values, size_t *uses)
{
    const bool v2 = mesh_api_v2(c);
    MeshApiStatus status;
    for (size_t i = 0; i < p->count; ++i) {
        if (v2)
            mesh_api_work_phase(c, (MeshNodeId)i, "node");
        status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
        if (status != MESH_OK)
            return status;
        const Node *node = &p->nodes[i];
        if (!node->used)
            continue;
        if (node->input) {
            values[i] = (MeshValue *)inputs[node->slot];
            continue;
        }
        status = v2 ? mesh_api_charge(c, node->ninputs) : MESH_OK;
        if (status != MESH_OK)
            return status;
        const MeshValue *args[MESH_API_INPUTS];
        for (size_t j = 0; j < node->ninputs; ++j)
            args[j] = values[node->inputs[j]];
        MeshPolicy node_policy = p->policy;
        if (!node->output)
            node_policy.result_format = NULL;
        status = run_node(c, node, args, &node_policy, (MeshNodeId)i, &values[i]);
        if (status != MESH_OK) {
            mesh_api_fail(c, status, (MeshNodeId)i, node->req.operation_id, node->route->implementation_id,
                          "execution failed");
            return status;
        }
        status = v2 ? mesh_api_charge(c, node->ninputs) : MESH_OK;
        if (status != MESH_OK)
            return status;
        for (size_t j = 0; j < node->ninputs; ++j) {
            size_t index = node->inputs[j];
            if (--uses[index] == 0 && !p->nodes[index].input) {
                mesh_value_release(values[index]);
                values[index] = NULL;
            }
        }
    }
    return MESH_OK;
}

/* An output may alias an input or appear more than once. Stage one owned
 * reference per output position before writing any caller-owned slot. */
static MeshApiStatus stage_outputs(MeshContext *c, const MeshPlan *p,
                                   MeshValue *const *values, MeshValue **staged)
{
    const bool v2 = mesh_api_v2(c);
    MeshApiStatus status;
    for (size_t i = 0; i < p->noutputs; ++i) {
        const MeshNodeId id = p->outputs[i];
        if (v2)
            mesh_api_work_phase(c, id, "output_validation");
        status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
        if (status != MESH_OK)
            return status;
        MeshValue *value = values[id];
        const Node *root = &p->nodes[id];
        status = mesh_plan_output_tolerance(c, value, &root->meta, &p->policy);
        if (status != MESH_OK) {
            return mesh_api_fail(c, status, id, root->input ? NULL : root->req.operation_id,
                                   root->route ? root->route->implementation_id : NULL,
                                   status == MESH_STALE_PLAN ? "interval validation exceeds plan bound"
                                                             : "requested interval tolerance not met");
        }
        status = mesh_value_retain(value);
        if (status != MESH_OK)
            return status;
        staged[i] = value;
    }
    return MESH_OK;
}

static MeshApiStatus run_plan(MeshContext *c, const MeshPlan *p, const MeshValue *const *inputs,
                              size_t n, MeshValue **outputs)
{
    MeshApiStatus status;
    const bool v2 = mesh_api_v2(c);
    MeshApiBound overhead = {0};
    if (v2)
        mesh_api_work_phase(c, UINT32_MAX, "signatures");
    if (!v2 && !mesh_plan_overhead(p, p->nodes, &overhead))
        return MESH_BUDGET;
    status = mesh_api_charge(c, v2 ? 1 : overhead.work);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < n; ++i) {
        status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
        if (status != MESH_OK)
            return status;
        if (!inputs[i] || inputs[i]->context != c)
            return MESH_STALE_PLAN;
        status = mesh_plan_validate_signature(c, inputs[i], &p->signatures[i]);
        if (status != MESH_OK)
            return status;
    }
    if (p->count > SIZE_MAX / sizeof(MeshValue *) || p->count > SIZE_MAX / sizeof(size_t) ||
        p->noutputs > SIZE_MAX / sizeof(MeshValue *))
        return MESH_BUDGET;

    if (v2)
        mesh_api_work_phase(c, UINT32_MAX, "staging");
    MeshValue **values = mesh_api_alloc_storage(c, p->count * sizeof *values, &status);
    if (!values)
        return status;
    status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->count * sizeof *values) + p->count) : MESH_OK;
    if (status != MESH_OK) {
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    for (size_t i = 0; i < p->count; ++i)
        values[i] = NULL;
    size_t *uses = mesh_api_alloc_storage(c, p->count * sizeof *uses, &status);
    if (!uses) {
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->count * sizeof *uses)) : MESH_OK;
    if (status != MESH_OK) {
        mesh_api_free(c, uses, p->count * sizeof *uses);
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    memset(uses, 0, p->count * sizeof *uses);
    MeshValue **staged = mesh_api_alloc_storage(c, p->noutputs * sizeof *staged, &status);
    if (!staged) {
        mesh_api_free(c, uses, p->count * sizeof *uses);
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->noutputs * sizeof *staged) + p->noutputs) : MESH_OK;
    if (status != MESH_OK) {
        mesh_api_free(c, staged, p->noutputs * sizeof *staged);
        mesh_api_free(c, uses, p->count * sizeof *uses);
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    for (size_t i = 0; i < p->noutputs; ++i)
        staged[i] = NULL;
    /* Explicit nodes reserve emission against the shared output cap.
     * Restore that accounting on failure. Work charges remain committed. */
    const size_t emitted_before = c->emitted_bytes;
    status = count_uses(c, p, uses);
    if (status == MESH_OK)
        status = evaluate_nodes(c, p, inputs, values, uses);
    if (status == MESH_OK)
        status = stage_outputs(c, p, values, staged);
    if (status != MESH_OK)
        goto done;
    if (v2)
        mesh_api_work_phase(c, UINT32_MAX, "publication");
    status = v2 ? mesh_api_charge(c, mesh_api_byte_work(p->noutputs * sizeof *outputs)) : MESH_OK;
    if (status == MESH_OK && v2)
        status = mesh_api_admit_phase(c, 0, 0);
    if (status != MESH_OK)
        goto done;
    memcpy(outputs, staged, p->noutputs * sizeof *outputs);
    status = MESH_OK;
done:
    if (status != MESH_OK) {
        c->emitted_bytes = emitted_before;
        for (size_t i = 0; i < p->noutputs; ++i)
            if (staged[i])
                mesh_value_release(staged[i]);
    }
    for (size_t i = 0; i < p->count; ++i)
        if (values[i] && !p->nodes[i].input)
            mesh_value_release(values[i]);
    mesh_api_free(c, staged, p->noutputs * sizeof *staged);
    mesh_api_free(c, uses, p->count * sizeof *uses);
    mesh_api_free(c, values, p->count * sizeof *values);
    return status;
}

MeshApiStatus mesh_plan_run(MeshContext *c, const MeshPlan *p, const MeshValue *const *in, size_t n,
                            MeshValue **out, size_t cap)
{
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_enter(c);
    mesh_api_clear_diagnostic(c);
    MeshApiStatus status;
    if (!c || !p || p->ctx != c || n != p->slots || (n && !in) || !out)
        status = MESH_INVALID;
    else if (cap < p->noutputs)
        status = MESH_BUFFER_SMALL;
    else if (p->generation != c->generation)
        status = MESH_STALE_PLAN;
    else {
        const bool reserve = v2 && !mesh_api_incremental(c);
        MeshWorkScope work = {0};
        if (v2)
            mesh_api_work_phase(c, UINT32_MAX, "execution_admission");
        status = mesh_api_admit(c, v2 ? 0 : p->work, p->peak);
        if (status == MESH_OK && reserve)
            status = mesh_api_reserve_work(c, &work, p->work);
        if (status == MESH_OK) {
            if (v2)
                c->execution->facade_ledger->running = true;
            status = run_plan(c, p, in, n, out);
            if (v2)
                c->execution->facade_ledger->running = false;
            if (reserve)
                mesh_api_release_work(c, &work);
        }
    }
    status = mesh_plan_finish(c, status);
    return v2 ? mesh_api_work_leave(c, status) : status;
}
