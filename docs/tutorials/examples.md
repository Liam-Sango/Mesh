# Runnable C examples

These 68 programs cover 100 specialist families. Each uses the public API and verifies an answer or a resource contract. Multiple IDs can denote a pipeline or a comparison on common data. The source shows which handles pass directly between operations.

Start with the [build instructions](../../examples/README.md) or the [guided calculations](index.md). To build just one program from the source root, remove the final `.c` from its path and prefix it with `build/make/`. Run the field workflow with these commands.

```sh
make -j1 build/make/examples/workflows/large_field
./build/make/examples/workflows/large_field
```

## Getting started

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Compute a dot product from factors](../../examples/getting_started/vector_quickstart.c) | [S15](../specialists/S15.md) | Multiply the two axis sums to obtain 21 |
| [Request grouped moments through the generic API](../../examples/getting_started/probability_request.c) | [S02](../specialists/S02.md) | Check interval containment of 2.5 and 2.25 |
| [Use the probability adapter on the same data](../../examples/getting_started/probability_adapter.c) | [S02](../specialists/S02.md) | Check the mean and variance of three weighted trials |

## Integration

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Bridge host vectors through a local adapter](../../examples/integration/application.c) | [S15](../specialists/S15.md) | Compare the result with the sum of four entries |
| [Track allocations over the context lifetime](../../examples/integration/allocator.c) | [S15](../specialists/S15.md) | Check a squared norm of 25 and zero allocations after destruction |
| [Register a bounded scalar format and operation](../../examples/integration/extension.c) | Host extension | Double 21 and read 42 from the native payload |
| [Isolate concurrent requests in separate contexts](../../examples/integration/workers.c) | [S15](../specialists/S15.md) | Verify two squared norms, 25 and 41 |

## Execution

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Compile once for compatible replacements](../../examples/execution/reusable_graph.c) | [S18](../specialists/S18.md) | Check sums of 5 and 6 |
| [Recover from a changed shape and inspect the result](../../examples/execution/recompile.c) | [S18](../specialists/S18.md) | Check the exact sum of a three-entry replacement |
| [Expose an intermediate and compare fusion choices](../../examples/execution/plan_outputs.c) | [S18](../specialists/S18.md), [S48](../specialists/S48.md), [S49](../specialists/S49.md) | Compare all three tiles and the exposed projection with [10, 30] |

## Resources

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Reject a tile under a one-byte output limit](../../examples/resources/output_refusal.c) | [S18](../specialists/S18.md), [S49](../specialists/S49.md) | Check the destination and emitted bytes after refusal |
| [Compare lifetime accounting and reproduce a work refusal](../../examples/resources/work_policies.c) | [S15](../specialists/S15.md), [S18](../specialists/S18.md) | Check the sum 12 under three policies and inspect both v2 refusals |

## Simulation

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Observe extrema and maximum energy](../../examples/simulation/response_family.c) | [S27](../specialists/S27.md) | Solve the two scalar endpoint systems directly |
| [Apply a stencil and contract the result](../../examples/simulation/grid_action.c) | [S47](../specialists/S47.md), [S15](../specialists/S15.md) | Sum four cells of value 2 |

## Workflows

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Filter a logical 1 TiB field and project four pixels](../../examples/workflows/large_field.c) | [S18](../specialists/S18.md), [S48](../specialists/S48.md), [S49](../specialists/S49.md) | Check analytic values and interval widths |
| [Solve for weights and evaluate ridge loss](../../examples/workflows/ridge_fit.c) | [S50](../specialists/S50.md) | Check the two fitted weights and compare the minimum with 5/11 |
| [Evaluate and differentiate a squared error](../../examples/workflows/expression_loss.c) | [S45](../specialists/S45.md), [S46](../specialists/S46.md) | Compare with the analytic gradient (-28, -8) |
| [Apply a rank-one matrix within 4 MiB](../../examples/workflows/low_rank_apply.c) | [S20](../specialists/S20.md) | Check every row against a conventional factor loop |
| [Compare linear and diagram searches, then scale to 128 bits](../../examples/workflows/constraint_search.c) | [S11](../specialists/S11.md), [S32](../specialists/S32.md) | Enumerate the small predicate and check a symbolic count and witness |

