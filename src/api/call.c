/* A direct call builds a temporary graph. A pin constrains route selection while preserving the
 * ordinary budget and validation paths. */
#include "planner/steps.h"

static bool valid_call(const MeshContext *c, const MeshRequest *r, const MeshValue *const *in,
                       size_t n, MeshValue **out)
{
    if (!c || !r || !r->operation_id || !out || n > MESH_API_INPUTS ||
        (n && !in) || (r->attr_count && !r->attrs) || r->attr_count > SIZE_MAX / sizeof *r->attrs)
        return false;
    for (size_t i = 0; i < n; ++i) {
        if (!in[i] || in[i]->context != c)
            return false;
    }
    return true;
}

static MeshApiStatus run_call(MeshContext *c, const char *pin, const MeshRequest *r,
                               const MeshValue *const *in, size_t n, const MeshPolicy *pol, MeshValue **out)
{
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

static MeshApiStatus call(MeshContext *c, bool pinned, const char *pin, const MeshRequest *r,
                          const MeshValue *const *in, size_t n, const MeshPolicy *pol, MeshValue **out)
{
    const bool v2 = mesh_api_v2(c);
    if (v2)
        mesh_api_work_enter(c);
    mesh_api_clear_diagnostic(c);
    MeshApiStatus status = v2 ? mesh_api_charge(c, 1) : MESH_OK;
    if (status == MESH_OK && pinned) {
        if (!c || !pin) {
            status = MESH_INVALID;
        } else {
            size_t length;
            status = mesh_plan_text_length(c, pin, &length);
            if (status == MESH_OK && !length)
                status = MESH_INVALID;
        }
    }
    if (status == MESH_OK && !valid_call(c, r, in, n, out))
        status = MESH_INVALID;

    MeshValue *result = NULL;
    const size_t emitted_before = c ? c->emitted_bytes : 0;
    if (status == MESH_OK)
        status = run_call(c, pin, r, in, n, pol, &result);
    status = mesh_plan_finish(c, status);
    if (v2)
        status = mesh_api_work_leave(c, status);
    if (status == MESH_OK) {
        *out = result;
    } else if (result) {
        mesh_value_release(result);
        c->emitted_bytes = emitted_before;
    }
    return status;
}

MeshApiStatus mesh_call(MeshContext *c, const MeshRequest *r, const MeshValue *const *in, size_t n,
                        const MeshPolicy *pol, MeshValue **out)
{
    return call(c, false, NULL, r, in, n, pol, out);
}

MeshApiStatus mesh_call_specialist(MeshContext *c, const char *pin, const MeshRequest *r,
                                   const MeshValue *const *in, size_t n, const MeshPolicy *pol,
                                   MeshValue **out)
{
    return call(c, true, pin, r, in, n, pol, out);
}
