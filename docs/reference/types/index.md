# Types and constants

Declarations come from the public headers. See [configuration fields](configuration.md), [ownership](../../guides/memory-management.md) and [typed imports](../../guides/importing-data.md) for usage. Keep pointers valid during a call and use the matching version of each descriptor.

## [mesh/core/core.h](core-core.md)

[MeshExecution](core-core.md#meshexecution) · [MeshCode](core-core.md#meshcode) · [MeshEncoder](core-core.md#meshencoder) · [MeshOperation](core-core.md#meshoperation) · [MeshProgram](core-core.md#meshprogram) · [MeshDecoder](core-core.md#meshdecoder) · [MeshStatus](core-core.md#meshstatus) · [MeshFormat](core-core.md#meshformat) · [MeshBuffer](core-core.md#meshbuffer) · [MeshCost](core-core.md#meshcost) · [MeshCodePlan](core-core.md#meshcodeplan) · [MeshStep](core-core.md#meshstep) · [MeshLimits](core-core.md#meshlimits) · [MeshUsage](core-core.md#meshusage)

## [mesh/core/family.h](core-family.md)

[MeshFamily](core-family.md#meshfamily)

## [mesh/core/interval.h](core-interval.md)

[MeshFpInterval](core-interval.md#meshfpinterval)

## [mesh/families/calculus.h](families-calculus.md)

[MeshCalculusGroup](families-calculus.md#meshcalculusgroup) · [MeshCalculusModel](families-calculus.md#meshcalculusmodel)

## [mesh/families/dynamics.h](families-dynamics.md)

[MeshDynamicsInput](families-dynamics.md#meshdynamicsinput) · [MeshDynamicsEventCount](families-dynamics.md#meshdynamicseventcount)

## [mesh/families/floating_point.h](families-floating_point.md)

[MeshFpGroup](families-floating_point.md#meshfpgroup) · [MeshFpModel](families-floating_point.md#meshfpmodel) · [MeshFpMoments](families-floating_point.md#meshfpmoments)

## [mesh/families/integer_logic.h](families-integer_logic.md)

[MeshIntegerAffine](families-integer_logic.md#meshintegeraffine) · [MeshIntegerAgreement](families-integer_logic.md#meshintegeragreement)

## [mesh/families/linear_algebra.h](families-linear_algebra.md)

[MeshLinearAxisGroup](families-linear_algebra.md#meshlinearaxisgroup) · [MeshLinearModel](families-linear_algebra.md#meshlinearmodel)

## [mesh/families/non_linear.h](families-non_linear.md)

[MeshNonlinearMap](families-non_linear.md#meshnonlinearmap) · [MeshNonlinearAgreement](families-non_linear.md#meshnonlinearagreement)

## [mesh/families/probabilistics.h](families-probabilistics.md)

[MeshProbabilityGroup](families-probabilistics.md#meshprobabilitygroup) · [MeshProbabilityModel](families-probabilistics.md#meshprobabilitymodel)

## [mesh/formats/arithmetic.h](formats-arithmetic.md)

[MeshIntegerInput](formats-arithmetic.md#meshintegerinput) · [MeshNumberInput](formats-arithmetic.md#meshnumberinput) · [MeshDyadicTermInput](formats-arithmetic.md#meshdyadicterminput) · [MeshDyadicCountInput](formats-arithmetic.md#meshdyadiccountinput) · [MeshU64VectorInput](formats-arithmetic.md#meshu64vectorinput)

## [mesh/formats/blocks.h](formats-blocks.md)

[MeshBareissInput](formats-blocks.md#meshbareissinput) · [MeshBlocksInput](formats-blocks.md#meshblocksinput)

## [mesh/formats/bounds.h](formats-bounds.md)

[MeshBoxInput](formats-bounds.md#meshboxinput) · [MeshAffineBoundsInput](formats-bounds.md#meshaffineboundsinput)

## [mesh/formats/circuit.h](formats-circuit.md)

[MeshCircuitOp](formats-circuit.md#meshcircuitop) · [MeshCircuitNode](formats-circuit.md#meshcircuitnode) · [MeshCircuitInput](formats-circuit.md#meshcircuitinput) · [MeshFrontierConstraint](formats-circuit.md#meshfrontierconstraint) · [MeshFrontierInput](formats-circuit.md#meshfrontierinput)

## [mesh/formats/dag.h](formats-dag.md)

[MeshNumericDagEdge](formats-dag.md#meshnumericdagedge) · [MeshNumericDagInput](formats-dag.md#meshnumericdaginput)

## [mesh/formats/diagrams.h](formats-diagrams.md)

[MeshZddInput](formats-diagrams.md#meshzddinput) · [MeshAddInput](formats-diagrams.md#meshaddinput)

## [mesh/formats/discrete.h](formats-discrete.md)

[MeshUnaryInput](formats-discrete.md#meshunaryinput) · [MeshAffineGF2Input](formats-discrete.md#meshaffinegf2input) · [MeshConstraintsInput](formats-discrete.md#meshconstraintsinput) · [MeshProductSetInput](formats-discrete.md#meshproductsetinput) · [MeshControlXorInput](formats-discrete.md#meshcontrolxorinput) · [MeshRelationInput](formats-discrete.md#meshrelationinput)

## [mesh/formats/expression.h](formats-expression.md)

[MeshExpressionOp](formats-expression.md#meshexpressionop) · [MeshExpressionNode](formats-expression.md#meshexpressionnode) · [MeshExpressionInput](formats-expression.md#meshexpressioninput)

## [mesh/formats/grid.h](formats-grid.md)

[MeshGridBoundary](formats-grid.md#meshgridboundary) · [MeshGridKernelAxis](formats-grid.md#meshgridkernelaxis) · [MeshGridKernelInput](formats-grid.md#meshgridkernelinput) · [MeshSeparableFieldInput](formats-grid.md#meshseparablefieldinput)

## [mesh/formats/inference.h](formats-inference.md)

[MeshInferenceBag](formats-inference.md#meshinferencebag) · [MeshInferenceFactor](formats-inference.md#meshinferencefactor) · [MeshInferenceInput](formats-inference.md#meshinferenceinput) · [MeshInferenceGraphInput](formats-inference.md#meshinferencegraphinput)

## [mesh/formats/inverse.h](formats-inverse.md)

[MeshInverseInput](formats-inverse.md#meshinverseinput)

## [mesh/formats/laplacian.h](formats-laplacian.md)

[MeshLaplacianInput](formats-laplacian.md#meshlaplacianinput)

## [mesh/formats/legacy.h](formats-legacy.md)

[MeshModularAffineInput](formats-legacy.md#meshmodularaffineinput)

## [mesh/formats/lumping.h](formats-lumping.md)

[MeshLumpingInput](formats-lumping.md#meshlumpinginput)

## [mesh/formats/matrix.h](formats-matrix.md)

[MeshLowRankInput](formats-matrix.md#meshlowrankinput) · [MeshCsrInput](formats-matrix.md#meshcsrinput) · [MeshCscInput](formats-matrix.md#meshcscinput) · [MeshBandedInput](formats-matrix.md#meshbandedinput) · [MeshCertifiedDiagonalI64Input](formats-matrix.md#meshcertifieddiagonali64input)

## [mesh/formats/moments.h](formats-moments.md)

[MeshPopulationInput](formats-moments.md#meshpopulationinput) · [MeshMomentsInput](formats-moments.md#meshmomentsinput) · [MeshMomentTransferInput](formats-moments.md#meshmomenttransferinput)

## [mesh/formats/polynomial.h](formats-polynomial.md)

[MeshPolynomialTermInput](formats-polynomial.md#meshpolynomialterminput) · [MeshUnivariateInput](formats-polynomial.md#meshunivariateinput) · [MeshContinuousCpInput](formats-polynomial.md#meshcontinuouscpinput)

## [mesh/formats/process.h](formats-process.md)

[MeshRecurrenceI64Input](formats-process.md#meshrecurrencei64input) · [MeshRecurrenceInput](formats-process.md#meshrecurrenceinput) · [MeshModularRecurrenceInput](formats-process.md#meshmodularrecurrenceinput) · [MeshDagEdge](formats-process.md#meshdagedge) · [MeshDagInput](formats-process.md#meshdaginput) · [MeshDeterministicAutomatonInput](formats-process.md#meshdeterministicautomatoninput) · [MeshWeightedAutomatonInput](formats-process.md#meshweightedautomatoninput) · [MeshStatsInput](formats-process.md#meshstatsinput) · [MeshNumericStatsInput](formats-process.md#meshnumericstatsinput) · [MeshMarkovRationalInput](formats-process.md#meshmarkovrationalinput) · [MeshBernoulliGroup](formats-process.md#meshbernoulligroup) · [MeshBernoulliPgfInput](formats-process.md#meshbernoullipgfinput) · [MeshBernoulliIntervalGroup](formats-process.md#meshbernoulliintervalgroup) · [MeshBernoulliIntervalPgfInput](formats-process.md#meshbernoulliintervalpgfinput)

## [mesh/formats/qr.h](formats-qr.md)

[MeshQrScheduleInput](formats-qr.md#meshqrscheduleinput)

## [mesh/formats/schur.h](formats-schur.md)

[MeshSchurInput](formats-schur.md#meshschurinput)

## [mesh/formats/separated.h](formats-separated.md)

[MeshCpInput](formats-separated.md#meshcpinput) · [MeshGroupedProductI64Input](formats-separated.md#meshgroupedproducti64input) · [MeshGroupedProductInput](formats-separated.md#meshgroupedproductinput) · [MeshCertifiedConstantI64Input](formats-separated.md#meshcertifiedconstanti64input) · [MeshCertifiedProductI64Input](formats-separated.md#meshcertifiedproducti64input) · [MeshTropicalI64Input](formats-separated.md#meshtropicali64input)

## [mesh/formats/simulation.h](formats-simulation.md)

[MeshRankOneFamilyInput](formats-simulation.md#meshrankonefamilyinput) · [MeshNilpotentEdgeInput](formats-simulation.md#meshnilpotentedgeinput) · [MeshNilpotentFamilyInput](formats-simulation.md#meshnilpotentfamilyinput)

## [mesh/formats/structured_discrete.h](formats-structured_discrete.md)

[MeshGraphCsrInput](formats-structured_discrete.md#meshgraphcsrinput) · [MeshBddNode](formats-structured_discrete.md#meshbddnode) · [MeshBddInput](formats-structured_discrete.md#meshbddinput) · [MeshFactorInput](formats-structured_discrete.md#meshfactorinput) · [MeshFactorGraphInput](formats-structured_discrete.md#meshfactorgraphinput)

## [mesh/formats/structured_fields.h](formats-structured_fields.md)

[MeshAffine3Input](formats-structured_fields.md#meshaffine3input) · [MeshPiecewisePolynomialInput](formats-structured_fields.md#meshpiecewisepolynomialinput) · [MeshStructuredFieldInput](formats-structured_fields.md#meshstructuredfieldinput) · [MeshStructuredVectorFieldInput](formats-structured_fields.md#meshstructuredvectorfieldinput) · [MeshAffine3InstanceGroup](formats-structured_fields.md#meshaffine3instancegroup) · [MeshAffine3InstancesInput](formats-structured_fields.md#meshaffine3instancesinput)

## [mesh/formats/structured_numeric.h](formats-structured_numeric.md)

[MeshNewtonPolynomialInput](formats-structured_numeric.md#meshnewtonpolynomialinput) · [MeshWoodburyInput](formats-structured_numeric.md#meshwoodburyinput) · [MeshRidgeDesignInput](formats-structured_numeric.md#meshridgedesigninput) · [MeshModularSignalInput](formats-structured_numeric.md#meshmodularsignalinput)

## [mesh/formats/symbolic.h](formats-symbolic.md)

[MeshSymbolicInput](formats-symbolic.md#meshsymbolicinput)

## [mesh/formats/symmetry.h](formats-symmetry.md)

[MeshHistogramInput](formats-symmetry.md#meshhistograminput) · [MeshActionKind](formats-symmetry.md#meshactionkind) · [MeshActionInput](formats-symmetry.md#meshactioninput)

## [mesh/formats/tensor.h](formats-tensor.md)

[MeshTtInput](formats-tensor.md#meshttinput) · [MeshTtI64Input](formats-tensor.md#meshtti64input) · [MeshKroneckerInput](formats-tensor.md#meshkroneckerinput) · [MeshKroneckerI64Input](formats-tensor.md#meshkroneckeri64input) · [MeshMpoInput](formats-tensor.md#meshmpoinput) · [MeshMpoI64Input](formats-tensor.md#meshmpoi64input)

## [mesh/formats/vector.h](formats-vector.md)

[MeshNumericVectorInput](formats-vector.md#meshnumericvectorinput)

## [mesh/mesh.h](mesh.md)

[MESH_API_VERSION](mesh.md#mesh_api_version) · [MESH_VERSION_MAJOR](mesh.md#mesh_version_major) · [MESH_VERSION_MINOR](mesh.md#mesh_version_minor) · [MESH_VERSION_PATCH](mesh.md#mesh_version_patch) · [MESH_VERSION_STRING](mesh.md#mesh_version_string) · [MESH_CONTEXT_CONFIG_V2_VERSION](mesh.md#mesh_context_config_v2_version) · [MESH_WORK_DIAGNOSTIC_V2_VERSION](mesh.md#mesh_work_diagnostic_v2_version) · [MESH_WORK_MODEL_V2](mesh.md#mesh_work_model_v2) · [MeshContext](mesh.md#meshcontext) · [MeshValue](mesh.md#meshvalue) · [MeshGraph](mesh.md#meshgraph) · [MeshPlan](mesh.md#meshplan) · [MeshNodeId](mesh.md#meshnodeid) · [MeshApiStatus](mesh.md#meshapistatus) · [MeshPrecision](mesh.md#meshprecision) · [MeshDomain](mesh.md#meshdomain) · [MeshBudget](mesh.md#meshbudget) · [MeshAllocator](mesh.md#meshallocator) · [MeshConfig](mesh.md#meshconfig) · [MeshWorkPolicy](mesh.md#meshworkpolicy) · [MeshContextConfigV2](mesh.md#meshcontextconfigv2) · [MeshPolicy](mesh.md#meshpolicy) · [MeshAccounting](mesh.md#meshaccounting) · [MeshInterval](mesh.md#meshinterval) · [MeshValueInfo](mesh.md#meshvalueinfo) · [MeshAxisGroup](mesh.md#meshaxisgroup) · [MeshDiagnostic](mesh.md#meshdiagnostic) · [MeshResourceKind](mesh.md#meshresourcekind) · [MeshWorkDiagnosticV2](mesh.md#meshworkdiagnosticv2) · [MeshBlob](mesh.md#meshblob) · [MeshAttrKind](mesh.md#meshattrkind) · [MeshAttr](mesh.md#meshattr) · [MeshRequest](mesh.md#meshrequest) · [MeshCpI64Input](mesh.md#meshcpi64input) · [MeshGroupedBernoulli](mesh.md#meshgroupedbernoulli) · [MeshGroupedBernoulliInput](mesh.md#meshgroupedbernoulliinput) · [MeshRandomBit](mesh.md#meshrandombit)

## [mesh/mesh_extension.h](mesh_extension.md)

[MeshKernelScope](mesh_extension.md#meshkernelscope) · [MeshMeta](mesh_extension.md#meshmeta) · [MeshMetaWriter](mesh_extension.md#meshmetawriter) · [MeshNativeView](mesh_extension.md#meshnativeview) · [MeshEnvelope](mesh_extension.md#meshenvelope) · [MeshProbe](mesh_extension.md#meshprobe) · [MeshImportProbe](mesh_extension.md#meshimportprobe) · [MeshImportRun](mesh_extension.md#meshimportrun) · [MeshValidatePayload](mesh_extension.md#meshvalidatepayload) · [MeshFormatRegistration](mesh_extension.md#meshformatregistration) · [MeshOperationProbe](mesh_extension.md#meshoperationprobe) · [MeshOperationRun](mesh_extension.md#meshoperationrun) · [MeshRegistrationKind](mesh_extension.md#meshregistrationkind) · [MeshOperationRegistration](mesh_extension.md#meshoperationregistration) · [MeshProbePricingV2](mesh_extension.md#meshprobepricingv2) · [MeshCallbackContractV2](mesh_extension.md#meshcallbackcontractv2)
