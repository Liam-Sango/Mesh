# Routes, bridges and fusions

Look up an operation in the specialist registry, then use the ordered format IDs, typed headers, request attribute table and declared precision to form a `MeshRequest`. The attribute schema applies to the named implementation. Runtime metadata and the chosen policy still determine applicability. `mesh_registry_describe` accepts either an implementation ID or a specialist ID.

Unpinned calls and graph compilation may insert bounded unary conversions for compatible operands. Inserted steps get an empty attribute list, so a bridge that needs `bits` or `component` must be called explicitly. Set `max_conversion_depth` to zero to require direct edges. Pins and requests with a `convert.` operation ID use direct input format matches. Only pins bypass the automatic candidate and state limits.

Set `result_format` to constrain the requested output format. Precision applies to the whole route. Enclosed extensions reject either enabled tolerance even at intermediate nodes. Use `compact_only = false` and `allow_dense = true` to permit routes marked as materialized. Explicit `mesh_value_export` uses the exporter’s own target, attributes and budget checks.

Fusions F01–F06 are bounded alternatives for matching graph operations. An observed intermediate can require the separate operations, and `disable_fusion` requests the unfused computation. `mesh_plan_explain` reports selected conversions, routes, fusions, and admission bounds. Inspect `mesh_context_diagnostic` after a failing call before making other diagnostic-changing calls.

[Specialist registry](../specialists/index.md) · [Router and plans](../guides/graphs-and-plans.md) · [Composed operations](../guides/combining-specialists.md)

| Bridge | Request or entry point | Registry | Guard and result |
| --- | --- | --- | --- |
| B01 | `convert.modular_affine` | [S01](../specialists/S01.md) | Supply `bits` as U64 to bind the legacy coefficients to arithmetic modulo 2^bits. The legacy coefficients have checked signed 64-bit composition. |
| B02 | `convert.control_xor` | [S12](../specialists/S12.md) | Supply `bits` as U64 with width at least four. The four shared parities and their masks are stored at that explicit width. The context-bit and packed storage caps apply. |
| B03 | `convert.affine` | [S09](../specialists/S09.md) | The coordinate truth tables become a labelled diagonal GF(2) map. Pass an empty attribute list. Check packed storage for the resulting square map. |
| B04 | `convert.indicator` | [S13](../specialists/S13.md) | The factors become one Boolean indicator term. Pass an empty attribute list. Request `set.count` on the product set for an exact count. |
| B05 | `convert.tt` | [S18](../specialists/S18.md) | The term index becomes the TT bond. Pass an empty attribute list. Supported domains are Boolean, natural, Z, Q, and interval. Core storage and bond ranks are checked. |
| B06 | `convert.mpo` | [S19](../specialists/S19.md) | Each local output/input pair becomes an MPO coordinate. Pass an empty attribute list. The paired local dimensions and bond ranks determine storage. |
| B07 | `convert.walsh` | [S23](../specialists/S23.md) | Expand Z or Q monomials into exact Q Walsh coefficients and merge supports. Pass an empty attribute list. Subset expansion must fit the term and coefficient caps. |
| B08 | `convert.polynomial_boolean` | [S24](../specialists/S24.md) | Expand Z or Q characters into monomials in the input domain. Pass an empty attribute list. The subset expansion is bounded before execution. |
| B09 | `convert.cp` | [S23](../specialists/S23.md) | Encode each Z or Q monomial by its local Boolean-coordinate factors, including a scalar for an axisless constant. Pass an empty attribute list. |
| B10 | `convert.cp`, `convert.field`, `convert.function` | [S48](../specialists/S48.md), [S49](../specialists/S49.md) | The S48 separable-field route takes no attributes. The S49 routes take a U64 `component` label. Wrapping retains the supplied function, and extraction returns a retained reference in its original representation. A missing component is invalid. |
| B11 | `linear.to_kronecker` | [S47](../specialists/S47.md) | One local stencil term per axis is combined with identity factors on the other axes. Pass an empty attribute list. Checked local matrix sizes, rank and interval policy still apply. This route is also eligible for automatic input conversion. |
| B12 | `convert.rational` | [S08](../specialists/S08.md) | Embed integral scalars in Q with denominator one. Pass an empty attribute list. |
| B13 | `convert.interval` | [S08](../specialists/S08.md) | Use an enclosed policy and an empty attribute list. The finite binary64 result encloses the exact scalar. Finite-range overflow returns `MESH_RANGE`, and an unsupported rounding environment returns `MESH_GUARANTEE`. |
| B14 | `mesh_value_import` | [S15](../specialists/S15.md), [S22](../specialists/S22.md) | Use `mesh_value_import` with `function.dense_constant_certified@1` (`MeshCertifiedConstantI64Input`), `function.dense_product_certified@1` (`MeshCertifiedProductI64Input`), or `linear.dense_diagonal_certified@1` (`MeshCertifiedDiagonalI64Input`). Mesh checks every supplied signed 64-bit entry against the constant, supplied rank-one factors, or diagonal certificate. A mismatched certificate is invalid, and validation consumes work. |
| B15 | `field.materialize_tile`, `mesh_value_export` | [S15](../specialists/S15.md), [S49](../specialists/S49.md) | For CP export use `array/row-major-i64` or `array/row-major-f64` with U64 `offset` and `length`. Binary64 export also takes the string `rounding="nearest-even"`. Field tiles use `starts` and `sizes` U64 lists in axis order. Direct TT tiles require explicit dense permission. Labelled field wrappers take a U64 `component`. The tile returns a numeric-vector handle. Export or read the entries separately to obtain native bytes. |

### Graph fusion patterns

- F01 matches `function.multiply` followed by `function.sum`. `function.contract` on a pair of CP functions or tensor trains with compatible ordered axes.
- F02 matches `linear.apply` followed by `function.contract`. `linear.contract_applied` with operands in the order observation, operator, input. Supported pairs are CP and Kronecker or TT and MPO.
- F03 matches `function.condition` followed by `function.sum`. `function.sum_conditioned` using the `axes` and `indices` U64 lists from the condition request.
- F04 matches `map.compose` followed by `map.compare`. `map.compare_composed` on two composable shared-control XOR maps and the comparison map.
- F05 matches `distribution.normalize` followed by `distribution.expectation`. `distribution.expectation` over compatible CP, TT or factor-graph weights and an observable. The weight total must be positive. Multiple consumers can reuse a normalized value when its metadata certifies unit mass.
- F06 matches `field.project` followed by `field.materialize_tile`. `field.materialize_projected_tile` using the projection axes and the tile starts and sizes. The tile remains subject to explicit-output policy and limits.

### Cross-family operations

- For `function.pullback`, supply the observable first and the map second. Use a Walsh spectrum with a GF(2) affine map. For a bounded shared-control XOR map, supply a CP observable with matching ordered binary axes and N, Z, or Q coefficients. That CP pullback returns exact Q.
- For `function.contract`, use two CP functions or two tensor trains with identical ordered axis IDs, arities and arithmetic. For `distribution.expectation`, pass compatible weights first and the observable second. Normalization and expectation require verified nonnegative weights and a positive total.
- For an interaction response, `system.solve_family` on a nilpotent family returns a sparse Boolean-polynomial vector. `distribution.expectation` on that vector takes ordered U64 lists `numerators` and `denominators` for independent Bernoulli probabilities.
- For a rank-one response, use `system.observe` or `system.energy` with the observation vector or the row-major quadratic form. Request `function.extrema` on the resulting observable. The endpoint choice needs a certified denominator, and the energy maximum needs a positive semidefinite form.
