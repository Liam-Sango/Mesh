/* Track system availability through a quotient of a four-state chain.
 * States 0 and 1 are available, while 2 and 3 require recovery. */
#include "../common/example.h"
#include <mesh/formats/lumping.h>

int main(void)
{
    const uint64_t initial[] = {1, 0, 0, 0}, initial_den[] = {1, 1, 1, 1};
    /* Members of the first block send 2/4 to it; members of the second send 1/4. */
    const uint64_t transition[] = {1, 1, 2, 0, 0, 2, 1, 1, 1, 0, 1, 2, 0, 1, 3, 0};
    const uint64_t transition_den[] = {4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4};
    const size_t block[] = {0, 0, 1, 1};
    const MeshMarkovRationalInput chain = {4, initial, initial_den, transition, transition_den};
    const MeshLumpingInput partition = {chain, 2, block};
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 3}};

    /* Independently multiply the initial row by the unscaled 4-by-4 matrix. */
    uint64_t mass[4] = {1, 0, 0, 0};
    for (uint64_t step = 0; step < steps.as.u64; ++step) {
        uint64_t next[4] = {0};
        for (size_t i = 0; i < 4; ++i)
            for (size_t j = 0; j < 4; ++j)
                next[j] += mass[i] * transition[4 * i + j];
        memcpy(mass, next, sizeof mass);
    }

    MeshContext *ctx = NULL;
    MeshValue *full = NULL, *layout = NULL, *quotient = NULL, *full_state = NULL, *block_state = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "distribution.markov@1", &chain, sizeof chain, &full));
    EX_TRY(mesh_value_import(ctx, "markov.partition@1", &partition, sizeof partition, &layout));
    EX_TRY(example_call(ctx, "distribution.quotient", NULL, 0, (const MeshValue *[]){layout}, 1, &quotient));
    EX_TRY(example_call(ctx, "distribution.evolve", &steps, 1, (const MeshValue *[]){full}, 1, &full_state));
    /* The quotient is itself a Markov chain, so it feeds the same request. */
    EX_TRY(example_call(ctx, "distribution.evolve", &steps, 1, (const MeshValue *[]){quotient}, 1, &block_state));
    EX_CHECK(mass[0] == 8 && mass[1] == 14 && mass[2] == 29 && mass[3] == 13);
    const char *const expected_full[] = {"1/8", "7/32", "29/64", "13/64"};
    for (uint64_t i = 0; i < 4; ++i)
        EX_TRY(example_expect_entry(ctx, full_state, i, expected_full[i]));
    EX_TRY(example_expect_entry(ctx, block_state, 0, "11/32"));
    EX_TRY(example_expect_entry(ctx, block_state, 1, "21/32"));
    puts("After three steps, available mass = 11/32 and recovery mass = 21/32.");

cleanup:
    mesh_value_release(block_state);
    mesh_value_release(full_state);
    mesh_value_release(quotient);
    mesh_value_release(layout);
    mesh_value_release(full);
    return example_finish(ctx, status);
}
