/* Count active pairs in labelled configurations and count unlabelled layouts. */
#include "../common/example.h"

#include <mesh/formats/diagrams.h>
#include <mesh/formats/symmetry.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *diagram = NULL, *histogram = NULL, *group = NULL, *answer = NULL;
    const uint64_t labels[] = {0, 1, 2};
    const uint32_t one = 1, three = 3;
    const MeshNumberInput zero = {0};
    const MeshNumberInput leaves[] = {zero, EX_NUMBER(one), EX_NUMBER(three)};
    /* A decision diagram counts the pairs among the active lights.
     * Node IDs start after the three leaf IDs. The final node is the root. */
    const MeshBddNode nodes[] = {{2, 0, 1}, {1, 0, 3}, {2, 1, 2}, {1, 3, 5}, {0, 4, 6}};
    const MeshAddInput add = {MESH_DOMAIN_Q, 3, 3, 5, 7, labels, leaves, nodes};
    const MeshNumberInput scores[] = {EX_NUMBER(three), EX_NUMBER(one), zero, zero};
    const MeshHistogramInput hist = {3, 2, 4, scores};
    const size_t permutations[] = {0, 1, 2, 0, 2, 1, 1, 0, 2, 1, 2, 0, 2, 0, 1, 2, 1, 0};
    const MeshActionInput action = {MESH_ACTION_COLORINGS, 3, 6, permutations, 2};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "function.add@1", &add, sizeof add, &diagram));
    EX_TRY(mesh_value_import(ctx, "histogram@1", &hist, sizeof hist, &histogram));
    EX_TRY(mesh_value_import(ctx, "group.action@1", &action, sizeof action, &group));
    const char *const sum_requests[] = {"function.sum", "histogram.sum"};
    const MeshValue *const representations[] = {diagram, histogram};
    for (size_t i = 0; i < 2; ++i) {
        /* Three labelled configurations contribute one pair and one contributes three pairs. */
        EX_TRY(example_call(ctx, sum_requests[i], NULL, 0, &representations[i], 1, &answer));
        EX_TRY(example_expect_text(ctx, answer, "6"));
        mesh_value_release(answer);
        answer = NULL;
    }
    EX_TRY(example_call(ctx, "group.orbits", NULL, 0, (const MeshValue *[]){group}, 1, &answer));
    /* Full position permutations identify every configuration with the same number of active lights. */
    EX_TRY(example_expect_text(ctx, answer, "4"));
    puts("Three binary lights have four permutation orbits and six active pairs"
         " summed over all labelled configurations.");

cleanup:
    mesh_value_release(answer);
    mesh_value_release(group);
    mesh_value_release(histogram);
    mesh_value_release(diagram);
    return example_finish(ctx, status);
}
