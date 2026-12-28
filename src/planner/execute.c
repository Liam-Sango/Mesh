/* Recheck each conversion and kernel against its planned envelope. Stage retained outputs until
 * every requested guarantee has passed. */
#include "planner/steps.h"
#include "specialists/legacy/routes.h"
#include "registry/extension.h"
#include <string.h>

static MeshApiStatus run_route(MeshContext *ctx, const MeshBuiltinRoute *route,
                               const MeshValue *const *inputs, const MeshRequest *request, MeshValue **out)
{
    return (route->module ? route->module->run : mesh_api_run_builtin)(ctx, route, inputs, request, out);
}

static MeshApiStatus run_node(MeshContext *ctx, const Node *node, const MeshValue **args,
                              const MeshPolicy *policy, MeshValue **out)
{
    const MeshMetadata *meta[MESH_API_INPUTS];
    MeshValue *converted[MESH_API_INPUTS] = {0};
    MeshApiBound conversions = {0};
    MeshApiStatus status = MESH_OK;
    MeshPolicy conversion_policy = *policy;
    conversion_policy.result_format = NULL;
    for (size_t j = 0; j < node->ninputs; ++j) {
        const Conversion *conversion = &node->conversions[j];
        MeshApiBound path = {0};
        for (size_t k = 0; k < conversion->count; ++k) {
            const MeshBuiltinRoute *step = mesh_plan_step(conversion, k);
            const MeshRequest request = {.operation_id = step->operation_id};
            const MeshValue *input[] = {args[j]};
            const MeshMetadata *input_meta[] = {&args[j]->meta};
            MeshValue *next = NULL;
            const bool extension = mesh_extension_kind(step->output);
            MeshMetadata inferred;
            MeshApiBound estimate;
            status = extension ? mesh_extension_probe(ctx, step, input_meta, &request, &conversion_policy,
                                                      &inferred, &estimate)
                               : mesh_plan_probe_route(step, input_meta, &request, &inferred, &estimate);
            if (status != MESH_OK)
                goto done;
            if (!combine_bound(path, estimate, &path) || path.work > conversion->bound.work ||
                path.live_bytes > conversion->bound.live_bytes ||
                !precision_ok(policy->precision, inferred.info.guarantee)) {
                status = MESH_STALE_PLAN;
                goto done;
            }
            status = extension ? mesh_extension_run(ctx, step, input, &request, &inferred, &estimate, &next)
                               : run_route(ctx, step, input, &request, &next);
            if (status != MESH_OK)
                goto done;
            mesh_value_release(converted[j]);
            converted[j] = next;
            args[j] = next;
        }
        if (!combine_bound(conversions, path, &conversions)) {
            status = MESH_STALE_PLAN;
            goto done;
        }
        meta[j] = &args[j]->meta;
        if (conversion->count && !mesh_plan_metadata_within(meta[j], &conversion->meta)) {
            status = MESH_STALE_PLAN;
            goto done;
        }
    }
    MeshMetadata actual;
    MeshApiBound bound;
    const bool extension = mesh_extension_kind(node->route->output);
    status = extension ? mesh_extension_probe(ctx, node->route, meta, &node->req, policy, &actual, &bound)
                       : mesh_plan_probe_route(node->route, meta, &node->req, &actual, &bound);
    if (status != MESH_OK)
        goto done;
    const bool same_envelope = node->route->module ? mesh_plan_metadata_within(&actual, &node->meta)
                                                   : mesh_api_same_metadata(&node->meta, &actual);
    MeshApiBound required;
    if (!same_envelope || !combine_bound(bound, conversions, &required) || required.work > node->bound.work ||
        required.live_bytes > node->bound.live_bytes) {
        status = MESH_STALE_PLAN;
        goto done;
    }
    status = extension ? mesh_extension_run(ctx, node->route, args, &node->req, &actual, &bound, out)
                       : run_route(ctx, node->route, args, &node->req, out);
done:
    for (size_t j = 0; j < node->ninputs; ++j)
        mesh_value_release(converted[j]);
    return status;
}

