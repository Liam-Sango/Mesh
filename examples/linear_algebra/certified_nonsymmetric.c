/* Certify a trial solution and solve a nonsymmetric system with restarted GMRES. */
#include "../common/example.h"

#include <mesh/formats/inverse.h>
#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *system = NULL, *rhs = NULL, *proposal = NULL, *certificate = NULL, *solution = NULL;
    const size_t rows[] = {0, 2, 3}, columns[] = {0, 1, 1};
    const size_t diag_rows[] = {0, 1, 2}, diag_cols[] = {0, 1};
    const uint32_t one = 1, three = 3;
    const MeshNumberInput third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput a[] = {EX_NUMBER(three), EX_NUMBER(one), EX_NUMBER(three)};
    const MeshNumberInput m[] = {third, third};
    const MeshInverseInput pair = {
        {MESH_DOMAIN_Q, 2, 2, 3, rows, columns, 3, 3, a, 3},
        {MESH_DOMAIN_Q, 2, 2, 2, diag_rows, diag_cols, 3, 2, m, 2},
    };
    const MeshNumberInput load[] = {{.numerator = {0}}, EX_NUMBER(one)};
    const MeshNumberInput trial[] = {{.numerator = {0}}, third};
    const MeshNumericVectorInput rhs_input = {MESH_DOMAIN_Q, 2, NULL, load};
    const MeshNumericVectorInput proposal_input = {MESH_DOMAIN_Q, 2, NULL, trial};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.inverse@1", &pair, sizeof pair, &system));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &rhs_input, sizeof rhs_input, &rhs));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &proposal_input, sizeof proposal_input, &proposal));
    EX_TRY(example_call(ctx, "linear.certify_inverse", NULL, 0,
                        (const MeshValue *[]){system, rhs, proposal}, 3, &certificate));
    /* With M=I/3, ||I-MA||∞=1/3 and ||M(b-Ax)||∞=1/9. The bound is 1/6. */
    EX_TRY(example_expect_entry(ctx, certificate, 2, "1/3"));
    EX_TRY(example_expect_entry(ctx, certificate, 3, "1/3"));
    EX_TRY(example_expect_entry(ctx, certificate, 4, "1/6"));

    const MeshAttr options[] = {
        {.key = "restart", .kind = MESH_ATTR_U64, .as.u64 = 2},
        {.key = "cycles", .kind = MESH_ATTR_U64, .as.u64 = 1},
        {.key = "reorthogonalize", .kind = MESH_ATTR_U64, .as.u64 = 1},
    };
    EX_TRY(example_call(ctx, "linear.gmres", options, 3, (const MeshValue *[]){system, rhs}, 2, &solution));
    /* Back-substitution in [[3,1],[0,3]] independently gives (-1/9,1/3). */
    const char *const expected[] = {"-1/9", "1/3", "0", "1/3", "0"};
    for (uint64_t i = 0; i < 5; ++i)
        EX_TRY(example_expect_entry(ctx, solution, i, expected[i]));
    puts("The trial solution has certified error at most 1/6. GMRES reaches (-1/9,1/3) with zero residual.");

cleanup:
    mesh_value_release(solution);
    mesh_value_release(certificate);
    mesh_value_release(proposal);
    mesh_value_release(rhs);
    mesh_value_release(system);
    return example_finish(ctx, status);
}