## Probability

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Query a grouped Bernoulli count distribution](../../examples/probability/bernoulli_counts.c) | [S05](../specialists/S05.md), [S38](../specialists/S38.md) | Enumerate all eight outcomes to check the exact PMF and CDF and the odd-count enclosure |
| [Evolve a reduced Markov chain](../../examples/probability/markov_quotient.c) | [S37](../specialists/S37.md), [S62](../specialists/S62.md) | Multiply the original transition rows directly and check both full and aggregated state probabilities |
| [Merge sensor batch statistics](../../examples/probability/batch_covariance.c) | [S39](../specialists/S39.md) | Check the exact mean and covariance against centered readings |

## Discrete

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Count agreement between counter transformations](../../examples/discrete/modular_pipeline.c) | [S01](../specialists/S01.md), [S08](../specialists/S08.md) | Enumerate the eight-bit domain, validate a disagreement witness and add both counts |
| [Count restricted inputs to a controlled XOR stage](../../examples/discrete/controlled_routes.c) | [S04](../specialists/S04.md), [S11](../specialists/S11.md), [S12](../specialists/S12.md) | Enumerate all six-bit inputs and check both the legacy difference count and the constrained count |
| [Count first hits at several horizons](../../examples/discrete/event_horizons.c) | [S06](../specialists/S06.md), [S08](../specialists/S08.md) | Simulate the eight contexts to build the independent sparse references |
| [Pull a Walsh score back through a Boolean map](../../examples/discrete/walsh_pipeline.c) | [S09](../specialists/S09.md), [S10](../specialists/S10.md), [S23](../specialists/S23.md), [S24](../specialists/S24.md) | Evaluate all eight assignments through the explicit map and original score |
| [Count binary words with no adjacent ones](../../examples/discrete/binary_words.c) | [S14](../specialists/S14.md), [S30](../specialists/S30.md), [S31](../specialists/S31.md) | Enumerate all length-eight words and check counts by last symbol and in total |
| [Find minimum-cost and minimum-hop paths](../../examples/discrete/route_costs.c) | [S35](../specialists/S35.md), [S36](../specialists/S36.md) | Check both returned paths and their costs against the two possible routes |
| [Count eligible equipment configurations](../../examples/discrete/independent_choices.c) | [S13](../specialists/S13.md), [S15](../specialists/S15.md), [S16](../specialists/S16.md) | Enumerate every slot assignment and check membership, unweighted and weighted totals |
| [Minimize a setup cost with a shared mode](../../examples/discrete/setup_cost.c) | [S33](../specialists/S33.md), [S34](../specialists/S34.md) | Enumerate all eight choices and check the optimum and separated witness |

## Tensors

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Apply a two-site operator in two tensor formats](../../examples/tensors/local_operator.c) | [S03](../specialists/S03.md), [S15](../specialists/S15.md), [S17](../specialists/S17.md), [S18](../specialists/S18.md), [S19](../specialists/S19.md) | Check both exact contractions and the Rayleigh enclosure against a dense four-entry calculation |
| [Solve a tridiagonal load and apply the sparse operator](../../examples/tensors/tridiagonal_load.c) | [S21](../specialists/S21.md), [S22](../specialists/S22.md) | Check the three exact solution entries and recover the original load by sparse application |
| [Check relative and integrated product responses](../../examples/tensors/product_response.c) | [S07](../specialists/S07.md), [S25](../specialists/S25.md), [S26](../specialists/S26.md) | Expand the diagonal polynomial and integrate the individual factors over the unit box |
| [Solve a switched load in fixed and symbolic forms](../../examples/tensors/switched_response.c) | [S28](../specialists/S28.md), [S29](../specialists/S29.md) | Use back substitution to check both solutions and compute the exact mean over switch assignments |

