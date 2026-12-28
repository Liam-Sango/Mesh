#include "support/comparisons.inc"
#include "support/timing.inc"

static uint32_t seed_count = 3;
static size_t variant;

#include "support/relations.inc"
#include "support/interaction.inc"
#include "support/ad.inc"
#include "support/interval_ad.inc"
#include "specialists/s20_low_rank.inc"
#include "specialists/s15_cp.inc"
#include "specialists/s34_tropical.inc"
#include "specialists/s42_piecewise_point.inc"
#include "specialists/s29_interaction.inc"
#include "specialists/s17_kronecker.inc"
#include "specialists/s18_s19_tensor_reduction.inc"
#include "specialists/s16_grouped.inc"
#include "specialists/s23_boolean_mean.inc"
#include "specialists/s26_continuous_integral.inc"
#include "specialists/s31_automaton.inc"
#include "specialists/s41_convolution.inc"
#include "support/interpolation_growth.inc"
#include "support/extraction.inc"
#include "specialists/s49_field_tile.inc"
#include "support/field_ops.inc"
#include "support/piecewise_bounds.inc"
#include "support/enclosed_extraction.inc"
#include "support/enclosed_grid.inc"
#include "support/enclosed_tt_contraction.inc"
#include "support/rational_tt_contraction.inc"
#include "support/boolean_product.inc"
#include "support/rational_support_product.inc"
#include "specialists/s36_reachability.inc"
#include "support/affine_gf2.inc"
#include "support/constraint_projection.inc"
#include "support/instance_scaling.inc"
#include "support/affine3.inc"
#include "support/legacy_discrete.inc"
#include "support/legacy_numeric.inc"
#include "support/legacy_probability.inc"
#include "support/weighted.inc"
#include "support/process_variants.inc"
#include "specialists/s30_recurrence.inc"
#include "specialists/s08_dyadic_add.inc"
#include "specialists/s43_box_dot.inc"
#include "specialists/s39_stats.inc"
#include "specialists/s44_affine3.inc"
#include "specialists/s01_s04_legacy_comparison.inc"
#include "specialists/s02_s05_probability.inc"
#include "specialists/s03_s07_legacy_numeric.inc"
#include "specialists/s06_event.inc"
#include "specialists/s27_response.inc"
#include "specialists/s28_woodbury.inc"
#include "specialists/s50_ridge.inc"
#include "specialists/s45_s46_ad.inc"
#include "specialists/s47_s48_grid.inc"
#include "specialists/s11_constraint.inc"
#include "specialists/s09_unary.inc"
#include "specialists/s10_affine_image.inc"
#include "specialists/s12_control.inc"
#include "specialists/s13_product.inc"
#include "specialists/s32_bdd.inc"
#include "specialists/s35_dag.inc"
#include "specialists/s24_walsh.inc"
#include "specialists/s25_sparse_polynomial.inc"
#include "specialists/s37_markov.inc"
#include "specialists/s38_pgf.inc"
#include "specialists/s14_relation.inc"
#include "specialists/s21_csr.inc"
#include "specialists/s22_banded.inc"
#include "specialists/s33_factor.inc"
#include "specialists/s40_newton.inc"
#include "specialists/s51_s55_inference.inc"
#include "specialists/s56_s60_compiled.inc"
#include "support/scalar_observation.inc"
#include "specialists/symmetry.inc"
#include "specialists/exact.inc"
#include "specialists/verified.inc"
#include "specialists/transforms.inc"
#include "specialists/jet.inc"
#include "specialists/haar.inc"
#include "specialists/sylvester.inc"
#include "specialists/rounding.inc"
#include "specialists/hmatrix.inc"
#include "specialists/projection.inc"
#include "specialists/reduced.inc"
#include "specialists/hvp.inc"
#include "specialists/quadratic.inc"
#include "support/convex_observation.inc"
#include "specialists/lp.inc"
#include "specialists/proximal.inc"
#include "specialists/support.inc"
#include "specialists/parse.inc"
#include "specialists/tree.inc"
#include "support/vector_observation.inc"
#include "specialists/subset.inc"
#include "specialists/matroid.inc"
#include "specialists/monte.inc"
#include "specialists/chebyshev.inc"
#include "specialists/implicit.inc"
#include "specialists/quadrature.inc"
#include "specialists/contraction.inc"
#include "specialists/taylor.inc"
#include "support/interval_recurrence.inc"

#include "support/extended.inc"
#include "support/validated_scale.inc"

typedef struct {
    const char *id, *name;
    void (*run)(void);
    size_t variant_index;
} Benchmark;

#define BENCHMARK(id, name, run, index) {id, name, run, index},
static const Benchmark suite[] = {
#include "specialists.def"
};
#undef BENCHMARK

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--validated-scale"))
        return validated_scale();
    /* No arguments retains the extended development sweep for CI. */
    if (argc == 1) {
        if (extended() != 0) return 2;
    } else if ((argc != 2 && argc != 3) ||
               (strcmp(argv[1], "--quick") && strcmp(argv[1], "--full"))) {
        fprintf(stderr, "usage: mesh_benchmark [--quick|--full [ID]|--validated-scale]\n");
        return 1;
    } else if (!strcmp(argv[1], "--quick")) {
        seed_count = 1;
    }

    size_t count = 0;
    for (size_t i = 0; i < sizeof suite / sizeof suite[0]; ++i) {
        const Benchmark *item = &suite[i];
        if (argc == 3 && strcmp(argv[2], item->id)) continue;
        printf("@@ %s %s\n", item->id, item->name);
        fflush(stdout);
        variant = item->variant_index;
        item->run();
        ++count;
    }
    if (!count) fprintf(stderr, "Unknown specialist %s\n", argv[2]);
    return count ? 0 : 1;
}
