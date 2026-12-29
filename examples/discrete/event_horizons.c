/* Reuse one first-hit summary over several horizons (S06). Compare each
 * count with a compact independent count even when the space is enormous (S08). */
#include "../common/example.h"
#include <mesh/families/dynamics.h>
#include <mesh/formats/arithmetic.h>

int main(void)
{
    const MeshDynamicsInput machine = {1000000, {1, 2, 3, 3, 5, 6, 5, 7}, (1u << 3) | (1u << 6)};
    const uint64_t horizons[] = {0, 1, 3};
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *summary = NULL, *count = NULL, *reference = NULL, *comparison = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "legacy.dynamics@1", &machine, sizeof machine, &input));
    EX_TRY(example_call(ctx, "dynamics.summarize", NULL, 0, (const MeshValue *[]){input}, 1, &summary));

    for (size_t i = 0; i < sizeof horizons / sizeof horizons[0]; ++i) {
        const MeshAttr horizon = {"horizon", MESH_ATTR_U64, {.u64 = horizons[i]}};
        uint32_t hitting_contexts = 0;
        /* Observe after each transition. An event at the starting state alone does not count. */
        for (unsigned start = 0; start < MESH_DYNAMICS_CONTEXTS; ++start) {
            unsigned current = start;
            for (uint64_t step = 0; step < horizons[i]; ++step) {
                current = machine.next[current];
                if ((machine.events & (1u << current)) != 0) {
                    ++hitting_contexts;
                    break;
                }
            }
        }
        const MeshDyadicTermInput term = {machine.free_bits, {1, 1, &hitting_contexts}};
        const MeshDyadicCountInput expected = {hitting_contexts ? 1u : 0u, &term};
        EX_TRY(example_call(ctx, "dynamics.event_count", &horizon, 1, (const MeshValue *[]){summary}, 1, &count));
        EX_TRY(mesh_value_import(ctx, "count.dyadic_sparse@1", &expected, sizeof expected, &reference));
        EX_TRY(example_call(ctx, "count.compare", NULL, 0, (const MeshValue *[]){count, reference}, 2, &comparison));
        EX_TRY(example_expect_text(ctx, comparison, "0"));
        printf("Horizon %" PRIu64 " admits %" PRIu32 " of the eight contexts, each with 2^%" PRIu64 " states.\n",
               horizons[i], hitting_contexts, machine.free_bits);
        mesh_value_release(comparison);
        comparison = NULL;
        mesh_value_release(reference);
        reference = NULL;
        mesh_value_release(count);
        count = NULL;
    }

cleanup:
    mesh_value_release(comparison);
    mesh_value_release(reference);
    mesh_value_release(count);
    mesh_value_release(summary);
    mesh_value_release(input);
    return example_finish(ctx, status);
}
