import GPT

-- Accounting.lean
#print axioms GPT.Accounting.parameter_count
#print axioms GPT.Accounting.models
#print axioms GPT.Accounting.sizes
#print axioms GPT.Accounting.triangle
#print axioms GPT.Accounting.paired
#print axioms GPT.Accounting.score_boundary
#print axioms GPT.Accounting.standard_mac
#print axioms GPT.Accounting.tape_words
#print axioms GPT.Accounting.working
#print axioms GPT.Accounting.peak
#print axioms GPT.Accounting.qualify

-- Decoding.lean
#print axioms GPT.Decoding.permutation
#print axioms GPT.Decoding.ordered
#print axioms GPT.Decoding.sort_ok
#print axioms GPT.Decoding.top_k
#print axioms GPT.Decoding.greedy
#print axioms GPT.Decoding.cdf
#print axioms GPT.Decoding.draw_bounds
#print axioms GPT.Decoding.select
#print axioms GPT.Decoding.seam

-- Inspection.lean
#print axioms GPT.Tensor.column
#print axioms GPT.Tensor.row
#print axioms GPT.Tensor.difference
#print axioms GPT.Tensor.expansion_bits

-- NN.lean
#print axioms GPT.NN.tied_adj
#print axioms GPT.NN.gradient_components
#print axioms GPT.NN.grouped_step
#print axioms GPT.NN.reverse_transformer
#print axioms GPT.NN.total_ge
#print axioms GPT.NN.stable_denominator
#print axioms GPT.NN.aged_sum
#print axioms GPT.NN.adam_expanded
#print axioms GPT.NN.Worked.signs
#print axioms GPT.NN.Worked.shared_table
#print axioms GPT.NN.Worked.normalized
#print axioms GPT.NN.Worked.tied_scores
#print axioms GPT.NN.Worked.optimizer
#print axioms GPT.NN.Worked.one_block
#print axioms GPT.NN.Worked.validation_pair

-- NNAttention.lean
#print axioms GPT.NN.norm_back_loop
#print axioms GPT.NN.softmax_zero
#print axioms GPT.NN.mix_adj
#print axioms GPT.NN.score_adj
#print axioms GPT.NN.attend_adj
#print axioms GPT.NN.visible_iff
#print axioms GPT.NN.visible_nonempty
#print axioms GPT.NN.causal_mix
#print axioms GPT.NN.causal_back

-- NNBase.lean
#print axioms GPT.NN.total_nil
#print axioms GPT.NN.total_cons
#print axioms GPT.NN.total_eq
#print axioms GPT.NN.total_add
#print axioms GPT.NN.total_sub
#print axioms GPT.NN.total_left
#print axioms GPT.NN.total_right
#print axioms GPT.NN.total_const
#print axioms GPT.NN.exchange
#print axioms GPT.NN.total_nonneg
#print axioms GPT.NN.total_pos
#print axioms GPT.NN.width_pos
#print axioms GPT.NN.nz
#print axioms GPT.NN.square_nonneg
#print axioms GPT.NN.dot_add
#print axioms GPT.NN.dot_smul
#print axioms GPT.NN.dot_vsum
#print axioms GPT.NN.dot_hot
#print axioms GPT.NN.mat_adj
#print axioms GPT.NN.dense_adj
#print axioms GPT.NN.gather_adj
#print axioms GPT.NN.Node.shared
#print axioms GPT.NN.Node.shared_component
#print axioms GPT.NN.Node.pull_paired

-- NNGraph.lean
#print axioms GPT.NN.peak_max
#print axioms GPT.NN.stable_arguments
#print axioms GPT.NN.Node.back_component
#print axioms GPT.NN.Node.extensional
#print axioms GPT.NN.Node.linear_value
#print axioms GPT.NN.Node.linear_push
#print axioms GPT.NN.Node.activation_eval
#print axioms GPT.NN.Node.squash_eval
#print axioms GPT.NN.Node.normalize_domain
#print axioms GPT.NN.Shape.scale_domain
#print axioms GPT.NN.Graph.block_value
#print axioms GPT.NN.Graph.stack_value
#print axioms GPT.NN.Graph.logits_value
#print axioms GPT.NN.Graph.transformer

