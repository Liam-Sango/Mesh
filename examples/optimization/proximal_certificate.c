#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Minimize (x-8)^2/2 over x <= 2. Here f is zero on a left
     * ray, and the penalty parameter is one. The piece fields are
     * [first, left_ray, lo, right_ray, hi, a, b, c]. */
    const uint32_t one = 1, two = 2, eight = 8;
    const MeshNumberInput zero = {0};
    const MeshNumberInput center_penalty[] = {EX_NUMBER(eight), EX_NUMBER(one)};
    const MeshNumberInput pieces[] = {
        EX_NUMBER(one), EX_NUMBER(one), zero, zero, EX_NUMBER(two), zero, zero, zero
    };
    /* The same objective with its constant removed. Pack [H, c, A, b]. */
    const MeshNumberInput quadratic[] = {
        EX_NUMBER(one), {.numerator = {-1, 1, &eight}}, EX_NUMBER(one), EX_NUMBER(two)
    };
    const MeshNumericVectorInput data_input = {MESH_DOMAIN_Q, 2, NULL, center_penalty};
    const MeshNumericVectorInput pieces_input = {MESH_DOMAIN_Q, 8, NULL, pieces};
    const MeshNumericVectorInput quadratic_input = {MESH_DOMAIN_Q, 4, NULL, quadratic};
    const MeshAttr variables = {"variables", MESH_ATTR_U64, {.u64 = 1}};
    MeshContext *ctx = NULL;
    MeshValue *data = NULL, *function = NULL, *problem = NULL, *witness = NULL, *optimal_value = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &data_input, sizeof data_input, &data));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &pieces_input, sizeof pieces_input, &function));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &quadratic_input, sizeof quadratic_input, &problem));
    EX_TRY(example_call(ctx, "proximal.solve", NULL, 0, (const MeshValue *[]){data, function}, 2, &witness));
    /* For the upper bound x <= 2, the returned normal subgradient
     * is already the nonnegative KKT multiplier. */
    EX_TRY(example_call(ctx, "quadratic.optimality", &variables, 1,
                        (const MeshValue *[]){problem, witness}, 2, &optimal_value));

    /* Clipping 8 at the bound gives x=2. Stationarity then gives
     * lambda=8-2=6 and the constant-shifted objective is 2-16=-14. */
    EX_TRY(example_expect_entry(ctx, witness, 0, "2"));
    EX_TRY(example_expect_entry(ctx, witness, 1, "6"));
    EX_TRY(example_expect_text(ctx, optimal_value, "-14"));
    puts("The proximal solution is 2 with multiplier 6. The certified shifted minimum is -14.");

cleanup:
    mesh_value_release(optimal_value);
    mesh_value_release(witness);
    mesh_value_release(problem);
    mesh_value_release(function);
    mesh_value_release(data);
    return example_finish(ctx, status);
}
