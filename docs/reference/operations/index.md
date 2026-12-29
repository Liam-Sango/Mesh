# Operations

252 requests cover 394 implementations. Of 687 independent test signatures and 675 prepared benchmark signatures, 654 occur in both. Each signature records the implementation, ordered operand domains, result format, domain and guarantee. [How to interpret the evidence](../../guides/extracting-results.md#read-an-operation-table)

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
| [`calculus.hvp`](calculus.hvp.md) | [S86](../../specialists/S86.md) | 1 |
| [`calculus.log_derivative_at_zero`](calculus.log_derivative_at_zero.md) | [S07](../../specialists/S07.md) | 1 |
| [`calculus.partial`](calculus.partial.md) | [S23](../../specialists/S23.md), [S25](../../specialists/S25.md), [S26](../../specialists/S26.md), [S42](../../specialists/S42.md) | 4 |
| [`calculus.sensitivity`](calculus.sensitivity.md) | [S27](../../specialists/S27.md) | 1 |
| [`calculus.vjp`](calculus.vjp.md) | [S46](../../specialists/S46.md) | 2 |
| [`chebyshev.evaluate`](chebyshev.evaluate.md) | [S84](../../specialists/S84.md) | 1 |
| [`circuit.prepare`](circuit.prepare.md) | [S59](../../specialists/S59.md) | 1 |
| [`circuit.sample`](circuit.sample.md) | [S59](../../specialists/S59.md) | 1 |
| [`circuit.total`](circuit.total.md) | [S56](../../specialists/S56.md) | 1 |
| [`circuit.witness`](circuit.witness.md) | [S56](../../specialists/S56.md) | 1 |
| [`constraints.count`](constraints.count.md) | [S11](../../specialists/S11.md), [S32](../../specialists/S32.md) | 2 |
| [`constraints.intersect`](constraints.intersect.md) | [S11](../../specialists/S11.md) | 1 |
| [`constraints.project`](constraints.project.md) | [S11](../../specialists/S11.md) | 1 |
| [`constraints.witness`](constraints.witness.md) | [S11](../../specialists/S11.md), [S32](../../specialists/S32.md), [S33](../../specialists/S33.md) | 3 |
| [`contraction.enclose`](contraction.enclose.md) | [S97](../../specialists/S97.md) | 1 |
| [`contraction.point`](contraction.point.md) | [S97](../../specialists/S97.md) | 1 |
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
| [`distribution.lump_rewards`](distribution.lump_rewards.md) | [S62](../../specialists/S62.md) | 1 |
| [`distribution.moments12`](distribution.moments12.md) | [S02](../../specialists/S02.md), [S38](../../specialists/S38.md), [S39](../../specialists/S39.md) | 3 |
| [`distribution.normalize`](distribution.normalize.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S33](../../specialists/S33.md) | 3 |
| [`distribution.parity_odd`](distribution.parity_odd.md) | [S05](../../specialists/S05.md) | 1 |
| [`distribution.prefix_pmf`](distribution.prefix_pmf.md) | [S38](../../specialists/S38.md) | 1 |
| [`distribution.quotient`](distribution.quotient.md) | [S62](../../specialists/S62.md) | 1 |
| [`dynamics.event_count`](dynamics.event_count.md) | [S06](../../specialists/S06.md) | 1 |
| [`dynamics.summarize`](dynamics.summarize.md) | [S06](../../specialists/S06.md) | 1 |
| [`expression.evaluate`](expression.evaluate.md) | [S45](../../specialists/S45.md) | 1 |
| [`field.materialize_projected_tile`](field.materialize_projected_tile.md) | [S49](../../specialists/S49.md) | 3 |
| [`field.materialize_tile`](field.materialize_tile.md) | [S49](../../specialists/S49.md) | 3 |
| [`field.project`](field.project.md) | [S49](../../specialists/S49.md) | 4 |
| [`field.sample_points`](field.sample_points.md) | [S49](../../specialists/S49.md) | 3 |
| [`field.slice`](field.slice.md) | [S49](../../specialists/S49.md) | 4 |
| [`frontier.bdd`](frontier.bdd.md) | [S57](../../specialists/S57.md) | 1 |
| [`frontier.compile`](frontier.compile.md) | [S57](../../specialists/S57.md) | 1 |
| [`function.add`](function.add.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S26](../../specialists/S26.md), [S60](../../specialists/S60.md) | 5 |
| [`function.condition`](function.condition.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S32](../../specialists/S32.md), [S34](../../specialists/S34.md) | 4 |
| [`function.contract`](function.contract.md) | [S15](../../specialists/S15.md), [S16](../../specialists/S16.md), [S18](../../specialists/S18.md), Core vectors | 4 |
| [`function.evaluate`](function.evaluate.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S24](../../specialists/S24.md), [S26](../../specialists/S26.md), [S27](../../specialists/S27.md), [S29](../../specialists/S29.md), [S32](../../specialists/S32.md), [S33](../../specialists/S33.md), [S34](../../specialists/S34.md), [S42](../../specialists/S42.md), [S48](../../specialists/S48.md), [S60](../../specialists/S60.md) | 15 |
| [`function.evaluate_counts`](function.evaluate_counts.md) | [S16](../../specialists/S16.md) | 1 |
| [`function.extrema`](function.extrema.md) | [S27](../../specialists/S27.md), [S34](../../specialists/S34.md) | 2 |
| [`function.inner_mean`](function.inner_mean.md) | [S24](../../specialists/S24.md) | 1 |
| [`function.marginal`](function.marginal.md) | [S33](../../specialists/S33.md) | 1 |
| [`function.multiply`](function.multiply.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md), [S23](../../specialists/S23.md), [S24](../../specialists/S24.md), [S26](../../specialists/S26.md), [S60](../../specialists/S60.md) | 6 |
| [`function.pullback`](function.pullback.md) | [S15](../../specialists/S15.md), [S24](../../specialists/S24.md) | 2 |
| [`function.sum`](function.sum.md) | [S15](../../specialists/S15.md), [S16](../../specialists/S16.md), [S18](../../specialists/S18.md), [S24](../../specialists/S24.md), [S33](../../specialists/S33.md), [S48](../../specialists/S48.md), [S60](../../specialists/S60.md), Core vectors | 8 |
| [`function.sum_conditioned`](function.sum_conditioned.md) | [S15](../../specialists/S15.md), [S18](../../specialists/S18.md) | 2 |
| [`function.weighted_sum`](function.weighted_sum.md) | [S60](../../specialists/S60.md) | 1 |
| [`geometry.aabb_transform`](geometry.aabb_transform.md) | [S44](../../specialists/S44.md) | 1 |
| [`geometry.instance_bounds`](geometry.instance_bounds.md) | [S44](../../specialists/S44.md) | 1 |
| [`graph.path_total`](graph.path_total.md) | [S35](../../specialists/S35.md) | 2 |
| [`graph.reachability`](graph.reachability.md) | [S35](../../specialists/S35.md), [S36](../../specialists/S36.md) | 3 |
| [`graph.scc`](graph.scc.md) | [S36](../../specialists/S36.md) | 1 |
| [`graph.shortest_path`](graph.shortest_path.md) | [S35](../../specialists/S35.md) | 2 |
| [`graph.witness_path`](graph.witness_path.md) | [S36](../../specialists/S36.md) | 1 |
| [`group.orbits`](group.orbits.md) | [S63](../../specialists/S63.md) | 1 |
| [`haar.analyze`](haar.analyze.md) | [S80](../../specialists/S80.md) | 1 |
| [`haar.error`](haar.error.md) | [S80](../../specialists/S80.md) | 1 |
| [`haar.point`](haar.point.md) | [S80](../../specialists/S80.md) | 1 |
| [`haar.reconstruct`](haar.reconstruct.md) | [S80](../../specialists/S80.md) | 1 |
| [`haar.sparse`](haar.sparse.md) | [S80](../../specialists/S80.md) | 1 |
| [`haar.threshold`](haar.threshold.md) | [S80](../../specialists/S80.md) | 1 |
| [`histogram.argmax`](histogram.argmax.md) | [S61](../../specialists/S61.md) | 1 |
| [`histogram.argmin`](histogram.argmin.md) | [S61](../../specialists/S61.md) | 1 |
| [`histogram.max`](histogram.max.md) | [S61](../../specialists/S61.md) | 1 |
| [`histogram.min`](histogram.min.md) | [S61](../../specialists/S61.md) | 1 |
| [`histogram.sum`](histogram.sum.md) | [S61](../../specialists/S61.md) | 1 |
| [`hmatrix.add`](hmatrix.add.md) | [S82](../../specialists/S82.md) | 1 |
| [`hmatrix.dense`](hmatrix.dense.md) | [S82](../../specialists/S82.md) | 1 |
| [`hmatrix.factor`](hmatrix.factor.md) | [S82](../../specialists/S82.md) | 1 |
| [`hmatrix.hstack`](hmatrix.hstack.md) | [S82](../../specialists/S82.md) | 1 |
| [`hmatrix.matvec`](hmatrix.matvec.md) | [S82](../../specialists/S82.md) | 1 |
| [`hmatrix.multiply`](hmatrix.multiply.md) | [S82](../../specialists/S82.md) | 1 |
| [`hmatrix.vstack`](hmatrix.vstack.md) | [S82](../../specialists/S82.md) | 1 |
| [`implicit.directional`](implicit.directional.md) | [S87](../../specialists/S87.md) | 1 |
| [`inference.bag`](inference.bag.md) | [S51](../../specialists/S51.md) | 1 |
| [`inference.condition`](inference.condition.md) | [S53](../../specialists/S53.md) | 1 |
| [`inference.marginal`](inference.marginal.md) | [S52](../../specialists/S52.md) | 1 |
| [`inference.normalize`](inference.normalize.md) | [S54](../../specialists/S54.md) | 1 |
| [`inference.prepare`](inference.prepare.md) | [S52](../../specialists/S52.md) | 1 |
| [`inference.statistics`](inference.statistics.md) | [S54](../../specialists/S54.md) | 1 |
| [`inference.topk`](inference.topk.md) | [S55](../../specialists/S55.md) | 1 |
| [`inference.total`](inference.total.md) | [S52](../../specialists/S52.md) | 1 |
| [`inference.validate`](inference.validate.md) | [S51](../../specialists/S51.md) | 1 |
| [`inference.witness`](inference.witness.md) | [S53](../../specialists/S53.md) | 1 |
| [`jet.add`](jet.add.md) | [S79](../../specialists/S79.md) | 1 |
| [`jet.build`](jet.build.md) | [S79](../../specialists/S79.md) | 1 |
| [`jet.compose`](jet.compose.md) | [S79](../../specialists/S79.md) | 1 |
| [`jet.derivative`](jet.derivative.md) | [S79](../../specialists/S79.md) | 1 |
| [`jet.multiply`](jet.multiply.md) | [S79](../../specialists/S79.md) | 1 |
| [`jet.reciprocal`](jet.reciprocal.md) | [S79](../../specialists/S79.md) | 1 |
| [`linear.add`](linear.add.md) | [S20](../../specialists/S20.md), [S21](../../specialists/S21.md) | 2 |
| [`linear.apply`](linear.apply.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md), [S21](../../specialists/S21.md), [S22](../../specialists/S22.md), [S47](../../specialists/S47.md) | 7 |
| [`linear.block_apply`](linear.block_apply.md) | [S64](../../specialists/S64.md) | 1 |
| [`linear.block_trace`](linear.block_trace.md) | [S64](../../specialists/S64.md) | 1 |
| [`linear.certify_inverse`](linear.certify_inverse.md) | [S74](../../specialists/S74.md) | 1 |
| [`linear.cg`](linear.cg.md) | [S69](../../specialists/S69.md) | 1 |
| [`linear.compose`](linear.compose.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md), [S21](../../specialists/S21.md), [S22](../../specialists/S22.md) | 5 |
| [`linear.condense`](linear.condense.md) | [S72](../../specialists/S72.md) | 1 |
| [`linear.contract_applied`](linear.contract_applied.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md) | 2 |
| [`linear.describe_pattern`](linear.describe_pattern.md) | [S66](../../specialists/S66.md) | 1 |
| [`linear.determinant`](linear.determinant.md) | [S64](../../specialists/S64.md), [S71](../../specialists/S71.md) | 2 |
| [`linear.elimination_pattern`](linear.elimination_pattern.md) | [S66](../../specialists/S66.md) | 1 |
| [`linear.gmres`](linear.gmres.md) | [S70](../../specialists/S70.md) | 1 |
| [`linear.ldlt`](linear.ldlt.md) | [S67](../../specialists/S67.md) | 1 |
| [`linear.qr_apply`](linear.qr_apply.md) | [S68](../../specialists/S68.md) | 1 |
| [`linear.qr_factor`](linear.qr_factor.md) | [S68](../../specialists/S68.md) | 1 |
| [`linear.qr_norms`](linear.qr_norms.md) | [S68](../../specialists/S68.md) | 1 |
| [`linear.qr_solve`](linear.qr_solve.md) | [S68](../../specialists/S68.md) | 1 |
| [`linear.qr_transpose`](linear.qr_transpose.md) | [S68](../../specialists/S68.md) | 1 |
| [`linear.rayleigh`](linear.rayleigh.md) | [S03](../../specialists/S03.md), [S47](../../specialists/S47.md) | 2 |
| [`linear.schur_solve`](linear.schur_solve.md) | [S72](../../specialists/S72.md) | 1 |
| [`linear.solve`](linear.solve.md) | [S64](../../specialists/S64.md), [S67](../../specialists/S67.md), [S71](../../specialists/S71.md) | 3 |
| [`linear.solve_tridiagonal`](linear.solve_tridiagonal.md) | [S22](../../specialists/S22.md) | 1 |
| [`linear.to_kronecker`](linear.to_kronecker.md) | [S47](../../specialists/S47.md) | 1 |
| [`linear.trace`](linear.trace.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md) | 3 |
| [`linear.transpose`](linear.transpose.md) | [S17](../../specialists/S17.md), [S19](../../specialists/S19.md), [S20](../../specialists/S20.md), [S21](../../specialists/S21.md), [S22](../../specialists/S22.md) | 5 |
| [`lp.maximize`](lp.maximize.md) | [S89](../../specialists/S89.md) | 1 |
| [`lp.value`](lp.value.md) | [S89](../../specialists/S89.md) | 1 |
| [`map.compare`](map.compare.md) | [S01](../../specialists/S01.md), [S04](../../specialists/S04.md), [S12](../../specialists/S12.md) | 4 |
| [`map.compare_composed`](map.compare_composed.md) | [S12](../../specialists/S12.md) | 1 |
| [`map.compose`](map.compose.md) | [S01](../../specialists/S01.md), [S04](../../specialists/S04.md), [S09](../../specialists/S09.md), [S10](../../specialists/S10.md), [S12](../../specialists/S12.md), [S44](../../specialists/S44.md) | 7 |
| [`map.count_constraints`](map.count_constraints.md) | [S12](../../specialists/S12.md) | 1 |
| [`map.evaluate`](map.evaluate.md) | [S09](../../specialists/S09.md), [S10](../../specialists/S10.md), [S12](../../specialists/S12.md), [S44](../../specialists/S44.md) | 4 |
| [`map.image_count`](map.image_count.md) | [S09](../../specialists/S09.md), [S10](../../specialists/S10.md) | 2 |
| [`map.preimage_count`](map.preimage_count.md) | [S09](../../specialists/S09.md), [S10](../../specialists/S10.md) | 2 |
| [`math.add`](math.add.md) | [S25](../../specialists/S25.md) | 1 |
| [`math.multiply`](math.multiply.md) | [S25](../../specialists/S25.md) | 1 |
| [`matroid.graphic_basis`](matroid.graphic_basis.md) | [S95](../../specialists/S95.md) | 1 |
| [`matroid.graphic_independent`](matroid.graphic_independent.md) | [S95](../../specialists/S95.md) | 1 |
| [`matroid.linear_basis`](matroid.linear_basis.md) | [S95](../../specialists/S95.md) | 1 |
| [`matroid.linear_independent`](matroid.linear_independent.md) | [S95](../../specialists/S95.md) | 1 |
| [`moments.apply`](moments.apply.md) | [S91](../../specialists/S91.md) | 1 |
| [`moments.get`](moments.get.md) | [S91](../../specialists/S91.md) | 1 |
| [`monte.estimate`](monte.estimate.md) | [S100](../../specialists/S100.md) | 1 |
| [`network.energy`](network.energy.md) | [S75](../../specialists/S75.md) | 1 |
| [`network.potential`](network.potential.md) | [S75](../../specialists/S75.md) | 1 |
| [`network.resistance`](network.resistance.md) | [S75](../../specialists/S75.md) | 1 |
| [`optimization.loss`](optimization.loss.md) | [S50](../../specialists/S50.md) | 2 |
| [`optimization.ridge_solve`](optimization.ridge_solve.md) | [S50](../../specialists/S50.md) | 1 |
| [`parse.count`](parse.count.md) | [S92](../../specialists/S92.md) | 1 |
| [`parse.feasible`](parse.feasible.md) | [S92](../../specialists/S92.md) | 1 |
| [`parse.gradient`](parse.gradient.md) | [S92](../../specialists/S92.md) | 1 |
| [`parse.inside`](parse.inside.md) | [S92](../../specialists/S92.md) | 1 |
| [`parse.minimum`](parse.minimum.md) | [S92](../../specialists/S92.md) | 1 |
| [`parse.traceback`](parse.traceback.md) | [S92](../../specialists/S92.md) | 1 |
| [`polynomial.evaluate`](polynomial.evaluate.md) | [S25](../../specialists/S25.md), [S40](../../specialists/S40.md) | 4 |
| [`polynomial.interpolate`](polynomial.interpolate.md) | [S40](../../specialists/S40.md) | 1 |
| [`polynomial.to_monomial`](polynomial.to_monomial.md) | [S40](../../specialists/S40.md) | 1 |
| [`polynomial.tree_build`](polynomial.tree_build.md) | [S76](../../specialists/S76.md) | 1 |
| [`polynomial.tree_evaluate`](polynomial.tree_evaluate.md) | [S76](../../specialists/S76.md) | 1 |
| [`polynomial.tree_interpolate`](polynomial.tree_interpolate.md) | [S76](../../specialists/S76.md) | 1 |
| [`population.factorial`](population.factorial.md) | [S65](../../specialists/S65.md) | 1 |
| [`population.moments`](population.moments.md) | [S65](../../specialists/S65.md) | 1 |
| [`population.ordinary`](population.ordinary.md) | [S65](../../specialists/S65.md) | 1 |
| [`predicate.and`](predicate.and.md) | [S32](../../specialists/S32.md) | 1 |
| [`predicate.not`](predicate.not.md) | [S32](../../specialists/S32.md) | 1 |
| [`predicate.or`](predicate.or.md) | [S32](../../specialists/S32.md) | 1 |
| [`projection.apply`](projection.apply.md) | [S83](../../specialists/S83.md) | 1 |
| [`projection.residual`](projection.residual.md) | [S83](../../specialists/S83.md) | 1 |
| [`proximal.solve`](proximal.solve.md) | [S90](../../specialists/S90.md) | 1 |
| [`quadratic.optimality`](quadratic.optimality.md) | [S88](../../specialists/S88.md) | 1 |
| [`quadrature.integrate`](quadrature.integrate.md) | [S96](../../specialists/S96.md) | 1 |
| [`reduced.build`](reduced.build.md) | [S85](../../specialists/S85.md) | 1 |
| [`reduced.error`](reduced.error.md) | [S85](../../specialists/S85.md) | 1 |
| [`reduced.lift`](reduced.lift.md) | [S85](../../specialists/S85.md) | 1 |
| [`reduced.state`](reduced.state.md) | [S85](../../specialists/S85.md) | 1 |
| [`relation.compose`](relation.compose.md) | [S14](../../specialists/S14.md) | 1 |
| [`relation.endpoint`](relation.endpoint.md) | [S14](../../specialists/S14.md) | 1 |
| [`relation.power`](relation.power.md) | [S14](../../specialists/S14.md) | 1 |
| [`rounding.compress`](rounding.compress.md) | [S81](../../specialists/S81.md) | 1 |
| [`rounding.error`](rounding.error.md) | [S81](../../specialists/S81.md) | 1 |
| [`rounding.train`](rounding.train.md) | [S81](../../specialists/S81.md) | 1 |
| [`sequence.advance`](sequence.advance.md) | [S30](../../specialists/S30.md) | 1 |
| [`sequence.prefix_sum`](sequence.prefix_sum.md) | [S30](../../specialists/S30.md) | 1 |
| [`sequence.term`](sequence.term.md) | [S30](../../specialists/S30.md) | 1 |
| [`series.add`](series.add.md) | [S77](../../specialists/S77.md) | 1 |
| [`series.exp`](series.exp.md) | [S77](../../specialists/S77.md) | 1 |
| [`series.log`](series.log.md) | [S77](../../specialists/S77.md) | 1 |
| [`series.multiply`](series.multiply.md) | [S77](../../specialists/S77.md) | 1 |
| [`series.reciprocal`](series.reciprocal.md) | [S77](../../specialists/S77.md) | 1 |
| [`set.contains`](set.contains.md) | [S13](../../specialists/S13.md), [S58](../../specialists/S58.md) | 2 |
| [`set.count`](set.count.md) | [S13](../../specialists/S13.md), [S58](../../specialists/S58.md) | 2 |
| [`set.enumerate`](set.enumerate.md) | [S58](../../specialists/S58.md) | 1 |
| [`set.intersect`](set.intersect.md) | [S13](../../specialists/S13.md) | 1 |
| [`set.intersection`](set.intersection.md) | [S58](../../specialists/S58.md) | 1 |
| [`set.map_coordinatewise`](set.map_coordinatewise.md) | [S13](../../specialists/S13.md) | 1 |
| [`set.union`](set.union.md) | [S58](../../specialists/S58.md) | 1 |
| [`set.witness`](set.witness.md) | [S58](../../specialists/S58.md) | 1 |
| [`signal.convolve`](signal.convolve.md) | [S41](../../specialists/S41.md) | 1 |
| [`signal.convolve_integer`](signal.convolve_integer.md) | [S78](../../specialists/S78.md) | 1 |
| [`signal.convolve_p1811939329`](signal.convolve_p1811939329.md) | [S78](../../specialists/S78.md) | 1 |
| [`signal.convolve_p2013265921`](signal.convolve_p2013265921.md) | [S78](../../specialists/S78.md) | 1 |
| [`signal.filter`](signal.filter.md) | [S48](../../specialists/S48.md) | 2 |
| [`spectral.hypercube_inverse`](spectral.hypercube_inverse.md) | [S24](../../specialists/S24.md) | 1 |
| [`spectral.hypercube_laplacian`](spectral.hypercube_laplacian.md) | [S24](../../specialists/S24.md) | 1 |
| [`spectral.noise`](spectral.noise.md) | [S24](../../specialists/S24.md) | 1 |
| [`spectral.ntt`](spectral.ntt.md) | [S41](../../specialists/S41.md) | 1 |
| [`stats.merge`](stats.merge.md) | [S39](../../specialists/S39.md) | 1 |
| [`stats.summarize`](stats.summarize.md) | [S39](../../specialists/S39.md) | 1 |
| [`subset.mobius`](subset.mobius.md) | [S94](../../specialists/S94.md) | 1 |
| [`subset.zeta`](subset.zeta.md) | [S94](../../specialists/S94.md) | 1 |
| [`support.affine`](support.affine.md) | [S99](../../specialists/S99.md) | 1 |
| [`support.bounded`](support.bounded.md) | [S99](../../specialists/S99.md) | 1 |
| [`support.hull`](support.hull.md) | [S99](../../specialists/S99.md) | 1 |
| [`support.pullback`](support.pullback.md) | [S99](../../specialists/S99.md) | 1 |
| [`support.sum`](support.sum.md) | [S99](../../specialists/S99.md) | 1 |
| [`support.value`](support.value.md) | [S99](../../specialists/S99.md) | 1 |
| [`support.vertices`](support.vertices.md) | [S99](../../specialists/S99.md) | 1 |
| [`sylvester.prepare`](sylvester.prepare.md) | [S73](../../specialists/S73.md) | 1 |
| [`sylvester.solve`](sylvester.solve.md) | [S73](../../specialists/S73.md) | 1 |
| [`system.energy`](system.energy.md) | [S27](../../specialists/S27.md) | 1 |
| [`system.observe`](system.observe.md) | [S27](../../specialists/S27.md), [S28](../../specialists/S28.md) | 3 |
| [`system.solve_family`](system.solve_family.md) | [S27](../../specialists/S27.md), [S29](../../specialists/S29.md) | 2 |
| [`system.solve_updated`](system.solve_updated.md) | [S28](../../specialists/S28.md) | 1 |
| [`taylor.advance`](taylor.advance.md) | [S98](../../specialists/S98.md) | 1 |
| [`tree.best`](tree.best.md) | [S93](../../specialists/S93.md) | 1 |
| [`tree.weight`](tree.weight.md) | [S93](../../specialists/S93.md) | 1 |
| [`tree.witness`](tree.witness.md) | [S93](../../specialists/S93.md) | 1 |
| [`vector.entry`](vector.entry.md) | Core vectors | 1 |