-- NNLayers.lean
#print axioms GPT.NN.gelu_jet
#print axioms GPT.NN.center_zero
#print axioms GPT.NN.variance_domain
#print axioms GPT.NN.center_adj
#print axioms GPT.NN.variance_jet
#print axioms GPT.NN.norm_value
#print axioms GPT.NN.norm_adj
#print axioms GPT.NN.attend_eq_mix
#print axioms GPT.NN.partition_pos
#print axioms GPT.NN.prob_mass
#print axioms GPT.NN.prob_pos
#print axioms GPT.NN.shift_stable
#print axioms GPT.NN.loss_stable
#print axioms GPT.NN.log_partition_jet
#print axioms GPT.NN.softmax_jet
#print axioms GPT.NN.softmax_adj
#print axioms GPT.NN.loss_jet

-- NNPrefix.lean
#print axioms GPT.NN.Prefix.peak_on
#print axioms GPT.NN.Prefix.aggregate_on
#print axioms GPT.NN.Prefix.tensor_rows
#print axioms GPT.NN.Prefix.heads_prefix
#print axioms GPT.NN.Prefix.block_prefix
#print axioms GPT.NN.Prefix.first_prefix
#print axioms GPT.NN.Prefix.stack_prefix
#print axioms GPT.NN.Prefix.model_prefix
#print axioms GPT.NN.Prefix.fin_sum
#print axioms GPT.NN.Prefix.key_image
#print axioms GPT.NN.Prefix.entry_eq
#print axioms GPT.NN.Prefix.byte_prefix
#print axioms GPT.NN.Prefix.cache_eq
#print axioms GPT.NN.Prefix.cache_routes
#print axioms GPT.NN.Prefix.cache_update
#print axioms GPT.NN.Prefix.prompt_logits

-- NNTrain.lean
#print axioms GPT.NN.norm2_domain
#print axioms GPT.NN.clip_small
#print axioms GPT.NN.clip_large
#print axioms GPT.NN.clip_bound
#print axioms GPT.NN.correction_pos
#print axioms GPT.NN.corrections
#print axioms GPT.NN.second_domain
#print axioms GPT.NN.adam_den
#print axioms GPT.NN.geometric_mass
#print axioms GPT.NN.adam_history
#print axioms GPT.NN.first_step
#print axioms GPT.NN.train_history
#print axioms GPT.NN.batch_mean_adj
#print axioms GPT.NN.total_flatten
#print axioms GPT.NN.accumulate
#print axioms GPT.NN.scaled_nll
#print axioms GPT.NN.validation

-- Numerics.lean
#print axioms GPT.Numerics.add
#print axioms GPT.Numerics.between
#print axioms GPT.Numerics.corners
#print axioms GPT.Numerics.sound
#print axioms GPT.Numerics.certify
#print axioms GPT.Numerics.cell
#print axioms GPT.Numerics.scale
#print axioms GPT.Numerics.refine
#print axioms GPT.Numerics.bounded_integer
#print axioms GPT.Numerics.smooth_limit
#print axioms GPT.Numerics.decision
#print axioms GPT.Numerics.seam
#print axioms GPT.Numerics.zero_drift
#print axioms GPT.Numerics.observed

-- Recompute.lean
#print axioms GPT.Recompute.same
#print axioms GPT.Recompute.visits
#print axioms GPT.Recompute.payload

-- Retained.lean
#print axioms GPT.Retained.up
#print axioms GPT.Retained.down
#print axioms GPT.Retained.up_pull
#print axioms GPT.Retained.down_pull
#print axioms GPT.Retained.cache_pull
#print axioms GPT.Retained.cached_gradient
#print axioms GPT.Retained.extend
#print axioms GPT.Retained.causal
#print axioms GPT.Retained.join
#print axioms GPT.Retained.straddle
#print axioms GPT.Retained.reuse
#print axioms GPT.Retained.invalidate
#print axioms GPT.Retained.edge_gap
#print axioms GPT.Retained.edge_midpoints
#print axioms GPT.Retained.reject_neighbour
#print axioms GPT.Retained.replay_sound
#print axioms GPT.Retained.replay_store

-- Rewrite.lean
#print axioms GPT.Rewrite.reassoc
#print axioms GPT.Rewrite.flip
#print axioms GPT.Rewrite.left
#print axioms GPT.Rewrite.right
#print axioms GPT.Rewrite.swap
#print axioms GPT.Rewrite.score
#print axioms GPT.Rewrite.map_eq
#print axioms GPT.Rewrite.admissible_scale
#print axioms GPT.Rewrite.tensor_eq
#print axioms GPT.Rewrite.structured_eq
#print axioms GPT.Rewrite.first_eq
#print axioms GPT.Rewrite.logits
#print axioms GPT.Rewrite.train_graph