## Fields

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Calibrate a curve and integrate a piecewise response](../../examples/fields/calibration_curve.c) | [S40](../specialists/S40.md), [S42](../specialists/S42.md) | Check the quadratic at 3/2 and add the exact areas under two cells |
| [Convolve finite sequences over a prime field](../../examples/fields/modular_convolution.c) | [S41](../specialists/S41.md) | Compare every coefficient against direct products and check an NTT round trip |
| [Transform and clip a three-dimensional bounding box](../../examples/fields/transformed_bounds.c) | [S43](../specialists/S43.md), [S44](../specialists/S44.md) | Check all six endpoints against the coordinate transform and workspace limits |

## Inference

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Validate and reuse junction tree messages](../../examples/inference/junction_tree.c) | [S51](../specialists/S51.md), [S52](../specialists/S52.md), [S54](../specialists/S54.md) | Check both marginals and the normalized additive statistic by summing joint weights |
| [Condition on an axis and rank minimum-cost assignments](../../examples/inference/optimal_assignments.c) | [S53](../specialists/S53.md), [S55](../specialists/S55.md) | Check an optimal witness and the ordered top three against the eight assignment costs |
| [Combine two equipment set families](../../examples/inference/set_families.c) | [S58](../specialists/S58.md) | Check the intersection count and all five members of the union |
| [Compile and sample weighted scheduling constraints](../../examples/inference/weighted_schedules.c) | [S56](../specialists/S56.md), [S57](../specialists/S57.md), [S59](../specialists/S59.md) | Check mass against five feasible schedules and verify the draw from a fixed bit tape |

## Linear algebra

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Solve in a verified block basis and by fraction-free elimination](../../examples/linear_algebra/block_basis.c) | [S64](../specialists/S64.md), [S71](../specialists/S71.md) | Check both exact solutions by direct substitution and both determinants against the block factors |
| [Certify and solve a nonsymmetric system](../../examples/linear_algebra/certified_nonsymmetric.c) | [S70](../specialists/S70.md), [S74](../specialists/S74.md) | Check the trial residual and contraction bound, then verify the GMRES result by back-substitution |
| [Condense a coupled interface and recover interiors](../../examples/linear_algebra/interface_condensation.c) | [S72](../specialists/S72.md) | Check the reduced equation and all coordinates against scalar substitution |
| [Observe a grounded series resistor network](../../examples/linear_algebra/resistor_network.c) | [S75](../specialists/S75.md) | Check potential, energy and resistance from the series circuit |
| [Fit a line with sparse rational QR](../../examples/linear_algebra/sparse_line_fit.c) | [S68](../specialists/S68.md) | Check squared column norms and the exact least-squares solution against the residual orthogonality equations |
| [Measure sparse fill, factor a matrix and certify CG](../../examples/linear_algebra/sparse_positive_definite.c) | [S66](../specialists/S66.md), [S67](../specialists/S67.md), [S69](../specialists/S69.md) | Check fill by eliminating the center and verify both solutions and the CG residual certificate |
| [Solve two matrix equations with prepared eigensystems](../../examples/linear_algebra/sylvester_loads.c) | [S73](../specialists/S73.md) | Recover two prescribed matrices from their independently formed Sylvester right-hand sides |

## Models

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Transfer correlated finite population moments](../../examples/models/finite_population_transfer.c) | [S65](../specialists/S65.md), [S91](../specialists/S91.md) | Check factorial and transformed moments against all ten equally likely draws |
| [Compare labelled configurations and permutation orbits](../../examples/models/symmetric_configurations.c) | [S60](../specialists/S60.md), [S61](../specialists/S61.md), [S63](../specialists/S63.md) | Check two exact pair totals and the four orbits determined by the active count |

