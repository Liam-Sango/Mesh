# Operations

Choose a request by its mathematical action. Each entry lists the accepted input order, output, required and optional attributes, registered guarantee and implementation IDs. A successful format match still requires valid metadata, precision and budget.

[Calling an operation](../../guides/calling-operations.md) · [Format connections](../formats/index.md) · [Conversions and fusions](../conversions.md)

| Request | Specialists | Implementations |
| --- | --- | --- |
| [`automata.evaluate_word`](automata.evaluate_word.md) | [S31](../../specialists/S31.md) | 1 |
| [`automata.repeat_word`](automata.repeat_word.md) | [S31](../../specialists/S31.md) | 1 |
| [`automata.total_length`](automata.total_length.md) | [S31](../../specialists/S31.md) | 1 |
| [`bounds.affine`](bounds.affine.md) | [S43](../../specialists/S43.md) | 1 |
| [`bounds.dot`](bounds.dot.md) | [S43](../../specialists/S43.md) | 1 |
| [`bounds.endpoint`](bounds.endpoint.md) | [S43](../../specialists/S43.md) | 1 |
| [`bounds.intersect`](bounds.intersect.md) | [S43](../../specialists/S43.md) | 1 |
| [`bounds.is_empty`](bounds.is_empty.md) | [S43](../../specialists/S43.md) | 1 |
| [`calculus.box_integral`](calculus.box_integral.md) | [S23](../../specialists/S23.md), [S26](../../specialists/S26.md) | 2 |
| [`calculus.definite_integral`](calculus.definite_integral.md) | [S25](../../specialists/S25.md), [S42](../../specialists/S42.md) | 4 |
| [`calculus.directional_derivative`](calculus.directional_derivative.md) | [S45](../../specialists/S45.md) | 1 |
| [`calculus.gradient`](calculus.gradient.md) | [S46](../../specialists/S46.md) | 1 |
| [`calculus.log_derivative_at_zero`](calculus.log_derivative_at_zero.md) | [S07](../../specialists/S07.md) | 1 |
| [`calculus.partial`](calculus.partial.md) | [S23](../../specialists/S23.md), [S25](../../specialists/S25.md), [S26](../../specialists/S26.md), [S42](../../specialists/S42.md) | 4 |
| [`calculus.sensitivity`](calculus.sensitivity.md) | [S27](../../specialists/S27.md) | 1 |
| [`calculus.vjp`](calculus.vjp.md) | [S46](../../specialists/S46.md) | 2 |
| [`constraints.count`](constraints.count.md) | [S11](../../specialists/S11.md), [S32](../../specialists/S32.md) | 2 |
| [`constraints.intersect`](constraints.intersect.md) | [S11](../../specialists/S11.md) | 1 |
| [`constraints.project`](constraints.project.md) | [S11](../../specialists/S11.md) | 1 |
| [`constraints.witness`](constraints.witness.md) | [S11](../../specialists/S11.md), [S32](../../specialists/S32.md), [S33](../../specialists/S33.md) | 3 |
| [`convert.affine`](convert.affine.md) | [S09](../../specialists/S09.md) | 1 |
| [`convert.control_xor`](convert.control_xor.md) | [S12](../../specialists/S12.md) | 1 |
| [`convert.cp`](convert.cp.md) | [S23](../../specialists/S23.md), [S48](../../specialists/S48.md) | 2 |
| [`convert.field`](convert.field.md) | [S49](../../specialists/S49.md) | 2 |
| [`convert.function`](convert.function.md) | [S49](../../specialists/S49.md) | 2 |
| [`convert.indicator`](convert.indicator.md) | [S13](../../specialists/S13.md) | 1 |
| [`convert.interval`](convert.interval.md) | [S08](../../specialists/S08.md) | 4 |
| [`convert.modular_affine`](convert.modular_affine.md) | [S01](../../specialists/S01.md) | 1 |
| [`convert.mpo`](convert.mpo.md) | [S19](../../specialists/S19.md) | 1 |
| [`convert.polynomial_boolean`](convert.polynomial_boolean.md) | [S24](../../specialists/S24.md) | 1 |
| [`convert.rational`](convert.rational.md) | [S08](../../specialists/S08.md) | 3 |
| [`convert.tt`](convert.tt.md) | [S18](../../specialists/S18.md) | 1 |
| [`convert.walsh`](convert.walsh.md) | [S23](../../specialists/S23.md) | 1 |
| [`count.add`](count.add.md) | [S08](../../specialists/S08.md) | 4 |
| [`count.compare`](count.compare.md) | [S08](../../specialists/S08.md) | 4 |
| [`count.materialize`](count.materialize.md) | [S08](../../specialists/S08.md) | 2 |
| [`count.scale_pow2`](count.scale_pow2.md) | [S08](../../specialists/S08.md) | 2 |
| [`count.subtract`](count.subtract.md) | [S08](../../specialists/S08.md) | 4 |
| [`distribution.cdf_prefix`](distribution.cdf_prefix.md) | [S38](../../specialists/S38.md) | 1 |
| [`distribution.condition`](distribution.condition.md) | [S37](../../specialists/S37.md) | 1 |
| [`distribution.evolve`](distribution.evolve.md) | [S37](../../specialists/S37.md) | 1 |
| [`distribution.expectation`](distribution.expectation.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S29](../../specialists/S29.md), [S33](../../specialists/S33.md), [S37](../../specialists/S37.md) | 6 |
| [`distribution.expectation_unit_mass`](distribution.expectation_unit_mass.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S33](../../specialists/S33.md) | 3 |
| [`distribution.moments12`](distribution.moments12.md) | [S02](../../specialists/S02.md), [S38](../../specialists/S38.md), [S39](../../specialists/S39.md) | 3 |
| [`distribution.normalize`](distribution.normalize.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S33](../../specialists/S33.md) | 3 |
| [`distribution.parity_odd`](distribution.parity_odd.md) | [S05](../../specialists/S05.md) | 1 |
| [`distribution.prefix_pmf`](distribution.prefix_pmf.md) | [S38](../../specialists/S38.md) | 1 |
| [`dynamics.event_count`](dynamics.event_count.md) | [S06](../../specialists/S06.md) | 1 |
| [`dynamics.summarize`](dynamics.summarize.md) | [S06](../../specialists/S06.md) | 1 |
| [`expression.evaluate`](expression.evaluate.md) | [S45](../../specialists/S45.md) | 1 |
| [`field.materialize_projected_tile`](field.materialize_projected_tile.md) | [S49](../../specialists/S49.md) | 3 |
| [`field.materialize_tile`](field.materialize_tile.md) | [S49](../../specialists/S49.md) | 3 |
| [`field.project`](field.project.md) | [S49](../../specialists/S49.md) | 4 |
| [`field.sample_points`](field.sample_points.md) | [S49](../../specialists/S49.md) | 3 |
| [`field.slice`](field.slice.md) | [S49](../../specialists/S49.md) | 4 |
| [`function.add`](function.add.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S26](../../specialists/S26.md) | 4 |
| [`function.condition`](function.condition.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S32](../../specialists/S32.md), [S34](../../specialists/S34.md) | 4 |
| [`function.contract`](function.contract.md) | [S15](../../specialists/S15.md), [S16](../../specialists/S16.md), [S18](../../specialists/S18.md), Core vectors | 4 |
| [`function.evaluate`](function.evaluate.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S24](../../specialists/S24.md), [S26](../../specialists/S26.md), [S27](../../specialists/S27.md), [S29](../../specialists/S29.md), [S32](../../specialists/S32.md), [S33](../../specialists/S33.md), [S34](../../specialists/S34.md), [S42](../../specialists/S42.md), [S48](../../specialists/S48.md) | 14 |
| [`function.evaluate_counts`](function.evaluate_counts.md) | [S16](../../specialists/S16.md) | 1 |
| [`function.extrema`](function.extrema.md) | [S27](../../specialists/S27.md), [S34](../../specialists/S34.md) | 2 |
| [`function.inner_mean`](function.inner_mean.md) | [S24](../../specialists/S24.md) | 1 |
| [`function.marginal`](function.marginal.md) | [S33](../../specialists/S33.md) | 1 |
| [`function.multiply`](function.multiply.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S24](../../specialists/S24.md), [S26](../../specialists/S26.md) | 5 |
| [`function.pullback`](function.pullback.md) | [S15](../../specialists/S15.md), [S24](../../specialists/S24.md) | 2 |
| [`function.sum`](function.sum.md) | [S15](../../specialists/S15.md), [S16](../../specialists/S16.md), [S18](../../specialists/S18.md), [S24](../../specialists/S24.md), [S33](../../specialists/S33.md), [S48](../../specialists/S48.md), Core vectors | 7 |
| [`function.sum_conditioned`](function.sum_conditioned.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md) | 2 |
| [`geometry.aabb_transform`](geometry.aabb_transform.md) | [S44](../../specialists/S44.md) | 1 |
| [`geometry.instance_bounds`](geometry.instance_bounds.md) | [S44](../../specialists/S44.md) | 1 |
| [`graph.path_total`](graph.path_total.md) | [S35](../../specialists/S35.md) | 2 |
| [`graph.reachability`](graph.reachability.md) | [S35](../../specialists/S35.md), [S36](../../specialists/S36.md) | 3 |
| [`graph.scc`](graph.scc.md) | [S36](../../specialists/S36.md) | 1 |
| [`graph.shortest_path`](graph.shortest_path.md) | [S35](../../specialists/S35.md) | 2 |
| [`graph.witness_path`](graph.witness_path.md) | [S36](../../specialists/S36.md) | 1 |
| [`linear.add`](linear.add.md) | [S20](../../specialists/S20.md), [S21](../../specialists/S21.md) | 2 |
| [`linear.apply`](linear.apply.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md), [S21](../../specialists/S21.md), [S22](../../specialists/S22.md), [S47](../../specialists/S47.md) | 7 |
| [`linear.compose`](linear.compose.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md), [S21](../../specialists/S21.md), [S22](../../specialists/S22.md) | 5 |
| [`linear.contract_applied`](linear.contract_applied.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md) | 2 |
| [`linear.rayleigh`](linear.rayleigh.md) | [S03](../../specialists/S03.md), [S47](../../specialists/S47.md) | 2 |
| [`linear.solve_tridiagonal`](linear.solve_tridiagonal.md) | [S22](../../specialists/S22.md) | 1 |
| [`linear.to_kronecker`](linear.to_kronecker.md) | [S47](../../specialists/S47.md) | 1 |
| [`linear.trace`](linear.trace.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md) | 3 |
| [`linear.transpose`](linear.transpose.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md), [S21](../../specialists/S21.md), [S22](../../specialists/S22.md) | 5 |
| [`map.compare`](map.compare.md) | [S01](../../specialists/S01.md), [S04](../../specialists/S04.md), [S12](../../specialists/S12.md) | 4 |
| [`map.compare_composed`](map.compare_composed.md) | [S12](../../specialists/S12.md) | 1 |
| [`map.compose`](map.compose.md) | [S01](../../specialists/S01.md), [S04](../../specialists/S04.md), [S09](../../specialists/S09.md), [S10](../../specialists/S10.md), [S12](../../specialists/S12.md), [S44](../../specialists/S44.md) | 7 |
| [`map.count_constraints`](map.count_constraints.md) | [S12](../../specialists/S12.md) | 1 |
| [`map.evaluate`](map.evaluate.md) | [S09](../../specialists/S09.md), [S10](../../specialists/S10.md), [S12](../../specialists/S12.md), [S44](../../specialists/S44.md) | 4 |
| [`map.image_count`](map.image_count.md) | [S09](../../specialists/S09.md), [S10](../../specialists/S10.md) | 2 |
| [`map.preimage_count`](map.preimage_count.md) | [S09](../../specialists/S09.md), [S10](../../specialists/S10.md) | 2 |
| [`math.add`](math.add.md) | [S25](../../specialists/S25.md) | 1 |
| [`math.multiply`](math.multiply.md) | [S25](../../specialists/S25.md) | 1 |
| [`optimization.loss`](optimization.loss.md) | [S50](../../specialists/S50.md) | 2 |
| [`optimization.ridge_solve`](optimization.ridge_solve.md) | [S50](../../specialists/S50.md) | 1 |
| [`polynomial.evaluate`](polynomial.evaluate.md) | [S25](../../specialists/S25.md), [S40](../../specialists/S40.md) | 4 |
| [`polynomial.interpolate`](polynomial.interpolate.md) | [S40](../../specialists/S40.md) | 1 |
| [`polynomial.to_monomial`](polynomial.to_monomial.md) | [S40](../../specialists/S40.md) | 1 |
| [`predicate.and`](predicate.and.md) | [S32](../../specialists/S32.md) | 1 |
| [`predicate.not`](predicate.not.md) | [S32](../../specialists/S32.md) | 1 |
| [`predicate.or`](predicate.or.md) | [S32](../../specialists/S32.md) | 1 |
| [`relation.compose`](relation.compose.md) | [S14](../../specialists/S14.md) | 1 |
| [`relation.endpoint`](relation.endpoint.md) | [S14](../../specialists/S14.md) | 1 |
| [`relation.power`](relation.power.md) | [S14](../../specialists/S14.md) | 1 |
| [`sequence.advance`](sequence.advance.md) | [S30](../../specialists/S30.md) | 1 |
| [`sequence.prefix_sum`](sequence.prefix_sum.md) | [S30](../../specialists/S30.md) | 1 |
| [`sequence.term`](sequence.term.md) | [S30](../../specialists/S30.md) | 1 |
| [`set.contains`](set.contains.md) | [S13](../../specialists/S13.md) | 1 |
| [`set.count`](set.count.md) | [S13](../../specialists/S13.md) | 1 |
| [`set.intersect`](set.intersect.md) | [S13](../../specialists/S13.md) | 1 |
| [`set.map_coordinatewise`](set.map_coordinatewise.md) | [S13](../../specialists/S13.md) | 1 |
| [`signal.convolve`](signal.convolve.md) | [S41](../../specialists/S41.md) | 1 |
| [`signal.filter`](signal.filter.md) | [S48](../../specialists/S48.md) | 2 |
| [`spectral.hypercube_inverse`](spectral.hypercube_inverse.md) | [S24](../../specialists/S24.md) | 1 |
| [`spectral.hypercube_laplacian`](spectral.hypercube_laplacian.md) | [S24](../../specialists/S24.md) | 1 |
| [`spectral.noise`](spectral.noise.md) | [S24](../../specialists/S24.md) | 1 |
| [`spectral.ntt`](spectral.ntt.md) | [S41](../../specialists/S41.md) | 1 |
| [`stats.merge`](stats.merge.md) | [S39](../../specialists/S39.md) | 1 |
| [`stats.summarize`](stats.summarize.md) | [S39](../../specialists/S39.md) | 1 |
| [`system.energy`](system.energy.md) | [S27](../../specialists/S27.md) | 1 |
| [`system.observe`](system.observe.md) | [S27](../../specialists/S27.md), [S28](../../specialists/S28.md) | 3 |
| [`system.solve_family`](system.solve_family.md) | [S27](../../specialists/S27.md), [S29](../../specialists/S29.md) | 2 |
| [`system.solve_updated`](system.solve_updated.md) | [S28](../../specialists/S28.md) | 1 |
| [`vector.entry`](vector.entry.md) | Core vectors | 1 |
