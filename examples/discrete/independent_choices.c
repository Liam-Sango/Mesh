/* Three equipment slots each have four options. Intersect two availability
 * criteria and compute a weighted count for the surviving configurations. */
#include "../common/example.h"
#include <mesh/formats/discrete.h>
#include <mesh/formats/separated.h>

int main(void)
{
    const uint64_t slots[] = {10, 11, 12}, arities[] = {4, 4, 4};
    const size_t offsets[] = {0, 3, 6, 9};
    const uint64_t stocked[] = {0, 1, 2, 0, 1, 2, 0, 1, 2};
    const uint64_t rated[] = {0, 2, 3, 0, 2, 3, 0, 2, 3};
    const MeshProductSetInput in_stock = {3, slots, arities, offsets, stocked};
    const MeshProductSetInput meets_rating = {3, slots, arities, offsets, rated};
    const MeshAxisGroup group = {.id_base = 10, .count = 3, .arity = 4};
    /* Each slot admits options 0 and 2 with multiplicities 2 and 3. */
    const int64_t choices[] = {2, 0, 3, 0};
    const MeshGroupedProductI64Input multiplicity = {&group, 1, choices, 4};

    MeshContext *ctx = NULL;
    MeshValue *stock = NULL, *rating = NULL, *eligible = NULL, *count = NULL;
    MeshValue *indicator = NULL, *grouped = NULL, *weighted = NULL, *point_value = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "set.product@1", &in_stock, sizeof in_stock, &stock));
    EX_TRY(mesh_value_import(ctx, "set.product@1", &meets_rating, sizeof meets_rating, &rating));
    EX_TRY(mesh_value_import(ctx, "function.grouped_product@1", &multiplicity, sizeof multiplicity, &grouped));
    EX_TRY(example_call(ctx, "set.intersect", NULL, 0, (const MeshValue *[]){stock, rating}, 2, &eligible));
    EX_TRY(example_call(ctx, "set.count", NULL, 0, (const MeshValue *[]){eligible}, 1, &count));
    EX_TRY(example_call(ctx, "convert.indicator", NULL, 0, (const MeshValue *[]){eligible}, 1, &indicator));
    EX_TRY(example_call(ctx, "function.sum", NULL, 0, (const MeshValue *[]){grouped}, 1, &weighted));

    int64_t direct_count = 0, direct_weight = 0, observed_count, observed_weight;
    for (uint64_t assignment = 0; assignment < 64; ++assignment) {
        const uint64_t point[] = {assignment / 16, (assignment / 4) % 4, assignment % 4};
        const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 3}}};
        const bool allowed = (point[0] % 2 == 0) && (point[1] % 2 == 0) && (point[2] % 2 == 0);
        direct_count += allowed;
        if (allowed)
            direct_weight += choices[point[0]] * choices[point[1]] * choices[point[2]];
        EX_TRY(example_call(ctx, "function.evaluate", &at, 1, (const MeshValue *[]){indicator}, 1, &point_value));
        int64_t actual;
        EX_TRY(mesh_value_get_i64(ctx, point_value, &actual));
        EX_CHECK(actual == allowed);
        mesh_value_release(point_value);
        point_value = NULL;
    }
    EX_TRY(mesh_value_get_i64(ctx, count, &observed_count));
    EX_TRY(mesh_value_get_i64(ctx, weighted, &observed_weight));
    EX_CHECK(observed_count == direct_count && observed_weight == direct_weight);
    printf("%" PRId64 " eligible option combinations represent %" PRId64 " individual configurations.\n",
           observed_count, observed_weight);

cleanup:
    mesh_value_release(point_value);
    mesh_value_release(weighted);
    mesh_value_release(grouped);
    mesh_value_release(indicator);
    mesh_value_release(count);
    mesh_value_release(eligible);
    mesh_value_release(rating);
    mesh_value_release(stock);
    return example_finish(ctx, status);
}