-- Routes.lean
#print axioms GPT.Routes.readout
#print axioms GPT.Routes.tile_covers
#print axioms GPT.Routes.cart_entry
#print axioms GPT.Routes.thin_certificate
#print axioms GPT.Routes.thin_apply
#print axioms GPT.Routes.block_certificate
#print axioms GPT.Routes.corrupted
#print axioms GPT.Routes.split_four
#print axioms GPT.Routes.diagonal_blocks
#print axioms GPT.Routes.mv_comp
#print axioms GPT.Routes.block_apply
#print axioms GPT.Routes.local_forms
#print axioms GPT.Routes.shared_dag
#print axioms GPT.Routes.diff_form
#print axioms GPT.Routes.shared_product
#print axioms GPT.Routes.form_slope
#print axioms GPT.Routes.forward
#print axioms GPT.Routes.reverse_pair
#print axioms GPT.Routes.gap_gradient
#print axioms GPT.Routes.hvp
#print axioms GPT.Routes.image_sum
#print axioms GPT.Routes.local_apply
#print axioms GPT.Routes.fusion
#print axioms GPT.Routes.compatible
#print axioms GPT.Routes.stale_rebuild
#print axioms GPT.Routes.growth
#print axioms GPT.Routes.scores
#print axioms GPT.Routes.sensitivities
#print axioms GPT.Routes.tied_scores
#print axioms GPT.Routes.unpack_sum
#print axioms GPT.Routes.packed_apply
#print axioms GPT.Routes.packed_score
#print axioms GPT.Routes.vector_scores
#print axioms GPT.Routes.prepared_counts
#print axioms GPT.Routes.derivative_counts
#print axioms GPT.Routes.change_units
#print axioms GPT.Routes.bounded_score
#print axioms GPT.Routes.bounded_apply
#print axioms GPT.Routes.bounded_tied
#print axioms GPT.Routes.bounded_fixture

-- ScheduleCost.lean
#print axioms GPT.ScheduleCost.maps
#print axioms GPT.ScheduleCost.rank_two
#print axioms GPT.ScheduleCost.attention
#print axioms GPT.ScheduleCost.packed
#print axioms GPT.ScheduleCost.unique
#print axioms GPT.ScheduleCost.calls
#print axioms GPT.ScheduleCost.storage
#print axioms GPT.ScheduleCost.limits
#print axioms GPT.ScheduleCost.refinement
#print axioms GPT.ScheduleCost.full_pair
#print axioms GPT.ScheduleCost.conventional
#print axioms GPT.ScheduleCost.conventional_full
#print axioms GPT.ScheduleCost.guarded

-- ScheduledGraph.lean
#print axioms GPT.Scheduled.left_map
#print axioms GPT.Scheduled.maps_eq
#print axioms GPT.Scheduled.row_eq
#print axioms GPT.Scheduled.block_eq
#print axioms GPT.Scheduled.output_eq
#print axioms GPT.Scheduled.update
#print axioms GPT.Scheduled.sample_eq
#print axioms GPT.Scheduled.command_eq
#print axioms GPT.Scheduled.trajectory
#print axioms GPT.Scheduled.reload

-- Session.lean
#print axioms GPT.Session.byte_roundtrip
#print axioms GPT.Session.next_byte
#print axioms GPT.Session.split
#print axioms GPT.Session.init_bound
#print axioms GPT.Session.extend
#print axioms GPT.Session.invalidate
#print axioms GPT.Session.batch_equivalence
#print axioms GPT.Session.action
#print axioms GPT.Session.pipeline
#print axioms GPT.Session.restore
#print axioms GPT.Session.resume

-- Statistics.lean
#print axioms GPT.Statistics.signed
#print axioms GPT.Statistics.mean_screen
#print axioms GPT.Statistics.panel
#print axioms GPT.Statistics.first
#print axioms GPT.Statistics.censor
#print axioms GPT.Statistics.ratios
#print axioms GPT.Statistics.sort
#print axioms GPT.Statistics.endpoints
#print axioms GPT.Statistics.gates
#print axioms GPT.Statistics.calibration
#print axioms GPT.Statistics.tails
#print axioms GPT.Statistics.guard

