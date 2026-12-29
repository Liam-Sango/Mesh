/* Reuse exact junction tree messages for two marginals and a statistic. */
#include "../common/example.h"

#include <mesh/formats/inference.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *input = NULL, *tree = NULL, *messages = NULL, *answer = NULL;
    const size_t xy[] = {0, 1}, yz[] = {1, 2}, arities[] = {2, 2, 2};
    const uint64_t labels[] = {10, 20, 30};
    const MeshInferenceBag bags[] = {{0, 2, xy}, {0, 2, yz}};
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput left[] = {EX_NUMBER(one), EX_NUMBER(two), EX_NUMBER(three), EX_NUMBER(four)};
    const MeshNumberInput right[] = {EX_NUMBER(two), EX_NUMBER(one), EX_NUMBER(one), EX_NUMBER(three)};
    const int64_t observe_x[] = {0, 0, 1, 1}, observe_z[] = {0, 1, 0, 1};
    const MeshInferenceFactor factors[] = {
        {0, 2, xy, 4, left, observe_x}, {1, 2, yz, 4, right, observe_z},
    };
    const MeshInferenceInput model = {MESH_DOMAIN_Q, 3, labels, arities, 2, bags, 2, factors, 0, NULL, 1};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "inference.input@1", &model, sizeof model, &input));
    EX_TRY(example_call(ctx, "inference.validate", NULL, 0, (const MeshValue *[]){input}, 1, &tree));
    /* Both bags share y. The validated tree can be reused across downstream queries. */
    EX_TRY(example_call(ctx, "inference.prepare", NULL, 0, (const MeshValue *[]){tree}, 1, &messages));
    EX_TRY(example_call(ctx, "inference.total", NULL, 0, (const MeshValue *[]){messages}, 1, &answer));
    EX_TRY(example_expect_text(ctx, answer, "36"));
    mesh_value_release(answer);
    answer = NULL;

    /* Direct summation of left[x,y] * right[y,z] over the absent coordinate. */
    const char *const marginals[][4] = {{"3", "8", "9", "16"}, {"8", "4", "6", "18"}};
    for (uint64_t bag = 0; bag < 2; ++bag) {
        const MeshAttr attrs[] = {
            {.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = bag},
            {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 4},
        };
        EX_TRY(example_call(ctx, "inference.marginal", attrs, 2,
                            (const MeshValue *[]){messages}, 1, &answer));
        for (uint64_t i = 0; i < 4; ++i)
            EX_TRY(example_expect_entry(ctx, answer, i, marginals[bag][i]));
        mesh_value_release(answer);
        answer = NULL;
    }
    EX_TRY(example_call(ctx, "inference.normalize", NULL, 0,
                        (const MeshValue *[]){messages}, 1, &answer));
    /* Mass with x=1 is 25 and mass with z=1 is 22. */
    EX_TRY(example_expect_entry(ctx, answer, 0, "47/36"));
    puts("Both bag marginals sum to 36. The normalized expectation of x+z is 47/36.");

cleanup:
    mesh_value_release(answer);
    mesh_value_release(messages);
    mesh_value_release(tree);
    mesh_value_release(input);
    return example_finish(ctx, status);
}
