/* Combine two compact families of optional equipment with a shared item order. */
#include "../common/example.h"

#include <mesh/formats/diagrams.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *standard = NULL, *compact = NULL, *combined = NULL, *common = NULL;
    MeshValue *number = NULL, *rows = NULL;
    MeshBlob listing = {0};
    const uint64_t items[] = {10, 20, 30};
    /* IDs 0 and 1 denote the empty family and the family containing only {}.
     * Each subsequent node skips or includes its item. Skipped axes are absent. */
    const MeshBddNode standard_nodes[] = {{2, 1, 1}, {0, 2, 2}};
    const MeshBddNode compact_nodes[] = {{2, 1, 1}, {1, 2, 1}, {0, 3, 1}};
    const MeshZddInput standard_input = {3, 2, 3, items, standard_nodes};
    const MeshZddInput compact_input = {3, 3, 4, items, compact_nodes};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "set.zdd@1", &standard_input, sizeof standard_input, &standard));
    EX_TRY(mesh_value_import(ctx, "set.zdd@1", &compact_input, sizeof compact_input, &compact));
    const MeshValue *const families[] = {standard, compact};
    EX_TRY(example_call(ctx, "set.union", NULL, 0, families, 2, &combined));
    EX_TRY(example_call(ctx, "set.intersection", NULL, 0, families, 2, &common));
    EX_TRY(example_call(ctx, "set.count", NULL, 0, (const MeshValue *[]){common}, 1, &number));
    EX_TRY(example_expect_text(ctx, number, "3"));

    /* Allow all 2^3 subsets so an unexpected sixth set cannot be truncated. */
    const MeshAttr limit = {.key = "limit", .kind = MESH_ATTR_U64, .as.u64 = 8};
    EX_TRY(example_call(ctx, "set.enumerate", &limit, 1, (const MeshValue *[]){combined}, 1, &rows));
    EX_TRY(mesh_value_export(ctx, rows, "array/row-major-u64", NULL, 0, &listing));
    /* Standard allows any subset of {10,30}, compact allows at most one item. */
    const uint64_t expected[] = {5, 0, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1};
    EX_CHECK(listing.size == sizeof expected && memcmp(listing.data, expected, sizeof expected) == 0);
    puts("Five equipment sets are allowed by either plan, including three allowed by both.");

cleanup:
    mesh_blob_release(ctx, &listing);
    mesh_value_release(rows);
    mesh_value_release(number);
    mesh_value_release(common);
    mesh_value_release(combined);
    mesh_value_release(compact);
    mesh_value_release(standard);
    return example_finish(ctx, status);
}
