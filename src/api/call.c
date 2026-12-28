/* A direct call builds a temporary graph. A pin constrains route selection while preserving the
 * ordinary budget and validation paths. */
#include "planner/steps.h"

static MeshApiStatus call_impl(MeshContext *c, const char *pin, const MeshRequest *r,
                               const MeshValue *const *in, size_t n, const MeshPolicy *pol, MeshValue **out)
{
    if (!c || !out || n > MESH_API_INPUTS || (n && !in))
        return MESH_INVALID;
    MeshGraph *g = NULL;
    MeshPlan *p = NULL;
    MeshApiStatus s = mesh_graph_create(c, &g);
    if (s != MESH_OK)
        return s;
    MeshNodeId ids[MESH_API_INPUTS], result;
    for (size_t i = 0; i < n; i++) {
        s = mesh_graph_input(g, i, &ids[i]);
        if (s != MESH_OK)
            goto done;
    }
    s = mesh_graph_add(g, r, ids, n, &result);
    if (s != MESH_OK)
        goto done;
    s = mesh_graph_set_outputs(g, &result, 1);
    if (s != MESH_OK)
        goto done;
    s = mesh_plan_compile_pinned(c, g, in, n, pol, pin, &p);
    if (s != MESH_OK)
        goto done;
    s = mesh_plan_run(c, p, in, n, out, 1);
done:
    mesh_plan_release(p);
    mesh_graph_release(g);
    return s;
}

static MeshApiStatus mesh_call_specialist_impl(MeshContext *c, const char *pin, const MeshRequest *r,
                                               const MeshValue *const *in, size_t n, const MeshPolicy *pol,
                                               MeshValue **out)
{
    if (!c || !pin)
        return MESH_INVALID;
    size_t length;
    MeshApiStatus s = mesh_plan_text_length(c, pin, &length);
    if (s != MESH_OK)
        return s;
    if (!length)
        return MESH_INVALID;
    return call_impl(c, pin, r, in, n, pol, out);
}

MeshApiStatus mesh_call(MeshContext *c, const MeshRequest *r, const MeshValue *const *in, size_t n,
                        const MeshPolicy *pol, MeshValue **out)
{
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_enter(c);
    mesh_api_clear_diagnostic(c);
    MeshApiStatus status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
    if (status == MESH_OK)
        status = call_impl(c, NULL, r, in, n, pol, out);
    status = mesh_plan_finish(c, status);
    return v2 ? mesh_api_work_leave(c, status) : status;
}

MeshApiStatus mesh_call_specialist(MeshContext *c, const char *pin, const MeshRequest *r,
                                   const MeshValue *const *in, size_t n, const MeshPolicy *pol,
                                   MeshValue **out)
{
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_enter(c);
    mesh_api_clear_diagnostic(c);
    MeshApiStatus status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
    if (status == MESH_OK)
        status = mesh_call_specialist_impl(c, pin, r, in, n, pol, out);
    status = mesh_plan_finish(c, status);
    return v2 ? mesh_api_work_leave(c, status) : status;
}