static MeshApiStatus mesh_plan_run_impl(MeshContext *c, const MeshPlan *p, const MeshValue *const *inputs,
                                        size_t n, MeshValue **outputs, size_t cap)
{
    if (!c || !p || p->ctx != c || n != p->slots || (n && !inputs) || !outputs)
        return MESH_INVALID;
    if (cap < p->noutputs)
        return MESH_BUFFER_SMALL;
    if (p->generation != c->generation)
        return MESH_STALE_PLAN;
    MeshApiStatus status = mesh_api_admit(c, p->work, p->peak);
    if (status != MESH_OK)
        return status;
    MeshApiBound overhead;
    if (!mesh_plan_overhead(p, p->nodes, &overhead))
        return MESH_BUDGET;
    status = mesh_api_charge(c, overhead.work);
    if (status != MESH_OK)
        return status;
    for (size_t i = 0; i < n; ++i)
        if (!inputs[i] || inputs[i]->context != c ||
            !mesh_plan_matches_signature(inputs[i], &p->signatures[i]))
            return MESH_STALE_PLAN;
    if (p->count > SIZE_MAX / sizeof(MeshValue *) || p->count > SIZE_MAX / sizeof(size_t) ||
        p->noutputs > SIZE_MAX / sizeof(MeshValue *))
        return MESH_BUDGET;

    MeshValue **values = mesh_plan_alloc(c, p->count * sizeof *values, &status);
    if (!values)
        return status;
    memset(values, 0, p->count * sizeof *values);
    size_t *uses = mesh_plan_alloc(c, p->count * sizeof *uses, &status);
    if (!uses) {
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    memset(uses, 0, p->count * sizeof *uses);
    /* An output may alias an input or appear more than once. Acquire one reference per output
     * position before writing any caller-owned slot. */
    MeshValue **staged = mesh_plan_alloc(c, p->noutputs * sizeof *staged, &status);
    if (!staged) {
        mesh_api_free(c, uses, p->count * sizeof *uses);
        mesh_api_free(c, values, p->count * sizeof *values);
        return status;
    }
    memset(staged, 0, p->noutputs * sizeof *staged);
    /* Explicit nodes reserve their emission against the shared output cap.
       A failed plan publishes none of those results. */
    const size_t emitted_before = c->emitted_bytes;
    for (size_t i = 0; i < p->noutputs; ++i)
        ++uses[p->outputs[i]];
    for (size_t i = 0; i < p->count; ++i) {
        if (p->nodes[i].used && !p->nodes[i].input)
            for (size_t j = 0; j < p->nodes[i].ninputs; ++j)
                ++uses[p->nodes[i].inputs[j]];
    }
    for (size_t i = 0; i < p->count; ++i) {
        const Node *node = &p->nodes[i];
        if (!node->used)
            continue;
        if (node->input) {
            values[i] = (MeshValue *)inputs[node->slot];
            continue;
        }
        const MeshValue *args[MESH_API_INPUTS];
        for (size_t j = 0; j < node->ninputs; ++j)
            args[j] = values[node->inputs[j]];
        MeshPolicy node_policy = p->policy;
        if (!node->output)
            node_policy.result_format = NULL;
        status = run_node(c, node, args, &node_policy, &values[i]);
        if (status != MESH_OK) {
            mesh_api_fail(c, status, (MeshNodeId)i, node->req.operation_id, node->route->implementation_id,
                          "execution failed");
            goto done;
        }
        for (size_t j = 0; j < node->ninputs; ++j) {
            size_t index = node->inputs[j];
            if (--uses[index] == 0 && !p->nodes[index].input) {
                mesh_value_release(values[index]);
                values[index] = NULL;
            }
        }
    }
    for (size_t i = 0; i < p->noutputs; ++i) {
        const MeshNodeId id = p->outputs[i];
        MeshValue *value = values[id];
        const Node *root = &p->nodes[id];
        status = mesh_plan_output_tolerance(value, &root->meta, &p->policy);
        if (status != MESH_OK) {
            status = mesh_api_fail(c, status, id, root->input ? NULL : root->req.operation_id,
                                   root->route ? root->route->implementation_id : NULL,
                                   status == MESH_STALE_PLAN ? "interval validation exceeds plan bound"
                                                             : "requested interval tolerance not met");
            goto done;
        }
        status = mesh_value_retain(value);
        if (status != MESH_OK)
            goto done;
        staged[i] = value;
    }
    for (size_t i = 0; i < p->noutputs; ++i) {
        outputs[i] = staged[i];
        staged[i] = NULL;
    }
    status = MESH_OK;
done:
    if (status != MESH_OK)
        c->emitted_bytes = emitted_before;
    for (size_t i = 0; i < p->noutputs; ++i)
        if (staged[i])
            mesh_value_release(staged[i]);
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
    mesh_api_clear_diagnostic(c);
    return mesh_plan_finish(c, mesh_plan_run_impl(c, p, in, n, out, cap));
}
