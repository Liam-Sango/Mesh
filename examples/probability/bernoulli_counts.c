/* Inspect the full distribution of a small grouped Bernoulli count (S38)
 * and verify an enclosed odd-count query for the same trials (S05). */
#include "../common/example.h"
#include <mesh/families/probabilistics.h>
#include <mesh/formats/process.h>

int main(void)
{
    const MeshBernoulliGroup rational_groups[] = {{2, 1, 4}, {1, 3, 4}};
    const MeshProbabilityGroup binary_groups[] = {{2, 0.25}, {1, 0.75}};
    const MeshBernoulliPgfInput pgf = {2, rational_groups};
    const MeshProbabilityModel parity = {binary_groups, 2};
    const MeshAttr degree = {"k", MESH_ATTR_U64, {.u64 = 3}};
    const MeshAttr cutoff = {"k", MESH_ATTR_U64, {.u64 = 1}};
    const MeshRequest odd_request = {.operation_id = "distribution.parity_odd"};
    MeshPolicy enclosed = mesh_policy_default();
    enclosed.precision = MESH_PRECISION_ENCLOSED;

    /* Enumerate the eight possible outcomes with denominator 4^3. */
    unsigned masses[4] = {0};
    for (unsigned assignment = 0; assignment < 8; ++assignment) {
        unsigned count = 0, numerator = 1;
        for (unsigned trial = 0; trial < 3; ++trial) {
            const unsigned success = (assignment >> trial) & 1u;
            const unsigned success_weight = trial < 2 ? 1 : 3;
            count += success;
            numerator *= success ? success_weight : 4 - success_weight;
        }
        masses[count] += numerator;
    }

    MeshContext *ctx = NULL;
    MeshValue *exact_input = NULL, *binary_input = NULL, *pmf = NULL, *cdf = NULL, *odd = NULL;
    MeshInterval interval;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "distribution.bernoulli_pgf@1", &pgf, sizeof pgf, &exact_input));
    EX_TRY(mesh_value_import(ctx, "legacy.parity_groups@1", &parity, sizeof parity, &binary_input));
    const MeshValue *exact_args[] = {exact_input}, *parity_args[] = {binary_input};
    EX_TRY(example_call(ctx, "distribution.prefix_pmf", &degree, 1, exact_args, 1, &pmf));
    for (size_t k = 0; k < 4; ++k) {
        char expected[32];
        /* These four numerators are odd, so the fractions are already reduced. */
        snprintf(expected, sizeof expected, "%u/64", masses[k]);
        EX_TRY(example_expect_entry(ctx, pmf, k, expected));
    }
    EX_TRY(example_call(ctx, "distribution.cdf_prefix", &cutoff, 1, exact_args, 1, &cdf));
    EX_CHECK(masses[0] + masses[1] == 42);
    EX_TRY(example_expect_text(ctx, cdf, "21/32"));
    EX_TRY(mesh_call(ctx, &odd_request, parity_args, 1, &enclosed, &odd));
    EX_TRY(mesh_value_get_interval(ctx, odd, &interval));
    const double odd_mass = (masses[1] + masses[3]) / 64.0;
    EX_CHECK(interval.lower <= odd_mass && odd_mass <= interval.upper);
    printf("P(at most one success) = 21/32, P(odd count) = %.4f\n", odd_mass);

cleanup:
    mesh_value_release(odd);
    mesh_value_release(cdf);
    mesh_value_release(pmf);
    mesh_value_release(binary_input);
    mesh_value_release(exact_input);
    return example_finish(ctx, status);
}
