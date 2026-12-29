# C API

190 public functions and static descriptors, grouped by header. Start with the main API for contexts, values, calls and plans. Use the adapters when a typed wrapper already expresses the calculation.

[Types](../types/index.md) · [Status and ownership](../errors.md) · [Operations](../operations/index.md) · [Conversions](../conversions.md)

## Main API

A successful handle producer transfers ownership to the caller. Failed output writes leave the caller’s destination unchanged. Invalid required arguments or context mismatches return `MESH_INVALID` unless a stronger documented status applies. Resource admissions can return `MESH_BUDGET` or `MESH_NOMEM`. A context is used serially.

[Configuration](../types/configuration.md) · [Ownership](../../guides/memory-management.md) · [Plans](../../guides/graphs-and-plans.md) · [Result access](../../guides/extracting-results.md)

### [mesh/mesh.h](mesh.md)

[mesh_config_default](mesh.md#mesh_config_default) · [mesh_policy_default](mesh.md#mesh_policy_default) · [mesh_context_create](mesh.md#mesh_context_create) · [mesh_context_create_v2](mesh.md#mesh_context_create_v2) · [mesh_context_destroy](mesh.md#mesh_context_destroy) · [mesh_context_usage](mesh.md#mesh_context_usage) · [mesh_context_diagnostic](mesh.md#mesh_context_diagnostic) · [mesh_context_work_diagnostic_v2](mesh.md#mesh_context_work_diagnostic_v2) · [mesh_value_import](mesh.md#mesh_value_import) · [mesh_value_retain](mesh.md#mesh_value_retain) · [mesh_value_release](mesh.md#mesh_value_release) · [mesh_value_describe](mesh.md#mesh_value_describe) · [mesh_value_axis_group](mesh.md#mesh_value_axis_group) · [mesh_value_get_i64](mesh.md#mesh_value_get_i64) · [mesh_value_get_interval](mesh.md#mesh_value_get_interval) · [mesh_tuple_size](mesh.md#mesh_tuple_size) · [mesh_tuple_get](mesh.md#mesh_tuple_get) · [mesh_value_export](mesh.md#mesh_value_export) · [mesh_blob_release](mesh.md#mesh_blob_release) · [mesh_call](mesh.md#mesh_call) · [mesh_call_specialist](mesh.md#mesh_call_specialist) · [mesh_graph_create](mesh.md#mesh_graph_create) · [mesh_graph_input](mesh.md#mesh_graph_input) · [mesh_graph_add](mesh.md#mesh_graph_add) · [mesh_graph_set_outputs](mesh.md#mesh_graph_set_outputs) · [mesh_graph_release](mesh.md#mesh_graph_release) · [mesh_plan_compile](mesh.md#mesh_plan_compile) · [mesh_plan_output_count](mesh.md#mesh_plan_output_count) · [mesh_plan_run](mesh.md#mesh_plan_run) · [mesh_plan_explain](mesh.md#mesh_plan_explain) · [mesh_plan_release](mesh.md#mesh_plan_release) · [mesh_sampler_draw](mesh.md#mesh_sampler_draw) · [mesh_registry_specialist_count](mesh.md#mesh_registry_specialist_count) · [mesh_registry_specialist_id](mesh.md#mesh_registry_specialist_id) · [mesh_registry_describe](mesh.md#mesh_registry_describe) · [mesh_status_string](mesh.md#mesh_status_string) · [mesh_version](mesh.md#mesh_version)

## Extensions

Format and operation registrations are local to a context. Metadata views, probe writers, and kernel scopes are callback-local borrows. Use the registration functions for the context’s work model. A failed output write leaves the caller’s destination unchanged.

[Registration and callbacks](../../guides/extensions.md) · [Tolerance checks](../../guides/precision.md)

### [mesh/mesh_extension.h](mesh_extension.md)

[mesh_register_format_v2](mesh_extension.md#mesh_register_format_v2) · [mesh_register_operation_v2](mesh_extension.md#mesh_register_operation_v2) · [mesh_meta_charge_v2](mesh_extension.md#mesh_meta_charge_v2) · [mesh_register_format](mesh_extension.md#mesh_register_format) · [mesh_register_operation](mesh_extension.md#mesh_register_operation) · [mesh_meta_describe](mesh_extension.md#mesh_meta_describe) · [mesh_meta_axis_group](mesh_extension.md#mesh_meta_axis_group) · [mesh_meta_get_u64](mesh_extension.md#mesh_meta_get_u64) · [mesh_meta_set_info](mesh_extension.md#mesh_meta_set_info) · [mesh_meta_add_axis_group](mesh_extension.md#mesh_meta_add_axis_group) · [mesh_meta_set_u64](mesh_extension.md#mesh_meta_set_u64) · [mesh_scope_charge](mesh_extension.md#mesh_scope_charge) · [mesh_scope_alloc](mesh_extension.md#mesh_scope_alloc) · [mesh_scope_free](mesh_extension.md#mesh_scope_free)

## Standard adapters

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

### [mesh/adapters/fields.h](adapters-fields.md)

[mesh_fields_kernel](adapters-fields.md#mesh_fields_kernel) · [mesh_fields_field](adapters-fields.md#mesh_fields_field) · [mesh_fields_filter](adapters-fields.md#mesh_fields_filter) · [mesh_fields_sum](adapters-fields.md#mesh_fields_sum) · [mesh_fields_project](adapters-fields.md#mesh_fields_project) · [mesh_fields_tile](adapters-fields.md#mesh_fields_tile) · [mesh_fields_box](adapters-fields.md#mesh_fields_box) · [mesh_fields_affine3](adapters-fields.md#mesh_fields_affine3) · [mesh_fields_transform_box](adapters-fields.md#mesh_fields_transform_box) · [mesh_fields_piecewise](adapters-fields.md#mesh_fields_piecewise) · [mesh_fields_evaluate_piecewise](adapters-fields.md#mesh_fields_evaluate_piecewise)

### [mesh/adapters/graph.h](adapters-graph.md)

[mesh_graph_adjacency](adapters-graph.md#mesh_graph_adjacency) · [mesh_graph_reachable](adapters-graph.md#mesh_graph_reachable) · [mesh_graph_dag](adapters-graph.md#mesh_graph_dag) · [mesh_graph_path_total](adapters-graph.md#mesh_graph_path_total) · [mesh_graph_automaton](adapters-graph.md#mesh_graph_automaton) · [mesh_graph_evaluate_word](adapters-graph.md#mesh_graph_evaluate_word) · [mesh_graph_total_length](adapters-graph.md#mesh_graph_total_length)

### [mesh/adapters/int.h](adapters-int.md)

[mesh_int_constraints](adapters-int.md#mesh_int_constraints) · [mesh_int_count](adapters-int.md#mesh_int_count) · [mesh_int_witness](adapters-int.md#mesh_int_witness) · [mesh_int_affine](adapters-int.md#mesh_int_affine) · [mesh_int_modular_affine](adapters-int.md#mesh_int_modular_affine) · [mesh_int_compose](adapters-int.md#mesh_int_compose) · [mesh_int_compare_affine](adapters-int.md#mesh_int_compare_affine) · [mesh_int_compare_modular](adapters-int.md#mesh_int_compare_modular) · [mesh_int_dyadic_count](adapters-int.md#mesh_int_dyadic_count) · [mesh_int_compare_counts](adapters-int.md#mesh_int_compare_counts) · [mesh_int_binary_affine](adapters-int.md#mesh_int_binary_affine) · [mesh_int_evaluate_bits](adapters-int.md#mesh_int_evaluate_bits)

### [mesh/adapters/learning.h](adapters-learning.md)

[mesh_learning_low_rank](adapters-learning.md#mesh_learning_low_rank) · [mesh_learning_apply](adapters-learning.md#mesh_learning_apply) · [mesh_learning_expression](adapters-learning.md#mesh_learning_expression) · [mesh_learning_evaluate](adapters-learning.md#mesh_learning_evaluate) · [mesh_learning_directional_derivative](adapters-learning.md#mesh_learning_directional_derivative) · [mesh_learning_gradient](adapters-learning.md#mesh_learning_gradient) · [mesh_learning_vjp](adapters-learning.md#mesh_learning_vjp) · [mesh_learning_ridge](adapters-learning.md#mesh_learning_ridge) · [mesh_learning_solve](adapters-learning.md#mesh_learning_solve) · [mesh_learning_loss](adapters-learning.md#mesh_learning_loss)

### [mesh/adapters/probability.h](adapters-probability.md)

[mesh_probability_groups](adapters-probability.md#mesh_probability_groups) · [mesh_probability_moments](adapters-probability.md#mesh_probability_moments) · [mesh_probability_factors](adapters-probability.md#mesh_probability_factors) · [mesh_probability_factor_observable](adapters-probability.md#mesh_probability_factor_observable) · [mesh_probability_total](adapters-probability.md#mesh_probability_total) · [mesh_probability_marginal](adapters-probability.md#mesh_probability_marginal) · [mesh_probability_normalize](adapters-probability.md#mesh_probability_normalize) · [mesh_probability_expectation](adapters-probability.md#mesh_probability_expectation) · [mesh_probability_markov](adapters-probability.md#mesh_probability_markov) · [mesh_probability_markov_enclosed](adapters-probability.md#mesh_probability_markov_enclosed) · [mesh_probability_markov_evolve](adapters-probability.md#mesh_probability_markov_evolve) · [mesh_probability_markov_condition](adapters-probability.md#mesh_probability_markov_condition) · [mesh_probability_markov_expectation](adapters-probability.md#mesh_probability_markov_expectation) · [mesh_probability_pgf](adapters-probability.md#mesh_probability_pgf) · [mesh_probability_pgf_interval](adapters-probability.md#mesh_probability_pgf_interval) · [mesh_probability_pgf_prefix_pmf](adapters-probability.md#mesh_probability_pgf_prefix_pmf) · [mesh_probability_pgf_cdf_prefix](adapters-probability.md#mesh_probability_pgf_cdf_prefix) · [mesh_probability_weighted_summary](adapters-probability.md#mesh_probability_weighted_summary) · [mesh_probability_weighted_summary_numeric](adapters-probability.md#mesh_probability_weighted_summary_numeric) · [mesh_probability_merge_summaries](adapters-probability.md#mesh_probability_merge_summaries)

### [mesh/adapters/simulation.h](adapters-simulation.md)

[mesh_simulation_family](adapters-simulation.md#mesh_simulation_family) · [mesh_simulation_solve](adapters-simulation.md#mesh_simulation_solve) · [mesh_simulation_observe](adapters-simulation.md#mesh_simulation_observe) · [mesh_simulation_stencil](adapters-simulation.md#mesh_simulation_stencil) · [mesh_simulation_apply](adapters-simulation.md#mesh_simulation_apply) · [mesh_simulation_rayleigh](adapters-simulation.md#mesh_simulation_rayleigh) · [mesh_simulation_response_at](adapters-simulation.md#mesh_simulation_response_at) · [mesh_simulation_energy](adapters-simulation.md#mesh_simulation_energy) · [mesh_simulation_extrema](adapters-simulation.md#mesh_simulation_extrema) · [mesh_simulation_woodbury](adapters-simulation.md#mesh_simulation_woodbury) · [mesh_simulation_solve_updated](adapters-simulation.md#mesh_simulation_solve_updated) · [mesh_simulation_layered](adapters-simulation.md#mesh_simulation_layered) · [mesh_simulation_layered_at](adapters-simulation.md#mesh_simulation_layered_at) · [mesh_simulation_layered_expectation](adapters-simulation.md#mesh_simulation_layered_expectation)

### [mesh/adapters/symbolic.h](adapters-symbolic.md)

[mesh_symbolic_polynomial](adapters-symbolic.md#mesh_symbolic_polynomial) · [mesh_symbolic_derivative](adapters-symbolic.md#mesh_symbolic_derivative) · [mesh_symbolic_evaluate](adapters-symbolic.md#mesh_symbolic_evaluate) · [mesh_symbolic_boolean_polynomial](adapters-symbolic.md#mesh_symbolic_boolean_polynomial) · [mesh_symbolic_walsh](adapters-symbolic.md#mesh_symbolic_walsh) · [mesh_symbolic_evaluate_bits](adapters-symbolic.md#mesh_symbolic_evaluate_bits) · [mesh_symbolic_to_walsh](adapters-symbolic.md#mesh_symbolic_to_walsh) · [mesh_symbolic_partial](adapters-symbolic.md#mesh_symbolic_partial) · [mesh_symbolic_definite_integral](adapters-symbolic.md#mesh_symbolic_definite_integral)

### [mesh/adapters/tensor.h](adapters-tensor.md)

[mesh_tensor_cp](adapters-tensor.md#mesh_tensor_cp) · [mesh_tensor_tt](adapters-tensor.md#mesh_tensor_tt) · [mesh_tensor_mpo](adapters-tensor.md#mesh_tensor_mpo) · [mesh_tensor_contract](adapters-tensor.md#mesh_tensor_contract) · [mesh_tensor_sum](adapters-tensor.md#mesh_tensor_sum) · [mesh_tensor_slice](adapters-tensor.md#mesh_tensor_slice)

### [mesh/adapters/vector.h](adapters-vector.md)

[mesh_vector_dense](adapters-vector.md#mesh_vector_dense) · [mesh_vector_factors](adapters-vector.md#mesh_vector_factors) · [mesh_vector_dot](adapters-vector.md#mesh_vector_dot) · [mesh_vector_sum](adapters-vector.md#mesh_vector_sum) · [mesh_vector_apply](adapters-vector.md#mesh_vector_apply) · [mesh_vector_condition](adapters-vector.md#mesh_vector_condition)

## Legacy core

A code belongs to its execution. Code producers transfer one owned reference on success, and code outputs remain unchanged on failure. Codec callbacks report `MeshStatus`. Admitted work stays charged. Declared resource limits cover both the reported resident data and tracked allocations.

[Legacy mathematics](../../mathematics/legacy.md)

### [mesh/core/core.h](core-core.md)

[mesh_execution_create](core-core.md#mesh_execution_create) · [mesh_execution_usage](core-core.md#mesh_execution_usage) · [mesh_execution_destroy](core-core.md#mesh_execution_destroy) · [mesh_code_format](core-core.md#mesh_code_format) · [mesh_code_size](core-core.md#mesh_code_size) · [mesh_code_data](core-core.md#mesh_code_data) · [mesh_encode](core-core.md#mesh_encode) · [mesh_apply](core-core.md#mesh_apply) · [mesh_execute](core-core.md#mesh_execute) · [mesh_decode](core-core.md#mesh_decode) · [mesh_code_destroy](core-core.md#mesh_code_destroy)

### [mesh/core/family.h](core-family.md)

[mesh_family_count](core-family.md#mesh_family_count) · [mesh_family_at](core-family.md#mesh_family_at)

## Legacy family descriptors

Family, encoder, operation, and decoder descriptors are static borrowed objects. Pass their addresses to the legacy core API. On success, encode and apply return owned codes and decode writes to caller storage. Family calculations with enclosed results require binary64 round-to-nearest with gradual underflow. Incompatible environments return `MESH_STATUS_UNSUPPORTED_ENVIRONMENT`, and finite arithmetic overflow returns `MESH_STATUS_ARITHMETIC_OVERFLOW`.

[Legacy mathematics](../../mathematics/legacy.md)

### [mesh/families/calculus.h](families-calculus.md)

[mesh_family_calculus](families-calculus.md#mesh_family_calculus) · [mesh_calculus_model_encoder](families-calculus.md#mesh_calculus_model_encoder) · [mesh_calculus_log_derivative](families-calculus.md#mesh_calculus_log_derivative) · [mesh_calculus_decode_derivative](families-calculus.md#mesh_calculus_decode_derivative)

### [mesh/families/dynamics.h](families-dynamics.md)

[mesh_family_dynamics](families-dynamics.md#mesh_family_dynamics) · [mesh_dynamics_encoder](families-dynamics.md#mesh_dynamics_encoder) · [mesh_dynamics_summarize](families-dynamics.md#mesh_dynamics_summarize) · [mesh_dynamics_event_count](families-dynamics.md#mesh_dynamics_event_count)

### [mesh/families/floating_point.h](families-floating_point.md)

[mesh_family_floating_point](families-floating_point.md#mesh_family_floating_point) · [mesh_fp_model_encoder](families-floating_point.md#mesh_fp_model_encoder) · [mesh_fp_compute_moments](families-floating_point.md#mesh_fp_compute_moments) · [mesh_fp_decode_moments](families-floating_point.md#mesh_fp_decode_moments)

### [mesh/families/integer_logic.h](families-integer_logic.md)

[mesh_family_integer_logic](families-integer_logic.md#mesh_family_integer_logic) · [mesh_integer_affine_encoder](families-integer_logic.md#mesh_integer_affine_encoder) · [mesh_integer_affine_compose](families-integer_logic.md#mesh_integer_affine_compose) · [mesh_integer_affine_compare](families-integer_logic.md#mesh_integer_affine_compare) · [mesh_integer_agreement](families-integer_logic.md#mesh_integer_agreement) · [mesh_integer_compile_pipeline](families-integer_logic.md#mesh_integer_compile_pipeline)

### [mesh/families/linear_algebra.h](families-linear_algebra.md)

[mesh_family_linear_algebra](families-linear_algebra.md#mesh_family_linear_algebra) · [mesh_linear_model_encoder](families-linear_algebra.md#mesh_linear_model_encoder) · [mesh_linear_rayleigh_quotient](families-linear_algebra.md#mesh_linear_rayleigh_quotient) · [mesh_linear_decode_rayleigh](families-linear_algebra.md#mesh_linear_decode_rayleigh)

### [mesh/families/non_linear.h](families-non_linear.md)

[mesh_family_non_linear](families-non_linear.md#mesh_family_non_linear) · [mesh_nonlinear_map_encoder](families-non_linear.md#mesh_nonlinear_map_encoder) · [mesh_nonlinear_compose](families-non_linear.md#mesh_nonlinear_compose) · [mesh_nonlinear_compare](families-non_linear.md#mesh_nonlinear_compare) · [mesh_nonlinear_agreement](families-non_linear.md#mesh_nonlinear_agreement)

### [mesh/families/probabilistics.h](families-probabilistics.md)

[mesh_family_probabilistics](families-probabilistics.md#mesh_family_probabilistics) · [mesh_probability_encoder](families-probabilistics.md#mesh_probability_encoder) · [mesh_probability_parity](families-probabilistics.md#mesh_probability_parity) · [mesh_probability_decode](families-probabilistics.md#mesh_probability_decode)
