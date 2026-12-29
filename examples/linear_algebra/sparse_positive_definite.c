/* Analyze a sparse elimination order, use its factor, and check a CG report. */
#include "../common/example.h"

#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *matrix = NULL, *rhs = NULL, *pattern = NULL, *fill = NULL, *factor = NULL;
    MeshValue *direct = NULL, *iterative = NULL;
    const size_t offsets[] = {0, 2, 5, 7}, columns[] = {0, 1, 0, 1, 2, 1, 2};
    const uint32_t one = 1, two = 2, three = 3, four = 4, seven = 7;
    const MeshNumberInput minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput entries[] = {
        EX_NUMBER(four), minus_one, minus_one, EX_NUMBER(four), minus_one, minus_one, EX_NUMBER(three),
    };
    const MeshCsrInput system = {MESH_DOMAIN_Q, 3, 3, 7, offsets, columns, 4, 7, entries, 7};
    const MeshNumberInput load[] = {EX_NUMBER(two), EX_NUMBER(four), EX_NUMBER(seven)};
    const MeshNumericVectorInput rhs_input = {MESH_DOMAIN_Q, 3, NULL, load};
    const uint64_t center_first[] = {1, 0, 2};
    const MeshAttr order = {.key = "order", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {center_first, 3}};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.csr@1", &system, sizeof system, &matrix));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &rhs_input, sizeof rhs_input, &rhs));
    EX_TRY(example_call(ctx, "linear.elimination_pattern", &order, 1,
                        (const MeshValue *[]){matrix}, 1, &pattern));
    EX_TRY(example_call(ctx, "linear.describe_pattern", NULL, 0, (const MeshValue *[]){pattern}, 1, &fill));
    /* Eliminating the center vertex joins the two endpoints, adding one fill entry. */
    EX_TRY(example_expect_entry(ctx, fill, 2, "1"));
    EX_TRY(example_expect_entry(ctx, fill, 3, "2"));
    EX_TRY(example_call(ctx, "linear.ldlt", NULL, 0,
                        (const MeshValue *[]){matrix, pattern}, 2, &factor));
    EX_TRY(example_call(ctx, "linear.solve", NULL, 0, (const MeshValue *[]){factor, rhs}, 2, &direct));

    const MeshAttr cg[] = {
        {.key = "iterations", .kind = MESH_ATTR_U64, .as.u64 = 3},
        {.key = "jacobi", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    EX_TRY(example_call(ctx, "linear.cg", cg, 2, (const MeshValue *[]){matrix, rhs}, 2, &iterative));
    /* A(1,2,3) = (2,4,7). The remaining report entries are residual,
     * diagonal dominance margin, and the certified infinity error bound. */
    const char *const want[] = {"1", "2", "3", "0", "2", "0"};
    for (uint64_t i = 0; i < 3; ++i)
        EX_TRY(example_expect_entry(ctx, direct, i, want[i]));
    for (uint64_t i = 0; i < 6; ++i)
        EX_TRY(example_expect_entry(ctx, iterative, i, want[i]));
    puts("Center-first elimination adds one fill entry. LDLᵀ and CG both recover (1,2,3).");

cleanup:
    mesh_value_release(iterative);
    mesh_value_release(direct);
    mesh_value_release(factor);
    mesh_value_release(fill);
    mesh_value_release(pattern);
    mesh_value_release(rhs);
    mesh_value_release(matrix);
    return example_finish(ctx, status);
}
