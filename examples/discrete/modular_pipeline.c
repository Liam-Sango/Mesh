/* Compose two fixed-width counter transformations and measure agreement
 * with a reference using compact counts (S01 and S08). */
#include "../common/example.h"
#include <mesh/families/integer_logic.h>

int main(void)
{
    const MeshIntegerAffine stages[] = {{3, 0}, {3, 1}, {5, 5}};
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 8}};
    const uint64_t space = UINT64_C(1) << width.as.u64;
    const uint64_t mask = space - 1;
    uint64_t direct_agree = 0;
    for (uint64_t x = 0; x < space; ++x)
        direct_agree += ((3 * (3 * x) + 1) & mask) == ((5 * x + 5) & mask);

    MeshContext *ctx = NULL;
    MeshValue *legacy[3] = {NULL}, *maps[3] = {NULL};
    MeshValue *pipeline = NULL, *comparison = NULL, *agree = NULL, *differ = NULL;
    MeshValue *witness = NULL, *total = NULL;
    MeshApiStatus status;
    int64_t actual_agree, actual_differ, checked_size, counterexample;
    EX_TRY(mesh_context_create(NULL, &ctx));
    for (size_t i = 0; i < 3; ++i) {
        EX_TRY(mesh_value_import(ctx, "legacy.integer_affine@1", &stages[i], sizeof stages[i], &legacy[i]));
        EX_TRY(example_call(ctx, "convert.modular_affine", &width, 1, (const MeshValue *[]){legacy[i]}, 1, &maps[i]));
    }
    /* Composition takes the outer map first. Width is stored in both operands. */
    EX_TRY(example_call(ctx, "map.compose", NULL, 0, (const MeshValue *[]){maps[1], maps[0]}, 2, &pipeline));
    EX_TRY(example_call(ctx, "map.compare", NULL, 0, (const MeshValue *[]){pipeline, maps[2]}, 2, &comparison));
    EX_TRY(mesh_tuple_get(ctx, comparison, 0, &agree));
    EX_TRY(mesh_tuple_get(ctx, comparison, 1, &differ));
    EX_TRY(mesh_tuple_get(ctx, comparison, 2, &witness));
    EX_TRY(example_call(ctx, "count.add", NULL, 0, (const MeshValue *[]){agree, differ}, 2, &total));
    /* Small results fit i64. The same operations on wide counters keep the counts symbolic. */
    EX_TRY(mesh_value_get_i64(ctx, agree, &actual_agree));
    EX_TRY(mesh_value_get_i64(ctx, differ, &actual_differ));
    EX_TRY(mesh_value_get_i64(ctx, total, &checked_size));
    EX_TRY(mesh_value_get_i64(ctx, witness, &counterexample));
    EX_CHECK(actual_agree == (int64_t)direct_agree && actual_differ == (int64_t)(space - direct_agree));
    EX_CHECK(checked_size == (int64_t)space);
    EX_CHECK(counterexample >= 0 && (uint64_t)counterexample < space);
    const uint64_t x = (uint64_t)counterexample;
    EX_CHECK(((3 * (3 * x) + 1) & mask) != ((5 * x + 5) & mask));
    printf("Agreement on %" PRId64 " of %" PRId64 " inputs. First checked counterexample: %" PRId64 ".\n",
           actual_agree, checked_size, counterexample);

cleanup:
    mesh_value_release(total);
    mesh_value_release(witness);
    mesh_value_release(differ);
    mesh_value_release(agree);
    mesh_value_release(comparison);
    mesh_value_release(pipeline);
    for (size_t i = 0; i < 3; ++i) {
        mesh_value_release(maps[i]);
        mesh_value_release(legacy[i]);
    }
    return example_finish(ctx, status);
}
