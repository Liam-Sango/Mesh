/* Apply a two-site operator through both Kronecker/CP and MPO/TT routes.
 * Check x^T A x exactly and the Rayleigh quotient (x^T A x)/(x^T x) by enclosure. */
#include "../common/example.h"
#include <mesh/families/linear_algebra.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>

int main(void)
{
    const uint64_t axes[] = {10, 20}, arities[] = {2, 2};
    const int64_t local_vector[] = {1, 2, 2, 1};
    /* A is the sum A0 (tensor) I + I (tensor) A1, in term/axis order. */
    const int64_t matrices[] = {2, 1, 1, 3, 1, 0, 0, 1, 1, 0, 0, 1, 1, -1, -1, 2};
    const MeshCpI64Input product = {axes, arities, 2, 1, local_vector, 4};
    const MeshKroneckerI64Input matrix = {axes, axes, arities, arities, 2, 2, matrices, 16};
    const MeshLinearAxisGroup local[] = {{1, {1, 2}, {2, 3}, 1}, {1, {2, 1}, {1, 2}, -1}};
    const MeshLinearModel model = {local, 2};

    /* Form the four entries of the product vector and apply the dense operator. */
    int64_t state[4];
    int64_t norm_squared = 0, energy = 0;
    for (size_t i = 0; i < 4; ++i) {
        state[i] = local_vector[i / 2] * local_vector[2 + i % 2];
        norm_squared += state[i] * state[i];
    }
    for (size_t i = 0; i < 4; ++i) {
        for (size_t j = 0; j < 4; ++j) {
            const int64_t element = matrices[(i / 2) * 2 + j / 2] * (i % 2 == j % 2) +
                                    matrices[12 + (i % 2) * 2 + j % 2] * (i / 2 == j / 2);
            energy += state[i] * element * state[j];
        }
    }

    MeshContext *ctx = NULL;
    MeshValue *cp = NULL, *kronecker = NULL, *cp_image = NULL, *cp_energy = NULL;
    MeshValue *tt = NULL, *mpo = NULL, *tt_image = NULL, *tt_energy = NULL;
    MeshValue *legacy = NULL, *rayleigh = NULL;
    MeshInterval bounds;
    int64_t cp_dot, tt_dot;
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;
    const MeshRequest quotient = {.operation_id = "linear.rayleigh"};
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "function.cp@1/i64-input", &product, sizeof product, &cp));
    EX_TRY(mesh_value_import(ctx, "linear.kronecker_sum@1", &matrix, sizeof matrix, &kronecker));
    EX_TRY(example_call(ctx, "linear.apply", NULL, 0, (const MeshValue *[]){kronecker, cp}, 2, &cp_image));
    EX_TRY(example_call(ctx, "function.contract", NULL, 0, (const MeshValue *[]){cp, cp_image}, 2, &cp_energy));
    EX_TRY(example_call(ctx, "convert.tt", NULL, 0, (const MeshValue *[]){cp}, 1, &tt));
    EX_TRY(example_call(ctx, "convert.mpo", NULL, 0, (const MeshValue *[]){kronecker}, 1, &mpo));
    EX_TRY(example_call(ctx, "linear.apply", NULL, 0, (const MeshValue *[]){mpo, tt}, 2, &tt_image));
    EX_TRY(example_call(ctx, "function.contract", NULL, 0, (const MeshValue *[]){tt, tt_image}, 2, &tt_energy));
    EX_TRY(mesh_value_get_i64(ctx, cp_energy, &cp_dot));
    EX_TRY(mesh_value_get_i64(ctx, tt_energy, &tt_dot));
    EX_CHECK(cp_dot == energy && tt_dot == energy);

    EX_TRY(mesh_value_import(ctx, "legacy.linear_groups@1", &model, sizeof model, &legacy));
    EX_TRY(mesh_call(ctx, &quotient, (const MeshValue *[]){legacy}, 1, &enclosed, &rayleigh));
    EX_TRY(mesh_value_get_interval(ctx, rayleigh, &bounds));
    const double expected = (double)energy / (double)norm_squared;
    EX_CHECK(bounds.lower <= expected && expected <= bounds.upper);
    printf("Both contractions give %" PRId64 ". The Rayleigh enclosure contains %" PRId64 "/%" PRId64 ".\n",
           energy, energy, norm_squared);

cleanup:
    mesh_value_release(rayleigh);
    mesh_value_release(legacy);
    mesh_value_release(tt_energy);
    mesh_value_release(tt_image);
    mesh_value_release(mpo);
    mesh_value_release(tt);
    mesh_value_release(cp_energy);
    mesh_value_release(cp_image);
    mesh_value_release(kronecker);
    mesh_value_release(cp);
    return example_finish(ctx, status);
}
