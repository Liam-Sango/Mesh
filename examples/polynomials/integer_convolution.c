#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Apply the signed filter [1, -2, 1] to a short signal. Linear
     * convolution includes the samples beyond either edge of the input. */
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput signal[] = {EX_NUMBER(three), EX_NUMBER(one), EX_NUMBER(four), EX_NUMBER(two)};
    const MeshNumberInput filter[] = {EX_NUMBER(one), {.numerator = {-1, 1, &two}}, EX_NUMBER(one)};
    const MeshNumericVectorInput signal_input = {MESH_DOMAIN_Z, 4, NULL, signal};
    const MeshNumericVectorInput filter_input = {MESH_DOMAIN_Z, 3, NULL, filter};
    MeshContext *ctx = NULL;
    MeshValue *x = NULL, *h = NULL, *y = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &signal_input, sizeof signal_input, &x));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &filter_input, sizeof filter_input, &h));
    EX_TRY(example_call(ctx, "signal.convolve_integer", NULL, 0, (const MeshValue *[]){x, h}, 2, &y));

    MeshValueInfo info;
    EX_TRY(mesh_value_describe(y, &info));
    EX_CHECK(info.domain == MESH_DOMAIN_Z && info.guarantee == MESH_PRECISION_EXACT && info.terms_upper == 6);

    /* Direct pairwise sums of the signed products. */
    const char *expected[] = {"3", "-5", "5", "-5", "0", "2"};
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i)
        EX_TRY(example_expect_entry(ctx, y, i, expected[i]));
    puts("Signed integer convolution gives [3, -5, 5, -5, 0, 2].");

cleanup:
    mesh_value_release(y);
    mesh_value_release(h);
    mesh_value_release(x);
    return example_finish(ctx, status);
}
