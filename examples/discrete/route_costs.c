/* Find the lowest cost through a weighted DAG (S35) and a minimum-hop
 * path through the same graph's unweighted adjacency (S36). */
#include "../common/example.h"
#include <mesh/formats/process.h>
#include <mesh/formats/structured_discrete.h>

int main(void)
{
    const MeshDagEdge edges[] = {{0, 1, 2}, {0, 3, 9}, {1, 2, 3}, {2, 3, 2}};
    const MeshDagInput weighted = {4, 4, 0, 3, edges};
    const size_t offsets[] = {0, 2, 3, 4, 4}, destinations[] = {1, 3, 2, 3};
    const MeshGraphCsrInput adjacency = {4, 4, offsets, destinations};
    const MeshAttr endpoints[] = {{"source", MESH_ATTR_U64, {.u64 = 0}}, {"target", MESH_ATTR_U64, {.u64 = 3}}};

    MeshContext *ctx = NULL;
    MeshValue *dag = NULL, *csr = NULL, *shortest = NULL, *distance = NULL, *path = NULL, *hops = NULL;
    MeshBlob weighted_path = {0}, hop_path = {0};
    int64_t actual;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "graph.dag@1", &weighted, sizeof weighted, &dag));
    EX_TRY(mesh_value_import(ctx, "graph.csr@1", &adjacency, sizeof adjacency, &csr));
    EX_TRY(example_call(ctx, "graph.shortest_path", NULL, 0, (const MeshValue *[]){dag}, 1, &shortest));
    EX_TRY(example_call(ctx, "graph.witness_path", endpoints, 2, (const MeshValue *[]){csr}, 1, &hops));
    EX_TRY(mesh_tuple_get(ctx, shortest, 0, &distance));
    EX_TRY(mesh_tuple_get(ctx, shortest, 1, &path));
    EX_TRY(mesh_value_get_i64(ctx, distance, &actual));
    EX_TRY(mesh_value_export(ctx, path, "array/row-major-u64", NULL, 0, &weighted_path));
    EX_TRY(mesh_value_export(ctx, hops, "array/row-major-u64", NULL, 0, &hop_path));

    /* The only available routes are 0->3 and 0->1->2->3. */
    const uint64_t cheapest[] = {0, 1, 2, 3}, fewest_hops[] = {0, 3};
    EX_CHECK(actual == edges[0].weight + edges[2].weight + edges[3].weight && actual < edges[1].weight);
    EX_CHECK(weighted_path.size == sizeof cheapest && memcmp(weighted_path.data, cheapest, sizeof cheapest) == 0);
    EX_CHECK(hop_path.size == sizeof fewest_hops && memcmp(hop_path.data, fewest_hops, sizeof fewest_hops) == 0);
    printf("Minimum cost %" PRId64 " via 0->1->2->3. Minimum hop count 1 via 0->3.\n", actual);

cleanup:
    mesh_blob_release(ctx, &hop_path);
    mesh_blob_release(ctx, &weighted_path);
    mesh_value_release(hops);
    mesh_value_release(path);
    mesh_value_release(distance);
    mesh_value_release(shortest);
    mesh_value_release(csr);
    mesh_value_release(dag);
    return example_finish(ctx, status);
}
