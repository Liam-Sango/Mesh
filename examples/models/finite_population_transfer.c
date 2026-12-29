/* Apply an affine transfer to correlated counts from sampling without replacement. */
#include "../common/example.h"

#include <mesh/formats/moments.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *population = NULL, *raw = NULL, *transfer = NULL, *scores = NULL, *answer = NULL;
    const uint64_t sizes[] = {3, 2};
    const MeshPopulationInput urn = {2, 2, sizes};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, a = EX_NUMBER(one), b = EX_NUMBER(two);
    const MeshNumberInput matrix[] = {b, a, zero, a}, offset[] = {a, zero};
    /* Report U = 2R+B+1 and V = B from the jointly distributed red and blue counts. */
    const MeshMomentTransferInput scoring = {2, 2, matrix, offset};
    const MeshAttr second_order = {.key = "order", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const uint64_t red_second[] = {2, 0};
    const MeshAttr red_order = {.key = "orders", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {red_second, 2}};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "population@1", &urn, sizeof urn, &population));
    EX_TRY(example_call(ctx, "population.factorial", &red_order, 1,
                        (const MeshValue *[]){population}, 1, &answer));
    /* Out of ten equally likely pairs, three have two red draws. */
    EX_TRY(example_expect_text(ctx, answer, "3/5"));
    mesh_value_release(answer);
    answer = NULL;
    EX_TRY(example_call(ctx, "population.moments", &second_order, 1,
                        (const MeshValue *[]){population}, 1, &raw));
    EX_TRY(mesh_value_import(ctx, "moments.transfer@1", &scoring, sizeof scoring, &transfer));
    EX_TRY(example_call(ctx, "moments.apply", NULL, 0,
                        (const MeshValue *[]){raw, transfer}, 2, &scores));

    /* The three score pairs (3,2), (4,1), (5,0) occur 1, 6 and 3 times. */
    const uint64_t orders[][2] = {{1, 0}, {1, 1}, {2, 0}};
    const char *const expected[] = {"21/5", "3", "18"};
    for (size_t i = 0; i < 3; ++i) {
        const MeshAttr exponent = {
            .key = "orders", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {orders[i], 2},
        };
        EX_TRY(example_call(ctx, "moments.get", &exponent, 1, (const MeshValue *[]){scores}, 1, &answer));
        EX_TRY(example_expect_text(ctx, answer, expected[i]));
        mesh_value_release(answer);
        answer = NULL;
    }
    puts("The transformed moments are E[U]=21/5, E[UV]=3 and E[U²]=18.");

cleanup:
    mesh_value_release(answer);
    mesh_value_release(scores);
    mesh_value_release(transfer);
    mesh_value_release(raw);
    mesh_value_release(population);
    return example_finish(ctx, status);
}
