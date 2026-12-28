#include "../harness/check.h"
#include <assert.h>
#include <stdint.h>

static void failed_creation(void)
{
    MeshContext *original = NULL;
    TEST_STATUS("valid context", mesh_context_create(NULL, &original), MESH_OK);
    MeshConfig config = mesh_config_default();
    assert(config.api_version == MESH_API_VERSION);
    config.api_version++;
    MeshContext *marker = original;
    TEST_STATUS("version mismatch", mesh_context_create(&config, &marker), MESH_INVALID);
    assert(marker == original);
    TEST_STATUS("original survives", mesh_context_destroy(original), MESH_OK);
}

/* A refused destruction must preserve the owner and its outstanding graph. */
static void live_graph(void)
{
    MeshContext *ctx = NULL;
    TEST_STATUS("create", mesh_context_create(NULL, &ctx), MESH_OK);
    const size_t baseline = mesh_context_usage(ctx).live_bytes;
    MeshGraph *graph = NULL;
    TEST_STATUS("graph", mesh_graph_create(ctx, &graph), MESH_OK);
    const size_t retained = mesh_context_usage(ctx).live_bytes;
    TEST_STATUS("outstanding graph", mesh_context_destroy(ctx), MESH_INVALID);
    const MeshDiagnostic diagnostic = mesh_context_diagnostic(ctx);
    assert(diagnostic.code == MESH_INVALID && diagnostic.node == UINT32_MAX);
    assert(mesh_context_usage(ctx).live_bytes == retained);
    MeshNodeId input;
    TEST_STATUS("reuse graph", mesh_graph_input(graph, 0, &input), MESH_OK);
    TEST_STATUS("publish input", mesh_graph_set_outputs(graph, &input, 1), MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_context_usage(ctx).live_bytes == baseline);
    TEST_STATUS("released graph", mesh_context_destroy(ctx), MESH_OK);
}

int main(void)
{
    failed_creation();
    live_graph();
    return 0;
}