## Polynomials

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Sample and recover a truncated reciprocal series](../../examples/polynomials/reciprocal_sampling.c) | [S76](../specialists/S76.md), [S77](../specialists/S77.md) | Check direct values of the finite geometric sum and all interpolated coefficients |
| [Apply a signed integer filter](../../examples/polynomials/integer_convolution.c) | [S78](../specialists/S78.md) | Check each convolution coefficient against the signed pairwise products |
| [Extract a mixed derivative from a formal reciprocal](../../examples/polynomials/mixed_derivatives.c) | [S79](../specialists/S79.md) | Use the cubic binomial coefficient and verify the constant and mixed terms of the reciprocal product |
| [Differentiate an expression along its curvature direction](../../examples/polynomials/directional_curvature.c) | [S45](../specialists/S45.md), [S46](../specialists/S46.md), [S86](../specialists/S86.md) | Check the gradient, Hessian-vector product and forward tangent against the analytic quadratic |

## Reduction

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Filter a signal and certify its squared loss](../../examples/reduction/haar_denoising.c) | [S80](../specialists/S80.md) | Check the reconstructed pair averages, a single sample and the sum of squared changes |
| [Compress a tensor train under an exact error limit](../../examples/reduction/tensor_rounding.c) | [S18](../specialists/S18.md), [S81](../specialists/S81.md) | Check the rounded rank, all four tensor values and the squared error of dropping the small diagonal entry |
| [Apply a hierarchical matrix and certify a projection](../../examples/reduction/block_projection.c) | [S82](../specialists/S82.md), [S83](../specialists/S83.md) | Check a direct block product, the retained coordinates and the squared residual |
| [Bound the defect of a reduced linear trajectory](../../examples/reduction/trajectory_defect.c) | [S85](../specialists/S85.md) | Check the lifted two-step state and compare the defect bound with the direct full trajectory |

## Validated

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Enclose a Chebyshev series and a separable integral](../../examples/validated/chebyshev_quadrature.c) | [S84](../specialists/S84.md), [S96](../specialists/S96.md) | Check point and integral endpoints from the retained terms and an independent geometric tail bound |
| [Certify a square root and differentiate its branch](../../examples/validated/implicit_sensitivity.c) | [S87](../specialists/S87.md), [S97](../specialists/S97.md) | Check the exact root and tangent against the closed-form positive square root |
| [Enclose one step of a nonlinear flow](../../examples/validated/taylor_enclosure.c) | [S98](../specialists/S98.md) | Check both rational endpoints and containment of the closed-form trajectory |

## Optimization

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Certify a bounded proximal minimizer](../../examples/optimization/proximal_certificate.c) | [S88](../specialists/S88.md), [S90](../specialists/S90.md) | Check the clipped minimizer, its normal multiplier and the shifted quadratic objective |
| [Query an affine image by pulling back its direction](../../examples/optimization/affine_support.c) | [S89](../specialists/S89.md), [S99](../specialists/S99.md) | Check the maximizing vertex and support values against the three explicit points |

## Combinatorics

| Calculation and source | Specialists | Independent check |
| --- | --- | --- |
| [Count and differentiate weighted parses](../../examples/combinatorics/weighted_parsing.c) | [S92](../specialists/S92.md) | Check parse multiplicity, total weight, rule derivatives and a minimum-cost witness |
| [Score all state assignments on a small tree](../../examples/combinatorics/tree_automaton.c) | [S93](../specialists/S93.md) | Check the sum, maximum and maximizing witness against the eight explicit run weights |
| [Convert exact option counts to availability totals](../../examples/combinatorics/subset_counts.c) | [S94](../specialists/S94.md) | Enumerate submasks independently and check recovery of every input count |
| [Choose profitable links with a graphic matroid](../../examples/combinatorics/spanning_forest.c) | [S95](../specialists/S95.md) | Check the edge masks for the best forest and the best spanning tree |
| [Check a finite Monte Carlo confidence bound](../../examples/combinatorics/fair_bit_estimation.c) | [S100](../specialists/S100.md) | Use binomial tape multiplicities and direct sample means to verify the observed failure mass |