-- Tensor.lean
#print axioms GPT.Tensor.sum_congr
#print axioms GPT.Tensor.sum_add
#print axioms GPT.Tensor.sum_zero
#print axioms GPT.Tensor.sum_scale
#print axioms GPT.Tensor.sum_right
#print axioms GPT.Tensor.sum_swap
#print axioms GPT.Tensor.transpose
#print axioms GPT.Tensor.cube_congr
#print axioms GPT.Tensor.cube_scale
#print axioms GPT.Tensor.cube_sum
#print axioms GPT.Tensor.cube_swap
#print axioms GPT.Tensor.modes_eq
#print axioms GPT.Tensor.kron_transpose
#print axioms GPT.Tensor.modes_transpose
#print axioms GPT.Tensor.dense_cp
#print axioms GPT.Tensor.cp_dot
#print axioms GPT.Tensor.score_eq

-- TensorCosts.lean
#print axioms GPT.Tensor.repeated
#print axioms GPT.Tensor.cartesian_count
#print axioms GPT.Tensor.shapes
#print axioms GPT.Tensor.mode_count
#print axioms GPT.Tensor.three_sweeps
#print axioms GPT.Tensor.retained_schedule
#print axioms GPT.Tensor.flagship
#print axioms GPT.Tensor.exact_target
#print axioms GPT.Tensor.scaling_grid
#print axioms GPT.Tensor.cache
#print axioms GPT.Tensor.dot_counts
#print axioms GPT.Tensor.flagship_dot
#print axioms GPT.Tensor.reverse_counts
#print axioms GPT.Tensor.chain_slots
#print axioms GPT.Tensor.gemm_count
#print axioms GPT.Tensor.ffn_count
#print axioms GPT.Tensor.ffn_sizes
#print axioms GPT.Tensor.crossover

-- TensorExact.lean
#print axioms GPT.Tensor.Polynomial.bounded
#print axioms GPT.Tensor.HasD.le
#print axioms GPT.Tensor.HasD.unique
#print axioms GPT.Tensor.entry_grad
#print axioms GPT.Tensor.direct_grad
#print axioms GPT.Tensor.gradients_equal
#print axioms GPT.Tensor.front_eq
#print axioms GPT.Tensor.replace_prod
#print axioms GPT.Tensor.single_variation
#print axioms GPT.Tensor.cube_zero
#print axioms GPT.Tensor.direction_probe

-- TensorFFN.lean
#print axioms GPT.Tensor.term_eq
#print axioms GPT.Tensor.ffn_eq
#print axioms GPT.Tensor.up_down
#print axioms GPT.Tensor.ffn_layout
#print axioms GPT.Tensor.tr_mm
#print axioms GPT.Tensor.mm_assoc
#print axioms GPT.Tensor.inner_tr
#print axioms GPT.Tensor.mm_pullX
#print axioms GPT.Tensor.mm_pullA
#print axioms GPT.Tensor.inner_sum
#print axioms GPT.Tensor.low_rank

-- TensorFFNGrad.lean
#print axioms GPT.Tensor.inner_add
#print axioms GPT.Tensor.inner_symm
#print axioms GPT.Tensor.HasD.mmD
#print axioms GPT.Tensor.HasD.innerD
#print axioms GPT.Tensor.term_grad
#print axioms GPT.Tensor.ffn_grad
#print axioms GPT.Tensor.uv_grad

-- TensorGrad.lean
#print axioms GPT.Tensor.HasD.line
#print axioms GPT.Tensor.HasD.const
#print axioms GPT.Tensor.HasD.add
#print axioms GPT.Tensor.HasD.mul
#print axioms GPT.Tensor.HasD.scale
#print axioms GPT.Tensor.HasD.total
#print axioms GPT.Tensor.HasD.cartesian
#print axioms GPT.Tensor.HasD.dotD
#print axioms GPT.Tensor.product_slope
#print axioms GPT.Tensor.HasD.product
#print axioms GPT.Tensor.outer_dual
#print axioms GPT.Tensor.bilinear_grad
#print axioms GPT.Tensor.dot_scale
#print axioms GPT.Tensor.inner_scale
#print axioms GPT.Tensor.score_grad
#print axioms GPT.Tensor.accumulate
#print axioms GPT.Tensor.shared_key
#print axioms GPT.Tensor.zero_safe

