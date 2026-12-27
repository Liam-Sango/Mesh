/* Build a graph in dependency order. Copy requests before publication so callers can reuse their
 * descriptor storage immediately. */
#include "planner/plan.h"
#include <string.h>

/* Node IDs are insertion indices. Commit the new array only after allocation succeeds. */
static MeshApiStatus grow_node(MeshGraph *g, Node node, MeshNodeId *out)
{
    if (!out || g->count >= UINT32_MAX || g->count + 1 > SIZE_MAX / sizeof(Node))
        return MESH_INVALID;
    MeshApiStatus alloc_status = mesh_api_charge(g->ctx, (g->count + 1) * sizeof(Node));
    if (alloc_status != MESH_OK)
        return alloc_status;
    Node *p = mesh_plan_alloc(g->ctx, (g->count + 1) * sizeof *p, &alloc_status);
    if (!p)
        return alloc_status;
    if (g->count)
        memcpy(p, g->nodes, g->count * sizeof *p);
    p[g->count] = node;
    if (g->nodes)
        mesh_api_free(g->ctx, g->nodes, g->count * sizeof *p);
    g->nodes = p;
    *out = (MeshNodeId)g->count++;
    return MESH_OK;
}

static MeshApiStatus mesh_graph_create_impl(MeshContext *c, MeshGraph **out)
{
    if (!c || !out)
        return MESH_INVALID;
    MeshApiStatus alloc_status;
    MeshGraph *g = mesh_plan_alloc(c, sizeof *g, &alloc_status);
    if (!g)
        return alloc_status;
    *g = (MeshGraph){.ctx = c};
    c->handles++;
    *out = g;
    return MESH_OK;
}

static MeshApiStatus mesh_graph_input_impl(MeshGraph *g, size_t slot, MeshNodeId *out)
{
    if (!g || slot != g->slots)
        return MESH_INVALID;
    MeshApiStatus s = grow_node(g, (Node){.input = true, .slot = slot}, out);
    if (s == MESH_OK)
        g->slots++;
    return s;
}

static MeshApiStatus mesh_graph_add_impl(MeshGraph *g, const MeshRequest *r, const MeshNodeId *in, size_t n,
                                         MeshNodeId *out)
{
    if (!g || !out || n > MESH_API_INPUTS || (n && !in))
        return MESH_INVALID; /* Edges to earlier nodes preserve topological order by construction. */
    Node node = {.ninputs = n};
    for (size_t i = 0; i < n; i++) {
        if (in[i] >= g->count)
            return MESH_INVALID;
        node.inputs[i] = in[i];
    }
    MeshApiStatus s = mesh_plan_copy_request(g->ctx, r, &node.req);
    if (s != MESH_OK)
        return s;
    s = grow_node(g, node, out);
    if (s != MESH_OK)
        mesh_plan_free_request(g->ctx, &node.req);
    return s;
}

static MeshApiStatus mesh_graph_set_outputs_impl(MeshGraph *g, const MeshNodeId *out, size_t n)
{
    if (!g || !n || !out || n > SIZE_MAX / (sizeof *out + 1))
        return MESH_INVALID;
    MeshApiStatus alloc_status = mesh_api_charge(g->ctx, n * (sizeof *out + 1));
    if (alloc_status != MESH_OK)
        return alloc_status;
    for (size_t i = 0; i < n; i++)
        if (out[i] >= g->count)
            return MESH_INVALID;
    MeshNodeId *p = mesh_plan_alloc(g->ctx, n * sizeof *p, &alloc_status);
    if (!p)
        return alloc_status;
    memcpy(p, out, n * sizeof *p);
    if (g->outputs)
        mesh_api_free(g->ctx, g->outputs, g->noutputs * sizeof *p);
    g->outputs = p;
    g->noutputs = n;
    return MESH_OK;
}

void mesh_graph_release(MeshGraph *g)
{
    if (!g)
        return;
    MeshContext *c = g->ctx;
    mesh_plan_free_nodes(c, g->nodes, g->count);
    if (g->outputs)
        mesh_api_free(c, g->outputs, g->noutputs * sizeof *g->outputs);
    mesh_api_free(c, g, sizeof *g);
    c->handles--;
}

MeshApiStatus mesh_graph_create(MeshContext *c, MeshGraph **out)
{
    mesh_api_clear_diagnostic(c);
    return mesh_plan_finish(c, mesh_graph_create_impl(c, out));
}

MeshApiStatus mesh_graph_input(MeshGraph *g, size_t slot, MeshNodeId *out)
{
    MeshContext *c = g ? g->ctx : NULL;
    mesh_api_clear_diagnostic(c);
    return mesh_plan_finish(c, mesh_graph_input_impl(g, slot, out));
}

MeshApiStatus mesh_graph_add(MeshGraph *g, const MeshRequest *r, const MeshNodeId *in, size_t n,
                             MeshNodeId *out)
{
    MeshContext *c = g ? g->ctx : NULL;
    mesh_api_clear_diagnostic(c);
    return mesh_plan_finish(c, mesh_graph_add_impl(g, r, in, n, out));
}

MeshApiStatus mesh_graph_set_outputs(MeshGraph *g, const MeshNodeId *out, size_t n)
{
    MeshContext *c = g ? g->ctx : NULL;
    mesh_api_clear_diagnostic(c);
    return mesh_plan_finish(c, mesh_graph_set_outputs_impl(g, out, n));
}
