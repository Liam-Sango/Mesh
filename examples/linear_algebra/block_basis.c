/* Solve in a verified block basis and compare with fraction-free elimination. */
#include "../common/example.h"

#include <mesh/formats/blocks.h>
#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *blocks = NULL, *dense = NULL, *rhs = NULL, *solution = NULL, *determinant = NULL;
    const uint32_t one = 1, two = 2, four = 4, ten = 10, twelve = 12;
    const MeshNumberInput z = {0}, a = EX_NUMBER(one), b = EX_NUMBER(two);
    const MeshNumberInput negative = {.numerator = {-1, 1, &one}};
    /* V is the inverse of U. The change of basis gives a 2-by-2 block
     * [[2,1],[1,2]] and an independent scalar 4. */
    const MeshNumberInput matrix[] = {b, a, b, a, b, negative, z, z, EX_NUMBER(four)};
    const MeshNumberInput u[] = {a, z, a, z, a, z, z, z, a};
    const MeshNumberInput v[] = {a, z, negative, z, a, z, z, z, a};
    const size_t boundaries[] = {0, 2, 3};
    const MeshBlocksInput block_input = {3, matrix, u, v, 9, boundaries, 3};
    const MeshBareissInput dense_input = {3, matrix, 9};
    const MeshNumberInput load[] = {EX_NUMBER(ten), b, EX_NUMBER(twelve)};
    const MeshNumericVectorInput rhs_input = {MESH_DOMAIN_Q, 3, NULL, load};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.blocks@1", &block_input, sizeof block_input, &blocks));
    EX_TRY(mesh_value_import(ctx, "linear.bareiss@1", &dense_input, sizeof dense_input, &dense));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &rhs_input, sizeof rhs_input, &rhs));

    const MeshValue *const methods[] = {blocks, dense};
    const char *const expected[] = {"1", "2", "3"};
    for (size_t method = 0; method < 2; ++method) {
        EX_TRY(example_call(ctx, "linear.solve", NULL, 0,
                            (const MeshValue *[]){methods[method], rhs}, 2, &solution));
        /* In the original coordinates A(1,2,3) = (10,2,12). */
        for (uint64_t i = 0; i < 3; ++i)
            EX_TRY(example_expect_entry(ctx, solution, i, expected[i]));
        EX_TRY(example_call(ctx, "linear.determinant", NULL, 0, &methods[method], 1, &determinant));
        EX_TRY(example_expect_text(ctx, determinant, "12"));
        mesh_value_release(determinant);
        determinant = NULL;
        mesh_value_release(solution);
        solution = NULL;
    }
    puts("The verified block system and the fraction-free system both give x=(1,2,3) and determinant 12.");

cleanup:
    mesh_value_release(determinant);
    mesh_value_release(solution);
    mesh_value_release(rhs);
    mesh_value_release(dense);
    mesh_value_release(blocks);
    return example_finish(ctx, status);
}
