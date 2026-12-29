/* Evaluate a layered response with two switches (S29) and solve one active
 * configuration as a rank-two update of the identity (S28). */
#include "../common/example.h"
#include <mesh/formats/simulation.h>
#include <mesh/formats/structured_numeric.h>

int main(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, unit = EX_NUMBER(one);
    const MeshNumberInput minus_one = {.numerator = {-1, 1, &one}}, minus_two = {.numerator = {-1, 1, &two}};
    const MeshNumberInput forcing[] = {zero, zero, unit};
    const uint64_t layers[] = {0, 1, 2};
    const MeshNilpotentEdgeInput couplings[] = {{0, 1, 0, EX_NUMBER(two)}, {1, 2, 1, unit}};
    const MeshNilpotentFamilyInput model = {MESH_DOMAIN_Z, 3, 2, 2, layers, forcing, couplings, 2};

    /* With both switches active, I + U C V^T equals I - N.
     * Since the base is I, the certified base solves are W = U and x0 = f. */
    const MeshNumberInput base[] = {unit, zero, zero, zero, unit, zero, zero, zero, unit};
    const MeshNumberInput u[] = {unit, zero, zero, unit, zero, zero};
    const MeshNumberInput v[] = {zero, zero, minus_two, zero, zero, minus_one};
    const MeshNumberInput correction[] = {unit, zero, zero, unit};
    const MeshWoodburyInput update = {MESH_DOMAIN_Q, 3, 2, base, u, v, correction, forcing, u, forcing};
    const uint64_t switches[] = {1, 1}, numerators[] = {1, 1}, denominators[] = {2, 2};
    const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {switches, 2}}};
    const MeshAttr probability[] = {
        {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {numerators, 2}}},
        {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, 2}}}
    };

    MeshContext *ctx = NULL;
    MeshValue *family = NULL, *fixed = NULL, *response = NULL, *evaluated = NULL;
    MeshValue *solved = NULL, *mean = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "system.nilpotent_family@1", &model, sizeof model, &family));
    EX_TRY(mesh_value_import(ctx, "system.woodbury@1", &update, sizeof update, &fixed));
    EX_TRY(example_call(ctx, "system.solve_family", NULL, 0, (const MeshValue *[]){family}, 1, &response));
    EX_TRY(example_call(ctx, "function.evaluate", &at, 1, (const MeshValue *[]){response}, 1, &evaluated));
    EX_TRY(example_call(ctx, "system.solve_updated", NULL, 0, (const MeshValue *[]){fixed}, 1, &solved));
    EX_TRY(example_call(ctx, "distribution.expectation", probability, 2, (const MeshValue *[]){response}, 1, &mean));
    /* Back substitution gives (2*s0*s1, s1, 1). Averaging the four
     * equal-probability switch settings gives the second reference vector. */
    const char *const enabled[] = {"2", "1", "1"}, *const average[] = {"1/2", "1/2", "1"};
    for (uint64_t i = 0; i < 3; ++i) {
        EX_TRY(example_expect_entry(ctx, evaluated, i, enabled[i]));
        EX_TRY(example_expect_entry(ctx, solved, i, enabled[i]));
        EX_TRY(example_expect_entry(ctx, mean, i, average[i]));
    }
    puts("Active response = (2, 1, 1). Mean over independent fair switches = (1/2, 1/2, 1).");

cleanup:
    mesh_value_release(mean);
    mesh_value_release(solved);
    mesh_value_release(evaluated);
    mesh_value_release(response);
    mesh_value_release(fixed);
    mesh_value_release(family);
    return example_finish(ctx, status);
}
