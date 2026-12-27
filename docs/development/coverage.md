# Implementation and test map

Paths are relative to `src/specialists/` and `tests/`. Each test is a starting point. The complete [verification guide](testing.md) also covers fixtures and replay checks.

| ID | Kernel | Representative test |
| --- | --- | --- |
| [S01](../specialists/S01.md) | `legacy/s01_integer_logic.c` | `specialists/integer_logic_test.c` |
| [S02](../specialists/S02.md) | `legacy/s02_floating_point.c` | `specialists/floating_point_test.c` |
| [S03](../specialists/S03.md) | `legacy/s03_linear_algebra.c` | `specialists/linear_algebra_test.c` |
| [S04](../specialists/S04.md) | `legacy/s04_non_linear.c` | `specialists/non_linear_test.c` |
| [S05](../specialists/S05.md) | `legacy/s05_probabilistics.c` | `specialists/probabilistics_test.c` |
| [S06](../specialists/S06.md) | `legacy/s06_dynamics.c` | `specialists/dynamics_test.c` |
| [S07](../specialists/S07.md) | `legacy/s07_calculus.c` | `specialists/calculus_test.c` |
| [S08](../specialists/S08.md) | `arithmetic/s08_arithmetic.c` | `unit/arithmetic_test.c` |
| [S09](../specialists/S09.md) | `discrete/s09_unary_maps.c` | `specialists/discrete_test.c` |
| [S10](../specialists/S10.md) | `discrete/s10_affine_maps.c` | `specialists/discrete_test.c` |
| [S11](../specialists/S11.md) | `discrete/s11_constraints.c` | `specialists/discrete_test.c` |
| [S12](../specialists/S12.md) | `discrete/s12_control_xor.c` | `specialists/discrete_test.c` |
| [S13](../specialists/S13.md) | `discrete/s13_product_sets.c` | `specialists/discrete_test.c` |
| [S14](../specialists/S14.md) | `discrete/s14_relations.c` | `regression/conversion_planner_test.c` |
| [S15](../specialists/S15.md) | `algebra/s15_separated_functions.c` | `specialists/separated_test.c` |
| [S16](../specialists/S16.md) | `algebra/s16_grouped_products.c` | `resources/grouped_scaling_test.c` |
| [S17](../specialists/S17.md) | `linear/s17_kronecker.c` | `specialists/tensor_test.c` |
| [S18](../specialists/S18.md) | `linear/s18_tensor_train.c` | `specialists/tensor_test.c` |
| [S19](../specialists/S19.md) | `linear/s19_matrix_product.c` | `specialists/tensor_test.c` |
| [S20](../specialists/S20.md) | `linear/s20_low_rank.c` | `specialists/matrix_test.c` |
| [S21](../specialists/S21.md) | `linear/s21_sparse.c` | `specialists/matrix_test.c` |
| [S22](../specialists/S22.md) | `linear/s22_banded.c` | `specialists/matrix_test.c` |
| [S23](../specialists/S23.md) | `algebra/s23_boolean_polynomial.c` | `specialists/symbolic_test.c` |
| [S24](../specialists/S24.md) | `algebra/s24_walsh.c` | `specialists/symbolic_test.c` |
| [S25](../specialists/S25.md) | `algebra/s25_univariate.c` | `specialists/polynomial_test.c` |
| [S26](../specialists/S26.md) | `algebra/s26_continuous.c` | `specialists/polynomial_test.c` |
| [S27](../specialists/S27.md) | `simulation/s27_response.c` | `specialists/simulation_test.c` |
| [S28](../specialists/S28.md) | `linear/s28_woodbury.c` | `specialists/numeric_test.c` |
| [S29](../specialists/S29.md) | `simulation/s29_interaction.c` | `specialists/simulation_test.c` |
| [S30](../specialists/S30.md) | `process/s30_recurrence.c` | `specialists/process_test.c` |
| [S31](../specialists/S31.md) | `process/s31_automata.c` | `specialists/weighted_test.c` |
| [S32](../specialists/S32.md) | `discrete/s32_bdd.c` | `specialists/bdd_test.c` |
| [S33](../specialists/S33.md) | `discrete/s33_factor_graph.c` | `specialists/factor_graph_test.c` |
| [S34](../specialists/S34.md) | `algebra/s34_tropical.c` | `specialists/separated_test.c` |
| [S35](../specialists/S35.md) | `process/s35_dag.c` | `specialists/dag_test.c` |
| [S36](../specialists/S36.md) | `discrete/s36_reachability.c` | `specialists/reachability_test.c` |
| [S37](../specialists/S37.md) | `process/s37_markov.c` | `specialists/process_test.c` |
| [S38](../specialists/S38.md) | `process/s38_grouped_counts.c` | `specialists/process_test.c` |
| [S39](../specialists/S39.md) | `process/s39_statistics.c` | `specialists/process_test.c` |
| [S40](../specialists/S40.md) | `linear/s40_interpolation.c` | `specialists/numeric_test.c` |
| [S41](../specialists/S41.md) | `linear/s41_convolution.c` | `specialists/numeric_test.c` |
| [S42](../specialists/S42.md) | `fields/s42_piecewise.c` | `specialists/fields_test.c` |
| [S43](../specialists/S43.md) | `linear/s43_bounds.c` | `specialists/bounds_test.c` |
| [S44](../specialists/S44.md) | `fields/s44_geometry.c` | `specialists/fields_test.c` |
| [S45](../specialists/S45.md) | `algebra/s45_forward_ad.c` | `specialists/expression_test.c` |
| [S46](../specialists/S46.md) | `algebra/s46_reverse_ad.c` | `specialists/expression_test.c` |
| [S47](../specialists/S47.md) | `fields/s47_stencil.c` | `specialists/grid_test.c` |
| [S48](../specialists/S48.md) | `fields/s48_filter.c` | `specialists/grid_test.c` |
| [S49](../specialists/S49.md) | `fields/s49_field_extraction.c` | `integration/workflow_test.c` |
| [S50](../specialists/S50.md) | `linear/s50_ridge.c` | `specialists/numeric_test.c` |
