/* Eliminate two interiors and recover an interior value after solving the interface. */
#include "../common/example.h"

#include <mesh/formats/schur.h>
#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *system = NULL, *rhs = NULL, *reduced = NULL, *boundary = NULL, *interior = NULL;
    const size_t interior_sizes[] = {1, 1};
    const uint32_t one = 1, two = 2, four = 4, five = 5, ten = 10, eleven = 11;
    const MeshNumberInput a = EX_NUMBER(one), b = EX_NUMBER(two);
    const MeshNumberInput c = EX_NUMBER(four), d = EX_NUMBER(five);
    /* Boundary coefficient 5, then (A, C, D) for each independent interior. */
    const MeshNumberInput entries[] = {d, b, a, a, c, b, b};
    const MeshSchurInput arrow = {1, 2, interior_sizes, entries, 7};
    const MeshNumberInput load[] = {EX_NUMBER(eleven), d, EX_NUMBER(ten)};
    const MeshNumericVectorInput rhs_input = {MESH_DOMAIN_Q, 3, NULL, load};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.schur@1", &arrow, sizeof arrow, &system));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &rhs_input, sizeof rhs_input, &rhs));
    const MeshValue *const inputs[] = {system, rhs};
    EX_TRY(example_call(ctx, "linear.condense", NULL, 0, inputs, 2, &reduced));
    /* Substitution gives (5 - 1/2 - 1)y = 11 - 5/2 - 5. */
    EX_TRY(example_expect_entry(ctx, reduced, 0, "7/2"));
    EX_TRY(example_expect_entry(ctx, reduced, 1, "7/2"));
    EX_TRY(example_call(ctx, "linear.schur_solve", NULL, 0, inputs, 2, &boundary));
    EX_TRY(example_expect_entry(ctx, boundary, 0, "1"));
    for (uint64_t i = 0; i < 2; ++i) {
        const MeshAttr block = {.key = "block", .kind = MESH_ATTR_U64, .as.u64 = i};
        EX_TRY(example_call(ctx, "linear.schur_solve", &block, 1, inputs, 2, &interior));
        EX_TRY(example_expect_entry(ctx, interior, 0, "2"));
        mesh_value_release(interior);
        interior = NULL;
    }
    puts("The reduced equation is (7/2)y=7/2, giving boundary value 1 and interior values (2,2).");

cleanup:
    mesh_value_release(interior);
    mesh_value_release(boundary);
    mesh_value_release(reduced);
    mesh_value_release(rhs);
    mesh_value_release(system);
    return example_finish(ctx, status);
}
