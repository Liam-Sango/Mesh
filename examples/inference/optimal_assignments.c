/* Compare cutset conditioning and bounded traceback on a triangle of costs. */
#include "../common/example.h"

#include <mesh/formats/inference.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *cut_tree = NULL, *full_tree = NULL, *minimum = NULL, *witness = NULL, *top = NULL;
    MeshBlob witness_row = {0}, ranked = {0};
    const uint64_t labels[] = {0, 1, 2};
    const size_t arities[] = {2, 2, 2}, xy[] = {0, 1}, yz[] = {1, 2}, xz[] = {0, 2};
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5;
    const MeshNumberInput zero = {0};
    const MeshNumberInput cost_xy[] = {EX_NUMBER(one), EX_NUMBER(four), EX_NUMBER(two), zero};
    const MeshNumberInput cost_yz[] = {EX_NUMBER(three), zero, EX_NUMBER(one), EX_NUMBER(two)};
    const MeshNumberInput cost_xz[] = {zero, EX_NUMBER(five), EX_NUMBER(four), EX_NUMBER(one)};
    const MeshInferenceFactor costs[] = {
        {0, 2, xy, 4, cost_xy, NULL}, {0, 2, yz, 4, cost_yz, NULL}, {0, 2, xz, 4, cost_xz, NULL},
    };
    const size_t cutset[] = {1}, xyz[] = {0, 1, 2};
    const MeshInferenceBag residual_bag = {0, 2, xz}, full_bag = {0, 3, xyz};
    const MeshInferenceInput conditioned = {
        MESH_DOMAIN_MINPLUS, 3, labels, arities, 1, &residual_bag, 3, costs, 1, cutset, 0,
    };
    const MeshInferenceInput unconditioned = {
        MESH_DOMAIN_MINPLUS, 3, labels, arities, 1, &full_bag, 3, costs, 0, NULL, 0,
    };

    EX_TRY(mesh_context_create(NULL, &ctx));
    /* The checked-tree selector validates on import. Conditioning enumerates y
     * outside the residual two-axis bag. */
    EX_TRY(mesh_value_import(ctx, "inference.tree@1", &conditioned, sizeof conditioned, &cut_tree));
    EX_TRY(example_call(ctx, "inference.condition", NULL, 0,
                        (const MeshValue *[]){cut_tree}, 1, &minimum));
    EX_TRY(example_expect_text(ctx, minimum, "3"));
    EX_TRY(example_call(ctx, "inference.witness", NULL, 0,
                        (const MeshValue *[]){cut_tree}, 1, &witness));
    EX_TRY(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &witness_row));
    uint64_t observed[5];
    EX_CHECK(witness_row.size == sizeof observed);
    memcpy(observed, witness_row.data, sizeof observed);
    /* Row layout is count, cost, x, y, z. Either tied minimizer is valid. */
    EX_CHECK(observed[0] == 1 && observed[1] == 3);
    EX_CHECK(observed[2] == 1 && observed[3] <= 1 && observed[4] == 1);

    EX_TRY(mesh_value_import(ctx, "inference.tree@1", &unconditioned, sizeof unconditioned, &full_tree));
    const MeshAttr k = {.key = "k", .kind = MESH_ATTR_U64, .as.u64 = 3};
    EX_TRY(example_call(ctx, "inference.topk", &k, 1, (const MeshValue *[]){full_tree}, 1, &top));
    EX_TRY(mesh_value_export(ctx, top, "array/row-major-u64", NULL, 0, &ranked));
    /* The eight costs in coordinate order are 4, 6, 5, 11, 9, 3, 5, 3. */
    const uint64_t expected[] = {3, 3, 1, 0, 1, 3, 1, 1, 1, 4, 0, 0, 0};
    EX_CHECK(ranked.size == sizeof expected && memcmp(ranked.data, expected, sizeof expected) == 0);
    puts("The best assignments are (1,0,1) and (1,1,1) at cost 3, followed by (0,0,0) at cost 4.");

cleanup:
    mesh_blob_release(ctx, &ranked);
    mesh_blob_release(ctx, &witness_row);
    mesh_value_release(top);
    mesh_value_release(witness);
    mesh_value_release(minimum);
    mesh_value_release(full_tree);
    mesh_value_release(cut_tree);
    return example_finish(ctx, status);
}