-- TensorHead.lean
#print axioms GPT.Tensor.scaled_score
#print axioms GPT.Tensor.two_scans
#print axioms GPT.Tensor.score_pull
#print axioms GPT.Tensor.transform_pull
#print axioms GPT.Tensor.users_grad
#print axioms GPT.Tensor.shared_factors
#print axioms GPT.Tensor.expansion_order
#print axioms GPT.Tensor.expansion_grad

-- TensorRank.lean
#print axioms GPT.Tensor.sum_pick
#print axioms GPT.Tensor.basis_read
#print axioms GPT.Tensor.cp_rows
#print axioms GPT.Tensor.rows_eq
#print axioms GPT.Tensor.diagonal_path
#print axioms GPT.Tensor.cp_prod
#print axioms GPT.Tensor.kron_prod
#print axioms GPT.Tensor.tt_entry
#print axioms GPT.Tensor.mpo_entry
#print axioms GPT.Tensor.mpo_transpose
#print axioms GPT.Tensor.kron_compose
#print axioms GPT.Tensor.mpo_compose
#print axioms GPT.Tensor.rank_apply
#print axioms GPT.Tensor.rank_contract
#print axioms GPT.Tensor.composed_read

-- TensorReverse.lean
#print axioms GPT.Tensor.mode_step
#print axioms GPT.Tensor.sweep_dual
#print axioms GPT.Tensor.sweep_transpose
#print axioms GPT.Tensor.cube_add
#print axioms GPT.Tensor.pair_step
#print axioms GPT.Tensor.pair_add
#print axioms GPT.Tensor.reverse_input
#print axioms GPT.Tensor.direction_eq
#print axioms GPT.Tensor.pull_split
#print axioms GPT.Tensor.direction_dual
#print axioms GPT.Tensor.dense_grad

-- TensorWitness.lean
#print axioms GPT.Tensor.minor
#print axioms GPT.Tensor.admissible
#print axioms GPT.Tensor.outside
#print axioms GPT.Tensor.witness

-- Correspondence.lean
#print axioms GPT.NN.centered_loss
#print axioms GPT.NN.offset_loss
#print axioms GPT.NN.uniform_loss
#print axioms GPT.Session.batch_room
#print axioms GPT.Session.short_batch
#print axioms GPT.Session.full_batch
#print axioms GPT.Tensor.term_order
#print axioms GPT.Tensor.term_exact
#print axioms GPT.Tensor.inspect_exact
#print axioms GPT.Tensor.inspect_transpose
#print axioms GPT.Tensor.inspect_deltas

-- Combined.lean
#print axioms GPT.Combined.q_partition
#print axioms GPT.Combined.index_unique
#print axioms GPT.Combined.slot_unique
#print axioms GPT.Combined.q_coverage
#print axioms GPT.Combined.index_coverage
#print axioms GPT.Combined.slot_coverage
#print axioms GPT.Combined.layout
#print axioms GPT.Combined.block_room
#print axioms GPT.Combined.scores_eq
#print axioms GPT.Combined.scheduled_row
#print axioms GPT.Combined.pair_eq
#print axioms GPT.Combined.point_eq
#print axioms GPT.Combined.point_prefix
#print axioms GPT.Combined.stack_eq
#print axioms GPT.Combined.stack_prefix
#print axioms GPT.Combined.forward_eq
#print axioms GPT.Combined.logits_eq
#print axioms GPT.Combined.prefix_tape
#print axioms GPT.Combined.causal
#print axioms GPT.Combined.contraction
#print axioms GPT.Combined.dense_score
#print axioms GPT.Combined.dense_map
#print axioms GPT.Combined.cache_rows
#print axioms GPT.Combined.append
#print axioms GPT.Combined.gradient
#print axioms GPT.Combined.initial_factor
#print axioms GPT.Combined.positive_diagonal
#print axioms GPT.Combined.trajectory
#print axioms GPT.Combined.Cost.sizes
#print axioms GPT.Combined.Cost.row_range
#print axioms GPT.Combined.Cost.unique_score
#print axioms GPT.Combined.Cost.map_range
#print axioms GPT.Combined.Cost.products
#print axioms GPT.Combined.Cost.context
#print axioms GPT.Combined.Cost.live

