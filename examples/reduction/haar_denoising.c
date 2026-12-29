#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Remove details of magnitude at most 2. The adjacent pair details
     * are -2 and -2, while the detail between the halves is -8. */
    const uint32_t one = 1, three = 3, five = 5, seven = 7;
    const MeshNumberInput data[] = {EX_NUMBER(one), EX_NUMBER(three), EX_NUMBER(five), EX_NUMBER(seven)};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 4, NULL, data};
    const MeshAttr limit = {"limit", MESH_ATTR_U64, {.u64 = 2}};
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 2}};
    MeshContext *ctx = NULL;
    MeshValue *signal = NULL, *coefficients = NULL, *filtered = NULL;
    MeshValue *approximation = NULL, *point = NULL, *loss = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &signal));
    EX_TRY(example_call(ctx, "haar.analyze", NULL, 0, (const MeshValue *[]){signal}, 1, &coefficients));
    EX_TRY(example_call(ctx, "haar.threshold", &limit, 1, (const MeshValue *[]){coefficients}, 1, &filtered));
    EX_TRY(example_call(ctx, "haar.reconstruct", NULL, 0, (const MeshValue *[]){filtered}, 1, &approximation));
    EX_TRY(example_call(ctx, "haar.point", &index, 1, (const MeshValue *[]){filtered}, 1, &point));
    EX_TRY(example_call(ctx, "haar.error", NULL, 0, (const MeshValue *[]){filtered}, 1, &loss));

    /* Pair averages give [2,2,6,6]. Each sample moves by one unit. */
    const char *expected[] = {"2", "2", "6", "6"};
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i)
        EX_TRY(example_expect_entry(ctx, approximation, i, expected[i]));
    EX_TRY(example_expect_text(ctx, point, "6"));
    EX_TRY(example_expect_text(ctx, loss, "4"));
    puts("Filtered samples are [2,2,6,6], with certified squared loss 4.");

cleanup:
    mesh_value_release(loss);
    mesh_value_release(point);
    mesh_value_release(approximation);
    mesh_value_release(filtered);
    mesh_value_release(coefficients);
    mesh_value_release(signal);
    return example_finish(ctx, status);
}
