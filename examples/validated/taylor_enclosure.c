#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* x'=x^2, x(0)=1. Start with radius zero, step by 1/16 and use a
     * radius-2 proof box around the center. */
    const uint32_t one = 1, two = 2, sixteen = 16;
    const MeshNumberInput zero = {0};
    const MeshNumberInput initial[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &sixteen}},
        zero, EX_NUMBER(one), EX_NUMBER(two)
    };
    /* Target 1, coefficient 1, factors x*x, end-of-term sentinel. */
    const MeshNumberInput field[] = {EX_NUMBER(one), EX_NUMBER(one), EX_NUMBER(one), EX_NUMBER(one), zero};
    const MeshNumericVectorInput state_input = {MESH_DOMAIN_Q, 4, NULL, initial};
    const MeshNumericVectorInput field_input = {MESH_DOMAIN_Q, 5, NULL, field};
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 1}};
    MeshContext *ctx = NULL;
    MeshValue *state = NULL, *derivative = NULL, *enclosure = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &state_input, sizeof state_input, &state));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &field_input, sizeof field_input, &derivative));
    EX_TRY(example_call(ctx, "taylor.advance", &steps, 1,
                        (const MeshValue *[]){state, derivative}, 2, &enclosure));

    /* The cubic center is 1+h+h^2+h^3 = 4369/4096. The exact flow
     * 1/(1-h)=16/15 is enclosed by the two rational endpoints. */
    const int denominator = 4096, lower = 4367, upper = 4371;
    char endpoint[32];
    snprintf(endpoint, sizeof endpoint, "%d/%d", lower, denominator);
    EX_TRY(example_expect_entry(ctx, enclosure, 0, endpoint));
    snprintf(endpoint, sizeof endpoint, "%d/%d", upper, denominator);
    EX_TRY(example_expect_entry(ctx, enclosure, 1, endpoint));
    EX_CHECK(lower * 15 < 16 * denominator && 16 * denominator < upper * 15);
    puts("At t=1/16, the exact flow 16/15 lies inside [4367/4096, 4371/4096].");

cleanup:
    mesh_value_release(enclosure);
    mesh_value_release(derivative);
    mesh_value_release(state);
    return example_finish(ctx, status);
}
