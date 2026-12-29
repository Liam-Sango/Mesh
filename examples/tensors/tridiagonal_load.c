/* Solve a three-site load problem from band storage (S22), then apply the
 * same matrix in sparse row storage (S21) to check the exact residual. */
#include "../common/example.h"
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>

int main(void)
{
    const uint32_t one = 1, two = 2, four = 4, five = 5;
    const MeshNumberInput zero = {0}, minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput bands[] = {zero, EX_NUMBER(four), minus_one,
                                     minus_one, EX_NUMBER(four), minus_one,
                                     minus_one, EX_NUMBER(four), zero};
    const MeshNumberInput entries[] = {EX_NUMBER(four), minus_one, minus_one, EX_NUMBER(four),
                                       minus_one, minus_one, EX_NUMBER(four)};
    const size_t offsets[] = {0, 2, 5, 7}, columns[] = {0, 1, 0, 1, 2, 1, 2};
    const MeshNumberInput loads[] = {EX_NUMBER(one), EX_NUMBER(two), EX_NUMBER(five)};
    const MeshBandedInput banded = {MESH_DOMAIN_Q, 3, 1, 1, bands, 9};
    const MeshCsrInput sparse = {MESH_DOMAIN_Q, 3, 3, 7, offsets, columns, 4, 7, entries, 7};
    const MeshNumericVectorInput load = {MESH_DOMAIN_Q, 3, NULL, loads};

    MeshContext *ctx = NULL;
    MeshValue *band = NULL, *csr = NULL, *rhs = NULL, *solution = NULL, *recomputed = NULL;
    MeshApiStatus status;
    MeshConfig config = mesh_config_default();
    /* Allow for worst-case rational growth during elimination. */
    config.budget.work_units = 2000000000;
    EX_TRY(mesh_context_create(&config, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.banded@1", &banded, sizeof banded, &band));
    EX_TRY(mesh_value_import(ctx, "linear.csr@1", &sparse, sizeof sparse, &csr));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &load, sizeof load, &rhs));
    EX_TRY(example_call(ctx, "linear.solve_tridiagonal", NULL, 0, (const MeshValue *[]){band, rhs}, 2, &solution));
    EX_TRY(example_call(ctx, "linear.apply", NULL, 0, (const MeshValue *[]){csr, solution}, 2, &recomputed));
    const char *const exact_solution[] = {"1/2", "1", "3/2"};
    const char *const expected_load[] = {"1", "2", "5"};
    for (uint64_t i = 0; i < 3; ++i) {
        EX_TRY(example_expect_entry(ctx, solution, i, exact_solution[i]));
        EX_TRY(example_expect_entry(ctx, recomputed, i, expected_load[i]));
    }
    puts("Solution = (1/2, 1, 3/2). Sparse application recovers the load (1, 2, 5).");

cleanup:
    mesh_value_release(recomputed);
    mesh_value_release(solution);
    mesh_value_release(rhs);
    mesh_value_release(csr);
    mesh_value_release(band);
    return example_finish(ctx, status);
}
