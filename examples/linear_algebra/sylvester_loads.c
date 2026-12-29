/* Reuse checked eigensystems for two exact Sylvester right-hand sides. */
#include "../common/example.h"

#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *left_input = NULL, *right_input = NULL, *a = NULL, *b = NULL;
    MeshValue *load = NULL, *solution = NULL;
    const uint32_t one = 1, two = 2, three = 3, four = 4, five = 5, seven = 7, thirteen = 13;
    const MeshNumberInput z = {0}, u = EX_NUMBER(one), v = EX_NUMBER(two);
    const MeshNumberInput minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput minus_two = {.numerator = {-1, 1, &two}};
    const MeshNumberInput left[] = {
        u, u, z, v,          /* A */
        u, u, z, u,          /* eigenvectors as columns */
        u, minus_one, z, u,  /* inverse basis */
        u, v,               /* eigenvalues */
    };
    const MeshNumberInput right[] = {
        EX_NUMBER(three), z, minus_two, EX_NUMBER(five),
        u, z, u, u,
        u, z, minus_one, u,
        EX_NUMBER(three), EX_NUMBER(five),
    };
    const MeshNumericVectorInput left_data = {MESH_DOMAIN_Q, 14, NULL, left};
    const MeshNumericVectorInput right_data = {MESH_DOMAIN_Q, 14, NULL, right};
    const MeshAttr size = {.key = "size", .kind = MESH_ATTR_U64, .as.u64 = 2};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &left_data, sizeof left_data, &left_input));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &right_data, sizeof right_data, &right_input));
    EX_TRY(example_call(ctx, "sylvester.prepare", &size, 1, (const MeshValue *[]){left_input}, 1, &a));
    EX_TRY(example_call(ctx, "sylvester.prepare", &size, 1, (const MeshValue *[]){right_input}, 1, &b));

    /* Form the two independent references by substituting X=[[1,2],[0,1]]
     * and X=I into AX+XB=C. */
    const MeshNumberInput loads[][4] = {
        {z, EX_NUMBER(thirteen), minus_two, EX_NUMBER(seven)},
        {EX_NUMBER(four), u, minus_two, EX_NUMBER(seven)},
    };
    const char *const expected[][4] = {{"1", "2", "0", "1"}, {"1", "0", "0", "1"}};
    for (size_t i = 0; i < 2; ++i) {
        const MeshNumericVectorInput c = {MESH_DOMAIN_Q, 4, NULL, loads[i]};
        EX_TRY(mesh_value_import(ctx, "vector.number@1", &c, sizeof c, &load));
        EX_TRY(example_call(ctx, "sylvester.solve", NULL, 0,
                            (const MeshValue *[]){a, b, load}, 3, &solution));
        for (uint64_t j = 0; j < 4; ++j)
            EX_TRY(example_expect_entry(ctx, solution, j, expected[i][j]));
        mesh_value_release(solution);
        solution = NULL;
        mesh_value_release(load);
        load = NULL;
    }
    puts("Two Sylvester solves recover the prescribed shear and identity matrices.");

cleanup:
    mesh_value_release(solution);
    mesh_value_release(load);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(right_input);
    mesh_value_release(left_input);
    return example_finish(ctx, status);
}
