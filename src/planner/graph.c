/* Build a graph in dependency order. Copy requests before publication so callers can reuse their
 * descriptor storage immediately. */
#include "planner/plan.h"
#include <string.h>

/* Charge one write per append and the live prefix only when growing.
 * A failed reservation leaves the previous array and all node IDs intact. */
static MeshApiStatus grow_node(MeshGraph *g, GraphNode node, MeshNodeId *out)
{
    const size_t limit = SIZE_MAX / sizeof(GraphNode) < UINT32_MAX
                             ? SIZE_MAX / sizeof(GraphNode) : UINT32_MAX;
    if (!out || g->count >= limit)
        return MESH_INVALID;

    const bool grow = g->count == g->capacity;
    const size_t writes = grow ? g->count + 1 : 1;
    MeshApiStatus status = mesh_plan_charge_pass(g->ctx, writes * sizeof(GraphNode));
    if (status != MESH_OK)
        return status;
    if (grow) {
        size_t capacity = g->capacity ? g->capacity : 1;
        if (g->capacity)
            capacity = capacity > limit / 2 ? limit : capacity * 2;
        GraphNode *nodes = mesh_api_alloc_storage(g->ctx, capacity * sizeof *nodes, &status);
        if (!nodes)
            return status;
        if (g->count) {
            memcpy(nodes, g->nodes, g->count * sizeof *nodes);
            mesh_api_free(g->ctx, g->nodes, g->capacity * sizeof *nodes);
        }
        g->nodes = nodes;
        g->capacity = capacity;
    }
    g->nodes[g->count] = node;
    *out = (MeshNodeId)g->count++;
    return MESH_OK;
}

static MeshApiStatus mesh_graph_create_impl(MeshContext *c, MeshGraph **out)
{
    if (!c || !out)
        return MESH_INVALID;
    MeshApiStatus alloc_status;
    MeshGraph *g = mesh_api_alloc_storage(c, sizeof *g, &alloc_status);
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
    MeshApiStatus s = grow_node(g, (GraphNode){.input = true, .slot = slot}, out);
    if (s == MESH_OK)
        g->slots++;
    return s;
}

static MeshApiStatus mesh_graph_add_impl(MeshGraph *g, const MeshRequest *r, const MeshNodeId *in, size_t n,
                                         MeshNodeId *out)
{
    if (!g || !out || n > MESH_API_INPUTS || (n && !in))
        return MESH_INVALID; /* Edges to earlier nodes preserve topological order by construction. */
    GraphNode node = {.ninputs = n};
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
    MeshApiStatus alloc_status = mesh_api_v2(g->ctx) ? MESH_OK
                                                  : mesh_api_charge(g->ctx, n * (sizeof *out + 1));
    if (alloc_status != MESH_OK)
        return alloc_status;
    for (size_t i = 0; i < n; i++) {
        alloc_status = mesh_plan_v2_charge(g->ctx, 1);
        if (alloc_status != MESH_OK)
            return alloc_status;
        if (out[i] >= g->count)
            return MESH_INVALID;
    }
    MeshNodeId *p = mesh_api_alloc_storage(g->ctx, n * sizeof *p, &alloc_status);
    if (!p)
        return alloc_status;
    alloc_status = mesh_plan_v2_charge(g->ctx, mesh_api_byte_work(n * sizeof *p));
    if (alloc_status != MESH_OK) {
        mesh_api_free(g->ctx, p, n * sizeof *p);
        return alloc_status;
    }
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
    for (size_t i = 0; i < g->count; ++i)
        mesh_plan_free_request(c, &g->nodes[i].req);
    if (g->nodes)
        mesh_api_free(c, g->nodes, g->capacity * sizeof *g->nodes);
    if (g->outputs)
        mesh_api_free(c, g->outputs, g->noutputs * sizeof *g->outputs);
    mesh_api_free(c, g, sizeof *g);
    c->handles--;
}

/* One-shot calls build a graph through these same operations. Keep legacy
 * edits independent of the v2 scope and phase bookkeeping. */
static MeshApiStatus begin_edit(MeshContext *ctx)
{
    if (!mesh_api_v2(ctx)) {
        mesh_api_clear_diagnostic(ctx);
        return MESH_OK;
    }
    mesh_api_work_enter(ctx);
    mesh_api_work_phase(ctx, UINT32_MAX, "graph");
    return mesh_api_charge(ctx, 1);
}

static MeshApiStatus finish_edit(MeshContext *ctx, MeshApiStatus status)
{
    status = mesh_plan_finish(ctx, status);
    return mesh_api_v2(ctx) ? mesh_api_work_leave(ctx, status) : status;
}

MeshApiStatus mesh_graph_create(MeshContext *c, MeshGraph **out)
{
    MeshApiStatus status = begin_edit(c);
    if (status == MESH_OK)
        status = mesh_graph_create_impl(c, out);
    return finish_edit(c, status);
}

MeshApiStatus mesh_graph_input(MeshGraph *g, size_t slot, MeshNodeId *out)
{
    MeshContext *c = g ? g->ctx : NULL;
    MeshApiStatus status = begin_edit(c);
    if (status == MESH_OK)
        status = mesh_graph_input_impl(g, slot, out);
    return finish_edit(c, status);
}

MeshApiStatus mesh_graph_add(MeshGraph *g, const MeshRequest *r, const MeshNodeId *in, size_t n,
                             MeshNodeId *out)
{
    MeshContext *c = g ? g->ctx : NULL;
    MeshApiStatus status = begin_edit(c);
    if (status == MESH_OK)
        status = mesh_graph_add_impl(g, r, in, n, out);
    return finish_edit(c, status);
}

MeshApiStatus mesh_graph_set_outputs(MeshGraph *g, const MeshNodeId *out, size_t n)
{
    MeshContext *c = g ? g->ctx : NULL;
    MeshApiStatus status = begin_edit(c);
    if (status == MESH_OK)
        status = mesh_graph_set_outputs_impl(g, out, n);
    return finish_edit(c, status);
}
