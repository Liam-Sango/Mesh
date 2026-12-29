#include "../common/example.h"
#include <mesh/formats/vector.h>

enum { DRAWS = 24 };

/* The outcome table is [-1,1], so k ones in 24 draws give (k-12)/12.
 * Format the reduced fraction for comparison with the accessor. */
static void expected_mean(unsigned ones, char *text, size_t capacity)
{
    int numerator = (int)ones - DRAWS / 2;
    int denominator = DRAWS / 2;
    for (int divisor = 2; divisor <= denominator; ++divisor)
        while (numerator % divisor == 0 && denominator % divisor == 0) {
            numerator /= divisor;
            denominator /= divisor;
        }
    if (denominator == 1)
        snprintf(text, capacity, "%d", numerator);
    else
        snprintf(text, capacity, "%d/%d", numerator, denominator);
}

int main(void)
{
    /* Fix epsilon=1/2, delta=1/2 and the outcomes -1,+1 before drawing.
     * Enumerate the sample space of independent fair tapes by the
     * number of ones. Each class has C(DRAWS,k) equally likely tapes. */
    const uint32_t one = 1, two = 2;
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput model_numbers[] = {half, half, {.numerator = {-1, 1, &one}}, EX_NUMBER(one)};
    const MeshNumericVectorInput model_input = {MESH_DOMAIN_Q, 4, NULL, model_numbers};
    const MeshAttr iid = {"iid", MESH_ATTR_U64, {.u64 = 1}};
    MeshContext *ctx = NULL;
    MeshValue *model = NULL, *tape = NULL, *observation = NULL;
    MeshNumberInput tape_numbers[DRAWS] = {0};
    const MeshNumericVectorInput tape_input = {MESH_DOMAIN_Q, DRAWS, NULL, tape_numbers};
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &model_input, sizeof model_input, &model));
    uint64_t ways = 1, total = 0, misses = 0;
    for (unsigned ones = 0; ones <= DRAWS; ++ones) {
        /* One representative per class suffices to obtain its statistic. */
        if (ones)
            tape_numbers[ones - 1] = EX_NUMBER(one);
        EX_TRY(mesh_value_import(ctx, "vector.number@1", &tape_input, sizeof tape_input, &tape));
        EX_TRY(example_call(ctx, "monte.estimate", &iid, 1, (const MeshValue *[]){model, tape}, 2, &observation));
        char mean[16];
        expected_mean(ones, mean, sizeof mean);
        EX_TRY(example_expect_entry(ctx, observation, 0, mean));
        EX_TRY(example_expect_entry(ctx, observation, 1, "1/2"));
        EX_TRY(example_expect_entry(ctx, observation, 2, "1/2"));
        EX_TRY(example_expect_entry(ctx, observation, 3, "24"));
        mesh_value_release(observation);
        observation = NULL;
        mesh_value_release(tape);
        tape = NULL;

        total += ways;
        /* The true expectation is zero. Only counts outside [6,18] miss. */
        if (ones < 6 || ones > 18)
            misses += ways;
        ways = ways * (DRAWS - ones) / (ones + 1);
    }
    EX_CHECK(total == (UINT64_C(1) << DRAWS));
    EX_CHECK(misses == 110910 && misses <= total / 2);
    printf("Exactly %" PRIu64 " of %" PRIu64 " fair tapes miss the error target of 1/2.\n", misses, total);

cleanup:
    mesh_value_release(observation);
    mesh_value_release(tape);
    mesh_value_release(model);
    return example_finish(ctx, status);
}
