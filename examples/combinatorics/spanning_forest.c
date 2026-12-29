#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Four sites, with five candidate links in input order. The first
     * three make a triangle. Both ways to connect site 3 carry a cost. */
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, eight = 8;
    const MeshNumberInput zero = {0};
    const MeshNumberInput edges[] = {
        EX_NUMBER(four),                                        /* vertex count */
        zero, EX_NUMBER(one),                                   /* 0--1 */
        EX_NUMBER(one), EX_NUMBER(two),                          /* 1--2 */
        EX_NUMBER(two), zero,                                    /* 2--0 */
        EX_NUMBER(two), EX_NUMBER(three),                        /* 2--3 */
        zero, EX_NUMBER(three)                                   /* 0--3 */
    };
    const MeshNumberInput gains[] = {
        EX_NUMBER(five), EX_NUMBER(four), EX_NUMBER(eight),
        {.numerator = {-1, 1, &two}}, {.numerator = {-1, 1, &five}}
    };
    const MeshNumericVectorInput graph_input = {MESH_DOMAIN_Q, 11, NULL, edges};
    const MeshNumericVectorInput weight_input = {MESH_DOMAIN_Q, 5, NULL, gains};
    const MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 3}};
    MeshContext *ctx = NULL;
    MeshValue *graph = NULL, *weights = NULL, *forest = NULL, *tree = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &graph_input, sizeof graph_input, &graph));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &weight_input, sizeof weight_input, &weights));
    const MeshValue *query[] = {graph, weights};
    EX_TRY(example_call(ctx, "matroid.graphic_independent", &rank, 1, query, 2, &forest));
    EX_TRY(example_call(ctx, "matroid.graphic_basis", &rank, 1, query, 2, &tree));

    /* The two highest triangle gains give 13. The spanning tree
     * also chooses the cheaper attachment to site 3, for a total of 11. */
    const char *expected_forest[] = {"1", "0", "1", "0", "0"};
    const char *expected_tree[] = {"1", "0", "1", "1", "0"};
    for (size_t i = 0; i < sizeof expected_forest / sizeof expected_forest[0]; ++i) {
        EX_TRY(example_expect_entry(ctx, forest, i, expected_forest[i]));
        EX_TRY(example_expect_entry(ctx, tree, i, expected_tree[i]));
    }
    puts("The best forest has gain 13. Connecting all four sites gives a best spanning tree of gain 11.");

cleanup:
    mesh_value_release(tree);
    mesh_value_release(forest);
    mesh_value_release(weights);
    mesh_value_release(graph);
    return example_finish(ctx, status);
}