-- Refinement.lean
#print axioms GPT.Refinement.scale_box
#print axioms GPT.Refinement.selected
#print axioms GPT.Refinement.disjoint
#print axioms GPT.Refinement.triple
#print axioms GPT.Refinement.units
#print axioms GPT.Refinement.shifted
#print axioms GPT.Refinement.product
#print axioms GPT.Refinement.total
#print axioms GPT.Refinement.axes
#print axioms GPT.Refinement.expanded
#print axioms GPT.Refinement.structured
#print axioms GPT.Refinement.sum_bound
#print axioms GPT.Refinement.prod_bound
#print axioms GPT.Refinement.encoding
#print axioms GPT.Refinement.capacity
#print axioms GPT.Refinement.carry
#print axioms GPT.Refinement.spacing
#print axioms GPT.Refinement.neighbours
#print axioms GPT.Refinement.guard_sticky
#print axioms GPT.Refinement.nearest
#print axioms GPT.Refinement.signed_nearest
#print axioms GPT.Refinement.finite
#print axioms GPT.Refinement.max_finite
#print axioms GPT.Refinement.encoded
#print axioms GPT.Refinement.borrow
#print axioms GPT.Refinement.wide_score
#print axioms GPT.Refinement.costs
#print axioms GPT.Refinement.word_work
#print axioms GPT.Refinement.examples

-- Lifetime.lean
#print axioms GPT.Lifetime.Window.capacity
#print axioms GPT.Lifetime.Window.offset
#print axioms GPT.Lifetime.Window.next
#print axioms GPT.Lifetime.Window.ordered
#print axioms GPT.Lifetime.Window.cardinal
#print axioms GPT.Lifetime.Window.pass_order
#print axioms GPT.Lifetime.Window.labels
#print axioms GPT.Lifetime.Window.small_pass
#print axioms GPT.Lifetime.partition
#print axioms GPT.Lifetime.shape
#print axioms GPT.Lifetime.multiwindow
#print axioms GPT.Lifetime.entry
#print axioms GPT.Lifetime.active_norm
#print axioms GPT.Lifetime.frozen
#print axioms GPT.Lifetime.active
#print axioms GPT.Lifetime.nonnegative
#print axioms GPT.Lifetime.commit
#print axioms GPT.Lifetime.checked
#print axioms GPT.Lifetime.roundtrip
#print axioms GPT.Lifetime.inference
#print axioms GPT.Lifetime.validation
#print axioms GPT.Lifetime.stream
#print axioms GPT.Lifetime.read_law
#print axioms GPT.Lifetime.law
#print axioms GPT.Lifetime.trained
#print axioms GPT.Lifetime.compose
#print axioms GPT.Lifetime.history
#print axioms GPT.Lifetime.readback
#print axioms GPT.Lifetime.inference_trace
#print axioms GPT.Lifetime.resume

-- LifetimeCache.lean
#print axioms GPT.Lifetime.ownership
#print axioms GPT.Lifetime.initial
#print axioms GPT.Lifetime.invalidation
#print axioms GPT.Lifetime.recover
#print axioms GPT.Lifetime.retained
#print axioms GPT.Lifetime.preserves
#print axioms GPT.Lifetime.action
#print axioms GPT.Lifetime.trajectory
#print axioms GPT.Lifetime.combined
#print axioms GPT.Lifetime.wide_eq
#print axioms GPT.Lifetime.expanded
#print axioms GPT.Lifetime.wide_cache

-- LifetimeAudit.lean
#print axioms GPT.Lifetime.Alignment.bounds
#print axioms GPT.Lifetime.Alignment.region
#print axioms GPT.Lifetime.Alignment.dispatch
#print axioms GPT.Lifetime.Alignment.ends
#print axioms GPT.Lifetime.Alignment.safe
#print axioms GPT.Lifetime.Control.restore_only
#print axioms GPT.Lifetime.Control.mixed_slots
#print axioms GPT.Lifetime.Control.expanded_slots
#print axioms GPT.Lifetime.Control.zero_product
#print axioms GPT.Lifetime.Control.zero_axis
#print axioms GPT.Lifetime.Control.mute_delta
#print axioms GPT.Lifetime.Control.masked_moments
#print axioms GPT.Lifetime.Control.compare
#print axioms GPT.Lifetime.Control.paired
#print axioms GPT.Lifetime.Control.repeats
#print axioms GPT.Lifetime.activity
#print axioms GPT.Lifetime.Cost.boundary
#print axioms GPT.Lifetime.Cost.horizon
#print axioms GPT.Lifetime.Cost.shakespeare
#print axioms GPT.Lifetime.Cost.witness
#print axioms GPT.Lifetime.Cost.files
