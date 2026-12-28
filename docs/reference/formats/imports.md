# Typed import selectors

The registration suite exercises 97 selectors. Use the literal selector in the first column with `mesh_value_import`. Pass a pointer to one descriptor and its exact `sizeof`. Follow the type link for the declaration. Different selectors can produce the same stored format.

The certified dense imports check the supplied structure against explicit entries. Include that scan when measuring setup. The enclosed Markov and Woodbury selectors take exact rational descriptions even though the resulting computation uses enclosures.

For integer CP use the explicit `function.cp@1/i64-input` selector. Tropical `MeshCpInput` requires `MESH_DOMAIN_MINPLUS`. The plain field selector recognizes the vector descriptor by size only when the two C layouts have distinct sizes. For portable code use `field.cp_or_tt@1/vector-input` for a vector field.

For [factor inference](../../mathematics/inference.md), the same `MeshInferenceInput` descriptor can produce three different handles. Tree import includes validation. Messages import includes validation and preparation. Import the model once and retain a checked tree or prepared messages for repeated calls.

[Import walkthrough](../../guides/importing-data.md) · [Format compatibility](index.md)

| Selector | C input | Stored format |
| --- | --- | --- |
| `automata.weighted@1` | [MeshDeterministicAutomatonInput](../types/formats-process.md#meshdeterministicautomatoninput) | `automata.weighted@1` |
| `automata.weighted@1/numeric-input` | [MeshWeightedAutomatonInput](../types/formats-process.md#meshweightedautomatoninput) | `automata.weighted@1` |
| `bool.affine@1` | [MeshAffineGF2Input](../types/formats-discrete.md#meshaffinegf2input) | `bool.affine@1` |
| `bool.constraints@1` | [MeshConstraintsInput](../types/formats-discrete.md#meshconstraintsinput) | `bool.constraints@1` |
| `bool.control_xor@1` | [MeshControlXorInput](../types/formats-discrete.md#meshcontrolxorinput) | `bool.control_xor@1` |
| `bool.robdd@1` | [MeshBddInput](../types/formats-structured_discrete.md#meshbddinput) | `bool.robdd@1` |
| `bool.unary_product@1` | [MeshUnaryInput](../types/formats-discrete.md#meshunaryinput) | `bool.unary_product@1` |
| `bounds.affine_map@1` | [MeshAffineBoundsInput](../types/formats-bounds.md#meshaffineboundsinput) | `bounds.affine_map@1` |
| `bounds.box@1` | [MeshBoxInput](../types/formats-bounds.md#meshboxinput) | `bounds.box@1` |
| `circuit@1` | [MeshCircuitInput](../types/formats-circuit.md#meshcircuitinput) | `circuit@1` |
| `count.dyadic_sparse@1` | [MeshDyadicCountInput](../types/formats-arithmetic.md#meshdyadiccountinput) | `count.dyadic_sparse@1` |
| `distribution.bernoulli_pgf@1` | [MeshBernoulliPgfInput](../types/formats-process.md#meshbernoullipgfinput) | `distribution.bernoulli_pgf@1` |
| `distribution.bernoulli_pgf@1/interval-input` | [MeshBernoulliIntervalPgfInput](../types/formats-process.md#meshbernoulliintervalpgfinput) | `distribution.bernoulli_pgf@1` |
| `distribution.markov@1` | [MeshMarkovRationalInput](../types/formats-process.md#meshmarkovrationalinput) | `distribution.markov@1` |
| `distribution.markov@1/enclosed-input` | [MeshMarkovRationalInput](../types/formats-process.md#meshmarkovrationalinput) | `distribution.markov@1` |
| `expression.dag@1` | [MeshExpressionInput](../types/formats-expression.md#meshexpressioninput) | `expression.dag@1` |
| `factor.graph@1` | [MeshFactorGraphInput](../types/formats-structured_discrete.md#meshfactorgraphinput) | `factor.graph@1` |
| `factor.graph@1/observable-input` | [MeshFactorGraphInput](../types/formats-structured_discrete.md#meshfactorgraphinput) | `factor.graph@1` |
| `field.cp_or_tt@1` | [MeshStructuredFieldInput](../types/formats-structured_fields.md#meshstructuredfieldinput) or [MeshStructuredVectorFieldInput](../types/formats-structured_fields.md#meshstructuredvectorfieldinput) | `field.cp_or_tt@1` |
| `field.cp_or_tt@1/vector-input` | [MeshStructuredVectorFieldInput](../types/formats-structured_fields.md#meshstructuredvectorfieldinput) | `field.cp_or_tt@1` |
| `field.piecewise_polynomial@1` | [MeshPiecewisePolynomialInput](../types/formats-structured_fields.md#meshpiecewisepolynomialinput) | `field.piecewise_polynomial@1` |
| `field.separable_discrete@1` | [MeshSeparableFieldInput](../types/formats-grid.md#meshseparablefieldinput) | `field.separable_discrete@1` |
| `frontier@1` | [MeshFrontierInput](../types/formats-circuit.md#meshfrontierinput) | `frontier@1` |
| `function.add@1` | [MeshAddInput](../types/formats-diagrams.md#meshaddinput) | `function.add@1` |
| `function.continuous_cp@1` | [MeshContinuousCpInput](../types/formats-polynomial.md#meshcontinuouscpinput) | `function.continuous_cp@1` |
| `function.cp@1` | [MeshCpInput](../types/formats-separated.md#meshcpinput) or [MeshCpI64Input](../types/mesh.md#meshcpi64input) | `function.cp@1` |
| `function.cp@1/i64-input` | [MeshCpI64Input](../types/mesh.md#meshcpi64input) | `function.cp@1` |
| `function.cp_tropical@1` | [MeshCpInput](../types/formats-separated.md#meshcpinput) or [MeshTropicalI64Input](../types/formats-separated.md#meshtropicali64input) | `function.cp_tropical@1` |
| `function.dense_constant_certified@1` | [MeshCertifiedConstantI64Input](../types/formats-separated.md#meshcertifiedconstanti64input) | `function.cp@1` |
| `function.dense_product_certified@1` | [MeshCertifiedProductI64Input](../types/formats-separated.md#meshcertifiedproducti64input) | `function.cp@1` |
| `function.grouped_product@1` | [MeshGroupedProductInput](../types/formats-separated.md#meshgroupedproductinput) or [MeshGroupedProductI64Input](../types/formats-separated.md#meshgroupedproducti64input) | `function.grouped_product@1` |
| `function.tt@1` | [MeshTtInput](../types/formats-tensor.md#meshttinput) or [MeshTtI64Input](../types/formats-tensor.md#meshtti64input) | `function.tt@1` |
| `function.walsh@1` | [MeshSymbolicInput](../types/formats-symbolic.md#meshsymbolicinput) | `function.walsh@1` |
| `geometry.affine3@1` | [MeshAffine3Input](../types/formats-structured_fields.md#meshaffine3input) | `geometry.affine3@1` |
| `geometry.affine3_instances@1` | [MeshAffine3InstancesInput](../types/formats-structured_fields.md#meshaffine3instancesinput) | `geometry.affine3_instances@1` |
| `graph.csr@1` | [MeshGraphCsrInput](../types/formats-structured_discrete.md#meshgraphcsrinput) | `graph.csr@1` |
| `graph.dag@1` | [MeshDagInput](../types/formats-process.md#meshdaginput) | `graph.dag@1` |
| `graph.dag@1/numeric-input` | [MeshNumericDagInput](../types/formats-dag.md#meshnumericdaginput) | `graph.dag@1` |
| `group.action@1` | [MeshActionInput](../types/formats-symmetry.md#meshactioninput) | `group.action@1` |
| `histogram@1` | [MeshHistogramInput](../types/formats-symmetry.md#meshhistograminput) | `histogram@1` |
| `inference.input@1` | [MeshInferenceInput](../types/formats-inference.md#meshinferenceinput) | `inference.input@1` |
| `inference.input@1/from-factor-graph` | [MeshInferenceGraphInput](../types/formats-inference.md#meshinferencegraphinput) | `inference.input@1` |
| `inference.messages@1` | [MeshInferenceInput](../types/formats-inference.md#meshinferenceinput) | `inference.messages@1` |
| `inference.tree@1` | [MeshInferenceInput](../types/formats-inference.md#meshinferenceinput) | `inference.tree@1` |
| `legacy.calculus_groups@1` | [MeshCalculusModel](../types/families-calculus.md#meshcalculusmodel) | `legacy.calculus_groups@1` |
| `legacy.dynamics@1` | [MeshDynamicsInput](../types/families-dynamics.md#meshdynamicsinput) | `legacy.dynamics@1` |
| `legacy.fp_groups@1` | [MeshGroupedBernoulliInput](../types/mesh.md#meshgroupedbernoulliinput) | `legacy.fp_groups@1` |
| `legacy.integer_affine@1` | [MeshIntegerAffine](../types/families-integer_logic.md#meshintegeraffine) | `legacy.integer_affine@1` |
| `legacy.linear_groups@1` | [MeshLinearModel](../types/families-linear_algebra.md#meshlinearmodel) | `legacy.linear_groups@1` |
| `legacy.nonlinear_map@1` | [MeshNonlinearMap](../types/families-non_linear.md#meshnonlinearmap) | `legacy.nonlinear_map@1` |
| `legacy.parity_groups@1` | [MeshProbabilityModel](../types/families-probabilistics.md#meshprobabilitymodel) | `legacy.parity_groups@1` |
| `linear.banded@1` | [MeshBandedInput](../types/formats-matrix.md#meshbandedinput) | `linear.banded@1` |
| `linear.bareiss@1` | [MeshBareissInput](../types/formats-blocks.md#meshbareissinput) | `linear.bareiss@1` |
| `linear.blocks@1` | [MeshBlocksInput](../types/formats-blocks.md#meshblocksinput) | `linear.blocks@1` |
| `linear.csc@1` | [MeshCscInput](../types/formats-matrix.md#meshcscinput) | `linear.csr@1` |
| `linear.csr@1` | [MeshCsrInput](../types/formats-matrix.md#meshcsrinput) | `linear.csr@1` |
| `linear.dense_diagonal_certified@1` | [MeshCertifiedDiagonalI64Input](../types/formats-matrix.md#meshcertifieddiagonali64input) | `linear.banded@1` |
| `linear.design_low_rank@1` | [MeshRidgeDesignInput](../types/formats-structured_numeric.md#meshridgedesigninput) | `linear.design_low_rank@1` |
| `linear.grid_stencil@1` | [MeshGridKernelInput](../types/formats-grid.md#meshgridkernelinput) | `linear.grid_stencil@1` |
| `linear.inverse@1` | [MeshInverseInput](../types/formats-inverse.md#meshinverseinput) | `linear.inverse@1` |
| `linear.kronecker_sum@1` | [MeshKroneckerInput](../types/formats-tensor.md#meshkroneckerinput) or [MeshKroneckerI64Input](../types/formats-tensor.md#meshkroneckeri64input) | `linear.kronecker_sum@1` |
| `linear.laplacian@1` | [MeshLaplacianInput](../types/formats-laplacian.md#meshlaplacianinput) | `linear.laplacian@1` |
| `linear.low_rank@1` | [MeshLowRankInput](../types/formats-matrix.md#meshlowrankinput) | `linear.low_rank@1` |
| `linear.mpo@1` | [MeshMpoInput](../types/formats-tensor.md#meshmpoinput) or [MeshMpoI64Input](../types/formats-tensor.md#meshmpoi64input) | `linear.mpo@1` |
| `linear.qr_schedule@1` | [MeshQrScheduleInput](../types/formats-qr.md#meshqrscheduleinput) | `linear.qr_schedule@1` |
| `linear.schur@1` | [MeshSchurInput](../types/formats-schur.md#meshschurinput) | `linear.schur@1` |
| `map.modular_affine@1` | [MeshModularAffineInput](../types/formats-legacy.md#meshmodularaffineinput) | `map.modular_affine@1` |
| `markov.partition@1` | [MeshLumpingInput](../types/formats-lumping.md#meshlumpinginput) | `markov.partition@1` |
| `moments.raw@1` | [MeshMomentsInput](../types/formats-moments.md#meshmomentsinput) | `moments.raw@1` |
| `moments.transfer@1` | [MeshMomentTransferInput](../types/formats-moments.md#meshmomenttransferinput) | `moments.transfer@1` |
| `polynomial.boolean_sparse@1` | [MeshSymbolicInput](../types/formats-symbolic.md#meshsymbolicinput) | `polynomial.boolean_sparse@1` |
| `polynomial.newton@1` | [MeshNewtonPolynomialInput](../types/formats-structured_numeric.md#meshnewtonpolynomialinput) | `polynomial.newton@1` |
| `polynomial.univariate@1` | [MeshUnivariateInput](../types/formats-polynomial.md#meshunivariateinput) | `polynomial.univariate@1` |
| `population@1` | [MeshPopulationInput](../types/formats-moments.md#meshpopulationinput) | `population@1` |
| `relation.chain@1` | [MeshRelationInput](../types/formats-discrete.md#meshrelationinput) | `relation.chain@1` |
| `scalar.bigint@1` | [MeshNumberInput](../types/formats-arithmetic.md#meshnumberinput) | `scalar.bigint@1` |
| `scalar.bool@1` | [MeshNumberInput](../types/formats-arithmetic.md#meshnumberinput) | `scalar.bool@1` |
| `scalar.gf2@1` | [MeshNumberInput](../types/formats-arithmetic.md#meshnumberinput) | `scalar.gf2@1` |
| `scalar.i64@1` | `int64_t` | `scalar.i64@1` |
| `scalar.interval@1` | [MeshInterval](../types/mesh.md#meshinterval) | `scalar.interval@1` |
| `scalar.minplus@1` | [MeshNumberInput](../types/formats-arithmetic.md#meshnumberinput) | `scalar.minplus@1` |
| `scalar.natural@1` | [MeshNumberInput](../types/formats-arithmetic.md#meshnumberinput) | `scalar.natural@1` |
| `scalar.rational@1` | [MeshNumberInput](../types/formats-arithmetic.md#meshnumberinput) | `scalar.rational@1` |
| `sequence.linear_recurrence@1` | [MeshRecurrenceI64Input](../types/formats-process.md#meshrecurrencei64input) or [MeshRecurrenceInput](../types/formats-process.md#meshrecurrenceinput) | `sequence.linear_recurrence@1` |
| `sequence.linear_recurrence@1/modular-input` | [MeshModularRecurrenceInput](../types/formats-process.md#meshmodularrecurrenceinput) | `sequence.linear_recurrence@1` |
| `set.product@1` | [MeshProductSetInput](../types/formats-discrete.md#meshproductsetinput) | `set.product@1` |
| `set.zdd@1` | [MeshZddInput](../types/formats-diagrams.md#meshzddinput) | `set.zdd@1` |
| `signal.modular@1` | [MeshModularSignalInput](../types/formats-structured_numeric.md#meshmodularsignalinput) | `signal.modular@1` |
| `signal.separable_kernel@1` | [MeshGridKernelInput](../types/formats-grid.md#meshgridkernelinput) | `signal.separable_kernel@1` |
| `stats.weighted_summary@1` | [MeshStatsInput](../types/formats-process.md#meshstatsinput) | `stats.weighted_summary@1` |
| `stats.weighted_summary@1/numeric-input` | [MeshNumericStatsInput](../types/formats-process.md#meshnumericstatsinput) | `stats.weighted_summary@1` |
| `system.nilpotent_family@1` | [MeshNilpotentFamilyInput](../types/formats-simulation.md#meshnilpotentfamilyinput) | `system.nilpotent_family@1` |
| `system.rank1_family@1` | [MeshRankOneFamilyInput](../types/formats-simulation.md#meshrankonefamilyinput) | `system.rank1_family@1` |
| `system.woodbury@1` | [MeshWoodburyInput](../types/formats-structured_numeric.md#meshwoodburyinput) | `system.woodbury@1` |
| `system.woodbury@1/enclosed-input` | [MeshWoodburyInput](../types/formats-structured_numeric.md#meshwoodburyinput) | `system.woodbury@1` |
| `vector.number@1` | [MeshNumericVectorInput](../types/formats-vector.md#meshnumericvectorinput) | `vector.number@1` |
| `vector.u64@1` | [MeshU64VectorInput](../types/formats-arithmetic.md#meshu64vectorinput) | `vector.u64@1` |
