#!/usr/bin/env python3
"""Generate offline registry references from a compiled registry dump and specialist metadata.

Build: cc -std=c11 -Iinclude tools/mesh_registry_dump.c build/make/lib/libmesh.a -lm -o /tmp/mesh_registry_dump
Run:   python3 tools/mesh_registry_docs.py /tmp/mesh_registry_dump
Use --check to compare without changing the tracked files.
Use --contracts-only before rebuilding the dump when contracts change.
Use --examples-c FILE to write the C examples as one compilable translation unit.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

from mesh_request_schemas import registry_schemas
from mesh_inventory import catalogue_entries, generated_files

ROOT = Path(__file__).resolve().parent.parent

CONTRACT_HEADER = ROOT / 'include/internal/registry/contracts.h'

# Additional operations registered by Mesh's bridges and adapters.
BRIDGE_CONTRACTS = {
    ('core', 'function.contract'): 'Compute the sum of products of entries with matching ordered vector labels.',
    ('core', 'function.sum'): 'Sum the entries of an explicitly stored numeric vector.',
    ('core', 'vector.entry'): 'Read the explicitly stored numeric vector entry at an index.',
    ('S01', 'convert.modular_affine'): 'Bind an explicit bits width to the legacy modular affine map.',
    ('S08', 'convert.interval'): 'Enclose an exact scalar in finite binary64 with outward bounds.',
    ('S08', 'convert.rational'): 'Embed an exact integral scalar in the rationals with denominator one.',
    ('S09', 'convert.affine'): 'Encode each coordinate truth table as a diagonal affine Boolean map.',
    ('S12', 'convert.control_xor'): 'Embed the explicit legacy nonlinear map in shared-control XOR form.',
    ('S12', 'map.compare_composed'): 'Compare the composed shared-control XOR map with a third map.',
    ('S13', 'convert.indicator'): 'Encode a product set as one separated Boolean indicator term.',
    ('S15', 'distribution.expectation'): 'Contract weights with the observable and divide by positive total weight.',
    ('S15', 'distribution.expectation_unit_mass'): 'Contract a separated observable with certified unit-mass Q weights or interval weights returned by normalization.',
    ('S15', 'distribution.normalize'): 'Divide separated nonnegative weights by their positive total.',
    ('S15', 'function.pullback'): 'Evaluate a separated observable after a shared-control XOR map.',
    ('S15', 'function.sum_conditioned'): 'Sum a separated function after fixing the designated axes.',
    ('S17', 'linear.contract_applied'): 'Compute the inner product of the first function with the operator applied to the third operand.',
    ('S18', 'convert.tt'): 'Encode a Boolean, natural, Z, Q or interval CP sum with tensor-train bonds.',
    ('S18', 'distribution.expectation'): 'Contract tensor-train weights with the observable and divide by positive total weight.',
    ('S18', 'distribution.expectation_unit_mass'): 'Contract a tensor-train observable with certified unit-mass Q weights or interval weights returned by normalization.',
    ('S18', 'distribution.normalize'): 'Divide tensor-train nonnegative weights by their positive total.',
    ('S18', 'function.sum_conditioned'): 'Sum the tensor train with the given axes fixed, using selected core slices.',
    ('S19', 'convert.mpo'): 'Encode a Kronecker sum of products as a matrix product operator.',
    ('S19', 'linear.contract_applied'): 'Compute the inner product of the first tensor train with the operator applied to the third operand.',
    ('S23', 'convert.cp'): 'Encode each sparse Boolean monomial as a separated term.',
    ('S23', 'convert.walsh'): 'Expand Z or Q Boolean monomials in the Walsh basis with Q coefficients.',
    ('S24', 'convert.polynomial_boolean'): 'Expand Z or Q Walsh characters in the sparse Boolean monomial basis.',
    ('S32', 'function.evaluate'): 'Follow the supplied Boolean assignment through the ordered decision diagram.',
    ('S33', 'distribution.expectation'): 'Eliminate the product of the weights and observable, then divide by positive total weight.',
    ('S33', 'distribution.expectation_unit_mass'): 'Eliminate the product of the observable and certified unit-mass Q weights or interval weights returned by normalization.',
    ('S33', 'distribution.normalize'): 'Represent a factor graph with nonnegative weights divided by their positive total.',
    ('S33', 'function.evaluate'): 'Multiply the local factor entries at the supplied assignment in the declared semiring.',
    ('S43', 'bounds.endpoint'): 'Return the selected lower or upper endpoint on the requested box axis.',
    ('S43', 'bounds.is_empty'): 'Test the empty-box marker.',
    ('S48', 'convert.cp'): 'Retain the separated CP function represented by the field.',
    ('S49', 'convert.field'): 'Wrap the supplied CP or TT function as one labelled field component.',
    ('S49', 'convert.function'): 'Retain the selected field component in its underlying CP or TT format.',
    ('S49', 'field.materialize_projected_tile'): 'Sum the projected axes and emit the requested bounded row-major tile.',
}

ROUTE_CONTRACTS = {
    'S35.numeric_dag.path_total.v1': 'MeshNumericDagInput sums path weights in the selected semiring across the source and sink sets. A shared source and sink contributes the empty path.',
    'S35.numeric_dag.reachability.v1': 'MeshNumericDagInput follows edges whose weights differ from the semiring zero. Min-plus cost zero is present and positive infinity is absent.',
    'S35.numeric_dag.shortest_path.v1': 'MeshNumericDagInput requires min-plus weights. Return the minimum distance and a vertex path, choosing the lowest numbered sink on a tie.',
    'S27.observation.evaluate.v1': 'Evaluate the observable at the selected configuration and return a scalar in the observable domain.',
    'S01.modular.compare.v1': 'Compare maps at their shared, stored modular width and return symbolic counts and a witness when different.',
    'S01.modular.compose.v1': 'Compose outer after inner at their shared, stored modular width with checked i64 coefficients.',
}

INPUT_SCHEMAS = {
    'MeshIntegerAffine': (
        'families/integer_logic.h', 'int64_t scale; int64_t offset',
        'The two coefficients define scale × x + offset. The comparison request supplies the modular width.'),
    'MeshGroupedBernoulliInput': (
        'mesh.h', 'double bias; const MeshGroupedBernoulli *groups; size_t group_count',
        'Each group stores uint64_t count followed by double weight and probability. Use finite bias and active '
        'weights with a probability in [0,1]. Trials are independent.'),
    'MeshLinearModel': (
        'families/linear_algebra.h', 'const MeshLinearAxisGroup *groups; size_t group_count',
        'Each group stores uint64_t count, double vector[2], double diagonal[2], and double off_diagonal. '
        'The diagonal entries and shared off-diagonal define a symmetric two-by-two matrix. An active '
        'group has a finite, nonzero vector factor and finite matrix entries.'),
    'MeshNonlinearMap': (
        'families/non_linear.h', 'uint8_t mask[16]',
        'Each mask is in [0,15]. Table index s is the four-bit parity context with context bit j formed '
        'by XORing input bits at positions congruent to j modulo 4. The selected mask flips up to four pivot bits.'),
    'MeshProbabilityModel': (
        'families/probabilistics.h', 'const MeshProbabilityGroup *groups; size_t group_count',
        'Each group contains uint64_t count and double probability. Use probabilities in [0,1] for active '
        'groups of independent Bernoulli trials.'),
    'MeshDynamicsInput': (
        'families/dynamics.h', 'uint64_t free_bits; uint8_t next[MESH_DYNAMICS_CONTEXTS]; uint8_t events',
        'The eight entries of next are context IDs 0 through 7. Bit j of events designates context j as an '
        'event and free_bits is the count beyond the three pivots.'),
    'MeshCalculusModel': (
        'families/calculus.h', 'const MeshCalculusGroup *groups; size_t group_count',
        'Each group contains uint64_t count, double base, and double slope. Active groups have positive '
        'finite base and finite slope.'),
    'MeshNumberInput': (
        'arithmetic', 'MeshIntegerInput numerator, denominator; MeshInterval interval; bool positive_infinity',
        'For a rational scalar, supply a signed numerator and a positive denominator. A zero-initialized denominator '
        'denotes one. Each MeshIntegerInput stores sign, limb_count and limbs in that order. Limbs give the '
        'magnitude in little-endian base 2³², with no leading zero limb. A zero integer uses sign and limb_count zero.'),
    'MeshDyadicCountInput': (
        'arithmetic', 'size_t term_count; const MeshDyadicTermInput *terms',
        'Each MeshDyadicTermInput has uint64_t exponent followed by MeshIntegerInput coefficient. '
        'Supply strictly increasing exponents and nonzero signed coefficients. A coefficient uses sign, limb_count '
        'and little-endian base-2³² limbs. An empty descriptor represents zero.'),
    'MeshUnaryInput': (
        'discrete', 'size_t n; const uint64_t *axis_ids; const uint8_t *tables',
        'Supply n unique axis IDs and one truth-table byte per axis. Bits 0 and 1 give the outputs for local '
        'inputs 0 and 1. All higher bits must be zero.'),
    'MeshCpInput': (
        'separated', 'MeshDomain domain; const uint64_t *axis_ids, *arities; size_t axis_count, term_count; '
                     'const MeshNumberInput *coefficients; size_t coefficient_count',
        'Use unique axis IDs and positive arities. Each term has one factor per axis, stored in term, axis, '
        'coordinate order. The coefficient count is term_count × sum(arities), or one scalar per term at zero axes.'),
    'MeshGroupedProductInput': (
        'separated', 'MeshDomain domain; const MeshAxisGroup *groups; size_t group_count; '
                     'const MeshNumberInput *coefficients; size_t coefficient_count',
        'Each group has id_base, count and arity in that order. It represents count consecutive IDs using a '
        'single factor of length arity. Supply disjoint active ID ranges and sum(arity) entries in group order.'),
    'MeshKroneckerInput': (
        'tensor', 'MeshDomain domain; const uint64_t *output_axis_ids, *input_axis_ids, *output_arities, *input_arities; '
                  'size_t axis_count, term_count; const MeshNumberInput *coefficients; size_t coefficient_count',
        'Supply at least one axis with unique input and output IDs in each space and positive arities. '
        'Store a row-major matrix per term and axis, with input columns varying fastest. '
        'The total coefficient count is term_count × sum(output_arity × input_arity).'),
    'MeshTtInput': (
        'tensor', 'MeshDomain domain; const uint64_t *axis_ids, *arities, *ranks; size_t axis_count; '
                  'const MeshNumberInput *coefficients; size_t coefficient_count',
        'Use unique axis IDs, positive local arities, and axis_count + 1 positive ranks with endpoints one. '
        'Store each core in previous bond, coordinate, next bond order. Count the entries across all cores. '
        'A zero-axis train has one rank of one and one scalar coefficient.'),
    'MeshMpoInput': (
        'tensor', 'MeshDomain domain; const uint64_t *output_axis_ids, *input_axis_ids, *output_arities, *input_arities, *ranks; '
                  'size_t axis_count; const MeshNumberInput *coefficients; size_t coefficient_count',
        'Supply at least one axis, positive local arities, unique labels per axis space, and axis_count + 1 positive ranks with '
        'endpoints one. Store cores by previous bond, output coordinate, input coordinate, and next bond. '
        'The count is the total number of stored core entries.'),
    'MeshLowRankInput': (
        'matrix', 'MeshDomain domain; size_t rows, columns, rank; const MeshNumberInput *u, *v; size_t u_count, v_count',
        'U has rows × rank entries and V has columns × rank entries, both row-major with rank varying fastest. '
        'Set the two counts to the corresponding products.'),
    'MeshCsrInput': (
        'matrix', 'MeshDomain domain; size_t rows, columns, nnz; const size_t *row_offsets, *column_indices; '
                  'size_t row_offset_count, column_index_count; const MeshNumberInput *values; size_t value_count',
        'Supply rows + 1 offsets starting at zero and ending at nnz. Supply nnz column indices and values. '
        'Within a row the column indices are strictly increasing and in range. Every stored coefficient is nonzero.'),
    'MeshBandedInput': (
        'matrix', 'MeshDomain domain; size_t dimension, lower, upper; const MeshNumberInput *values; size_t value_count',
        'Store dimension × (lower + upper + 1) entries in row order. Slot d of row i corresponds to column '
        'i + d − lower. Use zero coefficients for slots outside the matrix.'),
    'MeshNumericVectorInput': (
        'vector', 'MeshDomain domain; size_t length; const uint64_t *axis_ids; const MeshNumberInput *entries',
        'Supply length entries in label order. Labels are unique. A null axis_ids pointer supplies labels 0 through length − 1.'),
    'MeshSymbolicInput': (
        'symbolic', 'size_t axis_count, term_count; const uint64_t *axis_ids, *supports; '
                    'const MeshNumberInput *coefficients; MeshDomain domain',
        'Supply strictly increasing axis IDs and one coefficient per support. '
        'Each support uses ceil(axis_count/64) uint64_t words with bit i naming axis_ids[i]. '
        'Store supports in strictly increasing lexicographic word order and zero the unused bits. '
        'A support with no set bits names the constant term. Stored coefficients must be nonzero.'),
    'MeshAffineGF2Input': (
        'discrete', 'size_t rows, cols; const uint64_t *input_ids, *output_ids; const uint64_t *matrix, *bias',
        'Supply cols input IDs, rows output IDs, ceil(cols/64) words per row of matrix, '
        'and ceil(rows/64) words of bias. Pack variable j into bit j of the corresponding row and zero unused bits.'),
    'MeshConstraintsInput': (
        'discrete', 'size_t rows, cols; const uint64_t *input_ids, *output_ids; const uint64_t *matrix, *bias',
        'This alias of MeshAffineGF2Input uses input_ids for variables and output_ids for distinct equation IDs. '
        'Supply one packed bit row per equation and pack the right-hand side into bias. Zero all unused bits.'),
    'MeshControlXorInput': (
        'discrete', 'size_t n, k; const uint64_t *axis_ids, *control, *masks',
        'Supply n unique axis IDs. The control matrix has k independent packed rows with ceil(n/64) words per row. '
        'Supply 2^k packed XOR masks of the same row width in control-value order, with unused bits zero.'),
    'MeshProductSetInput': (
        'discrete', 'size_t n; const uint64_t *axis_ids, *arities; const size_t *offsets; const uint64_t *values',
        'Supply n unique axis IDs and positive arities. Offsets has n + 1 entries, begins at zero, and partitions values '
        'into sorted distinct blocks. Each value lies in the corresponding zero-based local domain.'),
    'MeshRelationInput': (
        'discrete', 'MeshDomain domain; size_t rows, cols; const uint64_t *row_ids, *col_ids; '
                    'const MeshNumberInput *entries',
        'Supply ordered, unique state IDs in each axis space and rows × cols coefficients in row-major order. '
        'The domain is Boolean, natural, nonnegative Q, or min-plus. Min-plus accepts rational costs and positive infinity.'),
    'MeshUnivariateInput': (
        'polynomial', 'MeshDomain domain; size_t term_count; const MeshPolynomialTermInput *terms',
        'Each term stores uint64_t exponent followed by MeshNumberInput coefficient. Supply strictly increasing '
        'nonnegative exponents, nonzero coefficients, and domain Z, Q, or interval. A zero-term input represents zero.'),
    'MeshContinuousCpInput': (
        'polynomial', 'MeshDomain domain; size_t axis_count, term_count; const uint64_t *axis_ids; '
                      'const MeshUnivariateInput *factors; size_t factor_count; '
                      'const MeshNumberInput *lower_bounds, *upper_bounds',
        'Use unique IDs. Store factors in term then axis order, one local polynomial for every term and axis, '
        'with the model domain Q or interval. At zero axes, supply one constant factor per term. Optional bounds '
        'are either both absent or both arrays of axis_count entries defining an admitted closed box.'),
    'MeshRankOneFamilyInput': (
        'simulation', 'MeshDomain domain; size_t dimension, parameter_count; '
                      'const MeshNumberInput *base_lower, *direction, *forcing, *weights; MeshNumberInput offset',
        'Store the symmetric base matrix by packed lower-triangular rows, including the diagonal. Direction and '
        'forcing each have dimension entries and weights has parameter_count entries. Basis and parameter IDs '
        'are sequential. Use exact Q or finite enclosure arithmetic.'),
    'MeshNilpotentFamilyInput': (
        'simulation', 'MeshDomain domain; size_t dimension, variable_count, max_depth; const uint64_t *layers; '
                      'const MeshNumberInput *forcing; const MeshNilpotentEdgeInput *edges; size_t edge_count',
        'Provide dimension layers in nondecreasing order, each at most max_depth, and dimension forcing values '
        'in Z or Q. Each edge stores size_t row, col, variable followed by MeshNumberInput coefficient. '
        'Edges are sorted by row and each goes to a strictly higher layer. Variable indices are zero-based.'),
    'MeshNumericDagInput': (
        'dag', 'MeshDomain domain; size_t vertex_count, edge_count, source_count, sink_count; '
               'const MeshNumericDagEdge *edges; const size_t *sources, *sinks',
        'Number vertices in topological order. Each edge has size_t from, to followed by MeshNumberInput weight. '
        'Store edges in nondecreasing source order with from < to. Source and sink sets are nonempty, sorted, '
        'duplicate-free and in range. Boolean, natural, nonnegative Q, and min-plus weights are admitted.'),
    'MeshWoodburyInput': (
        'structured_numeric', 'MeshDomain domain; size_t dimension, rank; const MeshNumberInput *a0, *u, *v, *c, *f, *w, *x0',
        'Store A0 as dimension × dimension, each of U, V, W as dimension × rank, and C as rank × rank. '
        'Matrices are row-major. The vectors f and x0 each have dimension entries. '
        'Supply exact Q data with A0 nonsingular, A0 W = U, and A0 x0 = f.'),
    'MeshRecurrenceI64Input': (
        'process', 'size_t order; const int64_t *coefficients; const int64_t *initial',
        'Supply a positive order and two arrays of that length. The initial vector stores a[0] through a[order−1]. '
        'Coefficient j multiplies the j-th oldest term in the next recurrence update.'),
    'MeshDeterministicAutomatonInput': (
        'process', 'size_t states, alphabet, start; const size_t *transition; const uint8_t *accept',
        'Supply positive state and alphabet counts. The start is a state index. Each transition at '
        'symbol × states + state is a destination index. Each of the states accept flags is zero or one.'),
    'MeshBddInput': (
        'structured_discrete', 'size_t axis_count, node_count, root; const uint64_t *axis_ids; const MeshBddNode *nodes',
        'Give distinct axis IDs in decision order. Node i has ID i + 2 and stores size_t level, low, high in that order. '
        'Terminal IDs are 0 and 1. Children have smaller IDs, and each nonterminal child uses a later axis level. '
        'Equal children and duplicate node triples are invalid.'),
    'MeshFactorGraphInput': (
        'structured_discrete', 'MeshDomain domain; size_t axis_count, factor_count, elimination_count; '
                               'const uint64_t *axis_ids; const size_t *arities, *elimination_order; const MeshFactorInput *factors',
        'Supply at most 63 axes with unique IDs and positive arities. The elimination order lists distinct axis positions. '
        'Each MeshFactorInput has uint64_t scope, size_t entry_count, and const MeshNumberInput *entries in that order. '
        'Scope bit i names axis position i. Store each factor table in row-major order with its last scoped axis varying fastest.'),
    'MeshGraphCsrInput': (
        'structured_discrete', 'size_t vertex_count, edge_count; const size_t *offsets, *destinations',
        'Supply vertex_count + 1 nondecreasing offsets from zero to edge_count and one in-range destination vertex '
        'per edge. The offset interval for a vertex gives its outgoing edges.'),
    'MeshMarkovRationalInput': (
        'process', 'size_t states; const uint64_t *initial_numerators, *initial_denominators; '
                   'const uint64_t *transition_numerators, *transition_denominators',
        'Supply states entries for the initial row vector and states × states for the row-major transition matrix. '
        'Use unsigned numerators and positive denominators. The initial vector and each transition row sum exactly to one.'),
    'MeshBernoulliPgfInput': (
        'process', 'size_t groups; const MeshBernoulliGroup *group',
        'Each independent group stores uint64_t repeat, numerator, denominator in that order. Repeat counts the '
        'identically distributed trials. The denominator is positive and the numerator is at most the denominator.'),
    'MeshStatsInput': (
        'process', 'size_t dimensions, groups; const int64_t *rows; const uint64_t *weights, *repeats',
        'Use a positive feature count. Store groups × dimensions signed row entries in group then feature '
        'order. Supply one positive weight and repeat per group. Features use consecutive indices in that order.'),
    'MeshNewtonPolynomialInput': (
        'structured_numeric', 'MeshDomain domain; size_t length; const MeshNumberInput *nodes, *coefficients',
        'Supply a Q or interval Newton representation with length ordered nodes and coefficients. Each coefficient '
        'multiplies the product of factors x minus each preceding node, using the supplied order.'),
    'MeshModularSignalInput': (
        'structured_numeric', 'size_t length; const uint32_t *coefficients',
        'Supply length residues as increasing-degree coefficients, each smaller than the prime 998244353.'),
    'MeshPiecewisePolynomialInput': (
        'structured_fields', 'MeshDomain domain; size_t cell_count; const MeshNumberInput *breakpoints; '
                             'const MeshUnivariateInput *cells',
        'Supply cell_count + 1 strictly increasing breakpoints and one polynomial per cell in the same '
        'domain, Q or interval. Interval breakpoints are finite singletons. Each polynomial uses the global coordinate.'),
    'MeshBoxInput': (
        'bounds', 'MeshDomain domain; size_t length; const MeshNumberInput *lower, *upper',
        'Supply two arrays of length entries with ordered endpoints. Use Q or finite singleton intervals, '
        'with matching domains for both operands of a binary box operation.'),
    'MeshAffineBoundsInput': (
        'bounds', 'MeshDomain domain; size_t rows, columns; const MeshNumberInput *coefficients, *bias; '
                  'size_t coefficient_count, bias_count',
        'Use Q or finite singleton intervals. Store rows × columns coefficients in row-major order and '
        'rows bias entries. Set the explicit counts to those lengths.'),
    'MeshAffine3Input': (
        'structured_fields', 'MeshDomain domain; MeshNumberInput matrix[9]; MeshNumberInput bias[3]',
        'Store the 3 × 3 matrix in row-major order and a three-entry bias. The input is a column vector '
        'with axis labels 0, 1, 2. Use exact Q or interval data in consistent units.'),
    'MeshGridKernelInput': (
        'grid', 'MeshDomain domain; MeshGridBoundary boundary; size_t axis_count; const MeshGridKernelAxis *axes',
        'Choose Q or interval and MESH_BOUNDARY_ZERO or MESH_BOUNDARY_PERIODIC. Each local axis contains '
        'uint64_t axis_id, length, size_t tap_count, const int64_t *offsets, const MeshNumberInput *weights, '
        'and MeshNumberInput spacing, in that order. Offsets and weights each have tap_count entries.'),
    'MeshSeparableFieldInput': (
        'grid', 'const MeshValue *function',
        'Provide a same-context CP handle using two or three axes and a Q or interval domain. Import retains the handle.'),
    'MeshStructuredFieldInput': (
        'structured_fields', 'uint64_t component_id; const MeshValue *values',
        'Supply the label and a same-context CP or TT handle. Import retains the handle.'),
    'MeshStructuredVectorFieldInput': (
        'structured_fields', 'size_t component_count; const uint64_t *component_ids; const MeshValue *const *components',
        'Supply component_count unique labels and same-context CP or TT handles, all sharing format, domain, '
        'ordered axis IDs and arities. Import retains each handle.'),
    'MeshExpressionInput': (
        'expression', 'MeshDomain domain; size_t input_count, node_count, root; '
                      'const uint64_t *input_ids; const MeshExpressionNode *nodes',
        'Supply a Q or interval scalar DAG with node_count entries and root as a node index. '
        'Pass distinct input_ids in slot order, or null for consecutive slot IDs. '
        'Each MeshExpressionNode stores op, slot, left, right, exponent, constant in that order. '
        'Inputs use slot, constants use constant, binary operations use left and right, and powers use left and exponent. '
        'Operands reference earlier nodes.'),
    'MeshRidgeDesignInput': (
        'structured_numeric', 'MeshDomain domain; size_t rows, columns, rank; '
                              'const MeshNumberInput *u, *v, *y; MeshNumberInput lambda',
        'Store U as rows × rank and V as columns × rank, both row-major. Supply rows targets in y '
        'and a strictly positive lambda in Q, or an interval with positive lower endpoint.'),
}

REFERENCE_CASES = {
    'S01': {
        'pin': 'S01.affine.compare.v1',
        'function': 'legacy_affine_compare', 'operation': 'map.compare', 'u64_attribute': 'bits',
        'operands': (('left', 'MeshIntegerAffine', 'legacy.integer_affine@1'),
                     ('right', 'MeshIntegerAffine', 'legacy.integer_affine@1')),
        'note': 'The U64 width binds comparison modulo 2^bits. The tuple carries symbolic agreement and '
                'disagreement counts and a counterexample when the maps differ. Composition takes outer then '
                'inner and checks signed coefficient overflow. `convert.modular_affine` binds the width to a '
                'reusable modular handle.',
        'math': 'discrete.md',
    },
    'S02': {
        'pin': 'S02.moments.v1',
        'function': 'grouped_bernoulli_moments', 'operation': 'distribution.moments12', 'enclosed_default': True,
        'operands': (('distribution', 'MeshGroupedBernoulliInput', 'legacy.fp_groups@1'),),
        'note': 'Returns enclosed scalar mean and population variance in that order. A supported binary64 '
                'environment and finite interval arithmetic are required. The bias shifts the mean. S38 '
                'offers a separate count-distribution representation with exact rational probabilities.',
        'math': 'process.md',
    },
    'S03': {
        'pin': 'S03.rayleigh.v1',
        'function': 'product_rayleigh', 'operation': 'linear.rayleigh', 'enclosed_default': True,
        'operands': (('model', 'MeshLinearModel', 'legacy.linear_groups@1'),),
        'note': 'The result encloses the Rayleigh quotient of the tensor-product vector and Kronecker-sum '
                'operator. Repetition contributes a multiplicity without constructing the repeated factors. '
                'A valid floating-point environment and finite bounds are required. S47 also computes '
                'Rayleigh quotients for labelled grid stencils and product vectors.',
        'math': 'grid.md',
    },
    'S04': {
        'pin': 'S04.xor.compare.v1',
        'function': 'legacy_xor_compare', 'operation': 'map.compare', 'u64_attribute': 'bits',
        'operands': (('left', 'MeshNonlinearMap', 'legacy.nonlinear_map@1'),
                     ('right', 'MeshNonlinearMap', 'legacy.nonlinear_map@1')),
        'note': 'Supply a common width of at least four. The result tuple carries two symbolic counts and '
                'a low-pivot input witnessing a difference when the maps differ. At that width, S12 '
                '`convert.control_xor` embeds the same map with explicit parity rows.',
        'math': 'discrete.md',
    },
    'S05': {
        'pin': 'S05.parity.v1',
        'function': 'independent_odd_probability', 'operation': 'distribution.parity_odd', 'enclosed_default': True,
        'operands': (('distribution', 'MeshProbabilityModel', 'legacy.parity_groups@1'),),
        'note': 'Returns a binary64 enclosure of the probability of an odd number of successes. '
                'Zero total trials gives zero. Runtime admission requires round-to-nearest and gradual underflow. '
                'S38 provides full probability-prefix queries for grouped Bernoulli counts.',
        'math': 'process.md',
    },
    'S06': {
        'pin': 'S06.summarize.v1',
        'function': 'dynamics_first_hits', 'operation': 'dynamics.summarize',
        'operands': (('dynamics', 'MeshDynamicsInput', 'legacy.dynamics@1'),),
        'note': 'The compact summary stores the first event time after at least one step for every context. '
                'Use `dynamics.event_count` on its result with U64 `horizon` to count initial states that '
                'hit an event by that time. Horizon zero gives zero. Every qualifying context contributes '
                'exactly 2^free_bits states.',
        'math': 'process.md',
    },
    'S07': {
        'pin': 'S07.sensitivity.v1',
        'function': 'product_log_derivative', 'operation': 'calculus.log_derivative_at_zero', 'enclosed_default': True,
        'operands': (('product', 'MeshCalculusModel', 'legacy.calculus_groups@1'),),
        'note': 'Returns an enclosure of the product derivative at zero divided by the product value there. '
                'It sums normalized local slopes times repeat counts, with zero for an empty product. '
                'Finite interval arithmetic and a valid floating-point environment are required.',
        'math': 'expression.md',
    },
    'S08': {
        'pin': 'S08.compare.sparse.v1',
        'function': 'count_compare', 'operation': 'count.compare',
        'operands': (('left', 'MeshDyadicCountInput', 'count.dyadic_sparse@1'),
                     ('right', 'MeshDyadicCountInput', 'count.dyadic_sparse@1')),
        'note': 'The exact scalar is −1, 0 or 1 according to the ordering of the two signed expressions. '
                'Large exponents can be compared through a leading-term certificate. Comparison can refuse when '
                'neither the certificate nor bounded expansion fits. `count.materialize` requests an explicit '
                'integer subject to the output and coefficient caps and requires a policy allowing dense results.',
        'math': 'arithmetic.md',
    },
    'S09': {
        'pin': 'S09.unary.image_count.v1',
        'function': 'unary_image_count', 'operation': 'map.image_count',
        'operands': (('map', 'MeshUnaryInput', 'bool.unary_product@1'),),
        'note': 'The symbolic result counts distinct output vectors. Each nonconstant truth table doubles '
                'the image size. `map.preimage_count` instead takes one explicit target in axis order and counts '
                'assignments reaching it. `convert.affine` builds the equivalent diagonal GF(2) affine map.',
        'math': 'discrete.md',
    },
    'S10': {
        'pin': 'S10.affine.preimage_count.v1',
        'function': 'affine_preimages', 'operation': 'map.preimage_count', 'u64_list_attribute': 'target',
        'operands': (('map', 'MeshAffineGF2Input', 'bool.affine@1'),),
        'note': 'Supply one target bit per output axis in output order. Rectangular and rank-deficient maps are '
                'valid. The exact symbolic result counts inputs mapped to the target, or gives zero when the '
                'target is unreachable. The same map can act on a Walsh spectrum through S24 `function.pullback`.',
        'math': 'discrete.md',
    },
    'S11': {
        'pin': 'S11.constraints.count.v1',
        'function': 'constraint_count', 'operation': 'constraints.count',
        'operands': (('constraints', 'MeshConstraintsInput', 'bool.constraints@1'),),
        'note': 'The symbolic result counts complete satisfying assignments and is zero for inconsistent equations. '
                '`constraints.witness` returns one assignment for a feasible system. `constraints.project` takes '
                'the variable IDs to retain and returns equations for their possible assignments.',
        'math': 'discrete.md',
    },
    'S12': {
        'pin': 'S12.control.compare.v1',
        'function': 'control_compare', 'operation': 'map.compare',
        'operands': (('left', 'MeshControlXorInput', 'bool.control_xor@1'),
                     ('right', 'MeshControlXorInput', 'bool.control_xor@1')),
        'note': 'The maps must share the ordered axis IDs and control matrix. The tuple has symbolic agreement '
                'and disagreement counts, and a Boolean input witness when the maps differ. '
                '`convert.control_xor` converts a supported legacy map using an explicit `bits` width. '
                '`map.compare_composed` compares a composed pair against a reference.',
        'math': 'discrete.md',
    },
    'S13': {
        'pin': 'S13.product.count.v1',
        'function': 'product_set_count', 'operation': 'set.count',
        'operands': (('set', 'MeshProductSetInput', 'set.product@1'),),
        'note': 'The result is the exact natural number of tuples in the Cartesian product. An empty local set '
                'makes the product empty. Use `convert.indicator` to obtain a Boolean CP membership function or '
                '`set.contains` with a coordinate tuple to test membership directly.',
        'math': 'discrete.md',
    },
    'S14': {
        'pin': 'S14.relation.power.v1',
        'function': 'relation_power', 'operation': 'relation.power', 'u64_attribute': 'power',
        'operands': (('relation', 'MeshRelationInput', 'relation.chain@1'),),
        'note': 'Power requires a square relation with identical ordered row and column IDs. Power zero returns '
                'the semiring identity. Query the result with `relation.endpoint` and U64 indices `row` and `col` '
                'for a scalar that follows the relation domain. Omitting both attributes returns a retained '
                'relation handle. `relation.compose` joins matching ordered intermediate labels.',
        'math': 'discrete.md',
    },
    'S15': {
        'pin': 'S15.cp.contract.v1',
        'function': 'cp_contract', 'operation': 'function.contract',
        'operands': (('left', 'MeshCpInput', 'function.cp@1'), ('right', 'MeshCpInput', 'function.cp@1')),
        'note': 'Use the same ordered axis IDs, arities and coefficient domain for both CP operands. '
                'The request sums pairwise products in that domain’s semiring. Interval results need an enclosed policy. '
                'Use `convert.tt` for Boolean, natural, Z, Q or interval CP. Min-plus CP cannot take this bridge.',
        'math': 'separated.md',
    },
    'S16': {
        'pin': 'S16.grouped.sum.v1',
        'function': 'grouped_sum', 'operation': 'function.sum',
        'operands': (('grouped', 'MeshGroupedProductInput', 'function.grouped_product@1'),),
        'note': 'The sum raises each local factor sum to its repeat count and multiplies the results in the '
                'declared Z, N, Q, Boolean, or interval semiring. `function.evaluate_counts` uses multiplicities '
                'in factor-entry order. Repeats stay compact and coefficient growth remains subject to limits.',
        'math': 'separated.md',
    },
    'S17': {
        'pin': 'S17.kronecker.apply.v1',
        'function': 'kronecker_apply', 'operation': 'linear.apply',
        'operands': (('matrix', 'MeshKroneckerInput', 'linear.kronecker_sum@1'),
                     ('vector', 'MeshCpInput', 'function.cp@1')),
        'note': 'Match the CP axis IDs and arities to the operator’s input axes in order, and use the same Z, Q, '
                'or interval domain. The returned CP uses the output axes. `convert.mpo` represents the operator '
                'as an MPO. `linear.contract_applied` takes a left CP, the operator and a right CP.',
        'math': 'tensor.md',
    },
    'S18': {
        'pin': 'S18.tt.contract.v1',
        'function': 'tensor_train_contract', 'operation': 'function.contract',
        'operands': (('left', 'MeshTtInput', 'function.tt@1'), ('right', 'MeshTtInput', 'function.tt@1')),
        'note': 'The ordered IDs, arities and domains must match. The bond ranks may differ. The supported domains '
                'are Z, N, Q, Boolean and interval. `function.sum_conditioned` sums after fixing the axes and '
                'coordinates given by paired U64 list attributes `axes` and `indices`.',
        'math': 'tensor.md',
    },
    'S19': {
        'pin': 'S19.mpo.apply.v1',
        'function': 'mpo_apply', 'operation': 'linear.apply',
        'operands': (('matrix', 'MeshMpoInput', 'linear.mpo@1'), ('vector', 'MeshTtInput', 'function.tt@1')),
        'note': 'Supply a tensor train matching the MPO input axis IDs and arities in order. Both operands use Z, Q, '
                'or interval coefficients in the same domain. The output is a tensor train on the operator’s output '
                'axes with product bond ranks. The F02 contraction request `linear.contract_applied` avoids storing that train.',
        'math': 'tensor.md',
    },
    'S20': {
        'pin': 'S20.low_rank.apply.v1',
        'function': 'low_rank_apply', 'operation': 'linear.apply',
        'operands': (('matrix', 'MeshLowRankInput', 'linear.low_rank@1'),
                     ('vector', 'MeshNumericVectorInput', 'vector.number@1')),
        'note': 'Use matching Z, Q, or interval domains for the matrix and vector, with one vector entry per column '
                'and consecutive labels starting at zero. The result is a numeric vector with one entry per row. '
                'The call uses the supplied factors for U(Vᵀx).',
        'math': 'matrix.md',
    },
    'S21': {
        'pin': 'S21.csr.apply.v1',
        'function': 'csr_apply', 'operation': 'linear.apply',
        'operands': (('matrix', 'MeshCsrInput', 'linear.csr@1'),
                     ('vector', 'MeshNumericVectorInput', 'vector.number@1')),
        'note': 'The vector has one consecutively labelled entry per column and matches the matrix domain. '
                'Use Z, Q, GF(2), or interval coefficients. The result has one entry per row. A canonical '
                '`linear.csc@1` import using `MeshCscInput` is converted to CSR.',
        'math': 'matrix.md',
    },
    'S22': {
        'pin': 'S22.banded.solve.v1',
        'function': 'tridiagonal_solve', 'operation': 'linear.solve_tridiagonal',
        'operands': (('matrix', 'MeshBandedInput', 'linear.banded@1'),
                     ('rhs', 'MeshNumericVectorInput', 'vector.number@1')),
        'note': 'For solve use lower and upper bandwidths at most one, with matching Q or interval values and '
                'consecutive right-hand-side labels. The tridiagonal elimination requires nonzero certified pivots. '
                'For a banded matrix-vector product use `linear.apply` instead.',
        'math': 'matrix.md',
    },
    'S23': {
        'pin': 'S23.boolean.expectation.v1',
        'function': 'boolean_polynomial_expectation', 'operation': 'distribution.expectation',
        'operands': (('polynomial', 'MeshSymbolicInput', 'polynomial.boolean_sparse@1'),),
        'probabilities': True,
        'note': 'This request accepts Z or Q coefficients and returns a Q scalar. Supply one Bernoulli probability '
                'per axis via the numerator and denominator arrays, with positive denominators and numerators at most '
                'their denominators. The mean uses independence. `convert.walsh` changes the coefficient basis.',
        'math': 'symbolic.md',
    },
    'S24': {
        'pin': 'S24.walsh.pullback.v1',
        'function': 'walsh_pullback', 'operation': 'function.pullback',
        'operands': (('spectrum', 'MeshSymbolicInput', 'function.walsh@1'),
                     ('map', 'MeshAffineGF2Input', 'bool.affine@1')),
        'note': 'Give the spectrum the same ordered axis IDs as the map output. The map input IDs must be strictly '
                'increasing. The returned spectrum uses the map input IDs and preserves its coefficient domain. '
                'Rectangular and rank-deficient maps can merge or cancel terms. '
                '`convert.polynomial_boolean` expands an admitted spectrum into multilinear monomials.',
        'math': 'symbolic.md',
    },
    'S25': {
        'pin': 'S25.poly.integral.v1',
        'function': 'univariate_integral', 'operation': 'calculus.definite_integral',
        'operands': (('polynomial', 'MeshUnivariateInput', 'polynomial.univariate@1'),
                     ('lower', 'MeshNumberInput', 'scalar.rational@1'),
                     ('upper', 'MeshNumberInput', 'scalar.rational@1')),
        'note': 'Integrate Z or Q coefficients between rational endpoints to obtain an exact rational. '
                'An interval polynomial takes interval scalars under an enclosed policy. Exponents must '
                'leave room for the antiderivative increment, and arithmetic width is subject to the coefficient '
                'cap. `polynomial.evaluate` instead takes one scalar point.',
        'math': 'polynomial.md',
    },
    'S26': {
        'pin': 'S26.cp.integral.v1',
        'function': 'continuous_box_integral', 'operation': 'calculus.box_integral',
        'operands': (('function', 'MeshContinuousCpInput', 'function.continuous_cp@1'),
                     ('lower', 'MeshNumericVectorInput', 'vector.number@1'),
                     ('upper', 'MeshNumericVectorInput', 'vector.number@1')),
        'note': 'Match both endpoint vector labels to the model, in axis order. Exact Q models admit Q, Z or natural '
                'vectors and return a rational. Interval models require interval vectors and an enclosed policy. '
                'Use lower and upper endpoints in order inside any stored bounds. `function.evaluate` uses one '
                'point vector and `calculus.partial` selects the U64 axis ID.',
        'math': 'polynomial.md',
    },
    'S27': {
        'pin': 'S27.solve.v1',
        'function': 'rank_one_response', 'operation': 'system.solve_family',
        'operands': (('family', 'MeshRankOneFamilyInput', 'system.rank1_family@1'),),
        'note': 'The base must admit strictly positive LDL pivots and the response denominator must be '
                'positive for every sign configuration. The output is a compact response. Pass it to '
                '`function.evaluate` with U64_LIST `configuration`, using 0 for −1 and 1 for +1, for a labelled '
                'vector. `system.observe` builds a scalar observation from the response and a vector.',
        'math': 'simulation.md',
    },
    'S28': {
        'pin': 'S28.solve.v1',
        'function': 'solve_updated', 'operation': 'system.solve_updated',
        'operands': (('update', 'MeshWoodburyInput', 'system.woodbury@1'),),
        'note': 'The exact call returns a numeric vector of length dimension. A singular correction returns `MESH_GUARANTEE`. '
                'For an enclosed result, import the same exact input through '
                '`system.woodbury@1/enclosed-input` and set the policy precision to `MESH_PRECISION_ENCLOSED`. '
                '`system.observe` also takes a matching numeric vector and returns its dot product with the solution.',
        'math': 'structured_numeric.md',
    },
    'S29': {
        'pin': 'S29.layered.solve.v1',
        'function': 'layered_response', 'operation': 'system.solve_family',
        'operands': (('family', 'MeshNilpotentFamilyInput', 'system.nilpotent_family@1'),),
        'note': 'The layer check certifies nilpotency through max_depth. The exact result is a vector of sparse '
                'Boolean polynomials. Edge contributions with duplicate indices are added, and repeated variables '
                'on a path are idempotent. Pass U64_LIST `indices` to `function.evaluate`, or lists '
                '`numerators` and `denominators` to `distribution.expectation` for independent Bernoulli variables.',
        'math': 'simulation.md',
    },
    'S30': {
        'pin': 'S30.recurrence.term.v1',
        'function': 'recurrence_term', 'operation': 'sequence.term', 'u64_attribute': 'n',
        'operands': (('recurrence', 'MeshRecurrenceI64Input', 'sequence.linear_recurrence@1'),),
        'note': 'Pass the zero-based index `n` to return the exact integer term. `sequence.prefix_sum` returns the '
                'sum of the terms before `n`, and `sequence.advance` returns a state vector. `MeshRecurrenceInput` '
                'with the same selector permits Q, GF(2) and interval coefficients as well as Z. '
                'For `MeshModularRecurrenceInput` use `sequence.linear_recurrence@1/modular-input`. '
                'Term and prefix return natural residues. Advance returns `vector.u64@1` instead of `vector.number@1`.',
        'math': 'process.md',
    },
    'S31': {
        'pin': 'S31.dfa.total_length.v1',
        'function': 'automaton_total', 'operation': 'automata.total_length', 'u64_attribute': 'length',
        'operands': (('automaton', 'MeshDeterministicAutomatonInput', 'automata.weighted@1'),),
        'note': 'The deterministic form returns an exact natural count of accepted words of the specified length. '
                'Length zero checks whether the start state accepts. `automata.weighted@1/numeric-input` with '
                '`MeshWeightedAutomatonInput` supports other semirings. In that general form, natural totals count runs.',
        'math': 'process.md',
    },
    'S32': {
        'pin': 'S32.robdd.count.v1',
        'function': 'bdd_count', 'operation': 'constraints.count',
        'operands': (('diagram', 'MeshBddInput', 'bool.robdd@1'),),
        'note': 'The exact natural output counts satisfying assignments to all axes, including unused levels. '
                '`constraints.witness` returns the first satisfying assignment in the decision order. '
                '`function.condition` fixes one axis by its ID and Boolean value.',
        'math': 'structured_discrete.md',
    },
    'S33': {
        'pin': 'S33.factor_graph.sum.v1',
        'function': 'factor_graph_sum', 'operation': 'function.sum',
        'operands': (('graph', 'MeshFactorGraphInput', 'factor.graph@1'),),
        'note': 'For a scalar total supply an elimination order covering all axis positions. The scalar follows the '
                'graph domain. When order stops early, use `function.marginal` to return the retained axes as a '
                'factor graph. Import checks each induced table size against the context cap.',
        'math': 'structured_discrete.md',
    },
    'S34': {
        'pin': 'S34.tropical.extrema.v1',
        'function': 'tropical_minimum', 'operation': 'function.extrema',
        'string_attribute': ('mode', 'min_with_witness'),
        'operands': (('function', 'MeshCpInput', 'function.cp_tropical@1'),),
        'note': 'Use the min-plus domain and set `positive_infinity` on individually infeasible coefficients. '
                'The result tuple contains the minimum, the zero-based winning term and its minimizing coordinate '
                'vector. Ties pick the earliest term and local coordinates. A witness request fails when every '
                'term is infeasible. Mode `min` returns the minimum alone, including positive infinity.',
        'math': 'separated.md',
    },
    'S35': {
        'pin': 'S35.numeric_dag.path_total.v1',
        'function': 'dag_path_total', 'operation': 'graph.path_total',
        'operands': (('graph', 'MeshNumericDagInput', 'graph.dag@1/numeric-input'),),
        'note': 'The exact scalar follows the edge semiring. A source that is also a sink contributes a length-zero '
                'path. Natural weights count paths with multiplicity. For min-plus inputs, `graph.shortest_path` '
                'returns a cost and witness path, with an error when no path reaches a sink. For general cyclic '
                'graphs use S36 reachability on `graph.csr@1`. The separate `MeshDagInput` encoding reports BOOL metadata even with signed edge weights. See the [integer DAG rules](../mathematics/process.md#directed-acyclic-paths-s35).',
        'math': 'dag.md',
    },
    'S36': {
        'pin': 'S36.csr.reachability.v1',
        'function': 'graph_reachability', 'operation': 'graph.reachability', 'u64_attribute': 'source',
        'operands': (('graph', 'MeshGraphCsrInput', 'graph.csr@1'),),
        'note': 'Supply an in-range source vertex. Cycles are allowed and the source itself is reachable. '
                'Export `array/row-major-u64` to read the resulting bitset, with bit i in word j naming vertex 64j + i. '
                '`graph.witness_path` uses source and target to produce a shortest path, and returns '
                '`MESH_INVALID` when the target is unreachable.',
        'math': 'structured_discrete.md',
    },
    'S37': {
        'pin': 'S37.markov.evolve.v1',
        'function': 'markov_evolve', 'operation': 'distribution.evolve', 'u64_attribute': 'steps',
        'operands': (('chain', 'MeshMarkovRationalInput', 'distribution.markov@1'),),
        'note': 'Returns a Q row vector in state order. Zero steps returns the initial distribution. The '
                '`distribution.markov@1/enclosed-input` selector verifies the same exact descriptor before '
                'converting it to intervals for enclosed calls. `distribution.expectation` accepts rewards, '
                'and `distribution.condition` normalizes on chosen states with positive mass.',
        'math': 'process.md',
    },
    'S38': {
        'pin': 'S38.pgf.cdf_prefix.v1',
        'function': 'bernoulli_cdf', 'operation': 'distribution.cdf_prefix', 'u64_attribute': 'k',
        'operands': (('distribution', 'MeshBernoulliPgfInput', 'distribution.bernoulli_pgf@1'),),
        'note': 'The rational result is the probability of at most k successes. `distribution.prefix_pmf` '
                'returns coefficients 0 through k in that order. Only the PMF must reserve all k + 1 outputs. The CDF subtracts certain successes from the cutoff and can return zero or one without polynomial scratch. Allow for coefficient '
                'width. Use `distribution.bernoulli_pgf@1/interval-input` with `MeshBernoulliIntervalPgfInput` '
                'for valid interval probabilities and an enclosed policy.',
        'math': 'process.md',
    },
    'S39': {
        'pin': 'S39.stats.moments12.v1',
        'function': 'weighted_population_moments', 'operation': 'distribution.moments12',
        'operands': (('summary', 'MeshStatsInput', 'stats.weighted_summary@1'),),
        'note': 'The tuple contains the exact rational mean vector and the row-major population covariance '
                'as a vector. Import accumulates checked integer sufficient statistics. Empty mass cannot be '
                'decoded. `stats.merge` combines matching feature orders. The selector '
                '`stats.weighted_summary@1/numeric-input` with `MeshNumericStatsInput` accepts rational '
                'or interval rows and weights.',
        'math': 'process.md',
    },
    'S40': {
        'pin': 'S40.interpolate.v1',
        'function': 'newton_interpolate', 'operation': 'polynomial.interpolate',
        'operands': (('nodes', 'MeshNumericVectorInput', 'vector.number@1'),
                     ('values', 'MeshNumericVectorInput', 'vector.number@1')),
        'related_inputs': (('MeshNewtonPolynomialInput', 'polynomial.newton@1'),),
        'note': 'Use vectors of equal nonzero length and matching labels. Use a common domain of Q or interval '
                'and distinct nodes, with certified separation in interval mode. Evaluate the resulting Newton '
                'code with S40 `polynomial.evaluate` and a scalar in the same domain. The '
                '`polynomial.to_monomial` conversion returns the S25 univariate representation.',
        'math': 'structured_numeric.md',
    },
    'S41': {
        'pin': 'S41.convolve.v1',
        'function': 'modular_convolution', 'operation': 'signal.convolve',
        'operands': (('left', 'MeshModularSignalInput', 'signal.modular@1'),
                     ('right', 'MeshModularSignalInput', 'signal.modular@1')),
        'note': 'Returns the exact linear convolution in the same finite field. For nonempty operands of '
                'lengths n and m, the result has n + m − 1 residues exportable as `array/u32`. '
                '`spectral.ntt` takes a nonempty power-of-two length at most 2^23 and optional Boolean '
                '`inverse`. The convolution transform size must fit that limit.',
        'math': 'structured_numeric.md',
    },
    'S42': {
        'pin': 'S42.piecewise.integral.q.v1',
        'function': 'piecewise_integral', 'operation': 'calculus.definite_integral',
        'operands': (('field', 'MeshPiecewisePolynomialInput', 'field.piecewise_polynomial@1'),
                     ('lower', 'MeshNumberInput', 'scalar.rational@1'),
                     ('upper', 'MeshNumberInput', 'scalar.rational@1')),
        'note': 'The exact call splits the requested integral over the intersected cells. Endpoints must be '
                'within the declared domain. Evaluation includes the last endpoint and chooses the right cell '
                'at an interior break. Interval calls need interval fields and singleton interval query '
                'bounds under an enclosed policy. The result of `calculus.partial` supports further differentiation. '
                'Evaluating a derivative at a breakpoint requires matching one-sided limits through the requested order. '
                'For cells `x^3` and `x^3 + x^4` on opposite sides of zero, the third derivative at zero is `6` '
                'and the fourth derivative query returns `MESH_GUARANTEE`.',
        'math': 'structured_fields.md',
    },
    'S43': {
        'pin': 'S43.box.affine.v1',
        'function': 'affine_box_hull', 'operation': 'bounds.affine',
        'operands': (('map', 'MeshAffineBoundsInput', 'bounds.affine_map@1'),
                     ('box', 'MeshBoxInput', 'bounds.box@1')),
        'note': 'Match box length to map columns. Q gives the coordinate hull and interval arithmetic encloses it. Read independent '
                'bounds on each output coordinate. Read its endpoints with U64 '
                '`axis` and BOOL `upper` in `bounds.endpoint`. An empty box has no endpoints. '
                'S44 uses this hull construction for three-dimensional geometry.',
        'math': 'bounds.md',
    },
    'S44': {
        'pin': 'S44.affine3.aabb.v1',
        'function': 'affine3_aabb', 'operation': 'geometry.aabb_transform',
        'operands': (('transform', 'MeshAffine3Input', 'geometry.affine3@1'),
                     ('box', 'MeshBoxInput', 'bounds.box@1')),
        'note': 'Use a length-three box in the same domain. The answer is the coordinate hull in Q, '
                'or an outward enclosure in interval arithmetic. Read the endpoints through S43. '
                '`geometry.instance_bounds` returns one box spanning all transformed groups, including the gaps between them.',
        'math': 'structured_fields.md',
    },
    'S45': {
        'pin': 'S45.expression.forward.v1',
        'function': 'directional_derivative', 'operation': 'calculus.directional_derivative',
        'operands': (('expression', 'MeshExpressionInput', 'expression.dag@1'),
                     ('point', 'MeshNumericVectorInput', 'vector.number@1'),
                     ('direction', 'MeshNumericVectorInput', 'vector.number@1')),
        'note': 'The point and direction must match the input labels in slot order. This call returns a tuple '
                'containing the scalar value followed by its directional derivative. Use `expression.evaluate` '
                'for the value alone and S46 for gradients. Division or negative powers require a denominator or '
                'base away from zero.',
        'math': 'expression.md',
    },
    'S46': {
        'pin': 'S46.expression.gradient.v1',
        'function': 'gradient', 'operation': 'calculus.gradient',
        'operands': (('expression', 'MeshExpressionInput', 'expression.dag@1'),
                     ('point', 'MeshNumericVectorInput', 'vector.number@1')),
        'note': 'The point must match the input labels in slot order. The resulting vector carries those labels '
                'and sums contributions from every use of a slot. Division or negative powers require a denominator '
                'or base away from zero. `calculus.vjp` takes a scalar Q or interval cotangent as its third operand '
                'and returns the scaled gradient. S45 accepts a direction vector for forward differentiation.',
        'math': 'expression.md',
    },
    'S47': {
        'pin': 'S47.grid.cp.v1',
        'function': 'grid_apply_cp', 'operation': 'linear.apply',
        'operands': (('stencil', 'MeshGridKernelInput', 'linear.grid_stencil@1'),
                     ('function', 'MeshCpInput', 'function.cp@1')),
        'note': 'Match axis IDs and lengths. Use matching domains or a Q stencil with Z or natural factors. Stencil spacing must be positive. For '
                'an offset s at output coordinate j, the source is j + s. Zero boundary omits out-of-range '
                'sources and periodic boundary wraps. The result remains a CP sum. TT inputs have their own '
                'apply route and `linear.to_kronecker` builds a budgeted local operator representation.',
        'math': 'grid.md',
    },
    'S48': {
        'pin': 'S48.filter.cp.v1',
        'function': 'separable_filter', 'operation': 'signal.filter',
        'operands': (('kernel', 'MeshGridKernelInput', 'signal.separable_kernel@1'),
                     ('function', 'MeshCpInput', 'function.cp@1')),
        'related_inputs': (('MeshSeparableFieldInput', 'field.separable_discrete@1'),),
        'note': 'Use a two- or three-axis signal and match axis IDs and lengths. A Q kernel also accepts Z or natural CP factors. Filtering uses '
                'source j − s for offset s, with the chosen zero or periodic boundary. The filter ignores '
                'spacing. The output wraps a compact CP function. `convert.cp` retains the underlying CP '
                'without copying its coefficients.',
        'math': 'grid.md',
    },
    'S49': {
        'pin': 'S49.field.from_cp.v1',
        'function': 'wrap_cp_field', 'operation': 'convert.field', 'u64_attribute': 'component',
        'operands': (('function', 'MeshCpInput', 'function.cp@1'),),
        'related_inputs': (('MeshStructuredFieldInput', 'field.cp_or_tt@1'),
                           ('MeshStructuredVectorFieldInput', 'field.cp_or_tt@1/vector-input')),
        'note': 'The returned wrapper retains one component by label. `convert.function` exposes the underlying '
                'CP or TT handle. Supply that label to wrapped field queries. `field.project` sums over selected '
                'axes and returns a compact function. Sample and tile requests charge output count and width '
                'before emitting numeric vectors.',
        'math': 'structured_fields.md',
    },
    'S50': {
        'pin': 'S50.ridge.v1',
        'function': 'ridge_solve', 'operation': 'optimization.ridge_solve',
        'operands': (('design', 'MeshRidgeDesignInput', 'linear.design_low_rank@1'),),
        'note': 'The result has columns weights in the original feature order. Interval pivot enclosures must '
                'exclude zero. `optimization.loss` accepts the same design and a same-domain weight vector of '
                'that length with consecutive labels starting at zero.',
        'math': 'structured_numeric.md',
    },
}


def schema_header(header):
    return f'mesh/{header}' if header.endswith('.h') else f'mesh/formats/{header}.h'


def sample_call(ident, case, capture_reference=False):
    operands = case['operands']
    headers = dict.fromkeys(schema_header(INPUT_SCHEMAS[schema][0]) for _, schema, _ in operands)
    if any(header.startswith('mesh/families/') for header in headers):
        headers.setdefault('mesh/mesh.h', None)
    code = [f'#include <{header}>' for header in headers]
    parameters = [f'const {schema} *{arg}' for arg, schema, _ in operands]
    probabilities = case.get('probabilities', False)
    attribute = case.get('u64_attribute')
    list_attribute = case.get('u64_list_attribute')
    string_attribute = case.get('string_attribute')
    if probabilities:
        parameters.extend(['const uint64_t *numerators', 'const uint64_t *denominators'])
    if attribute:
        parameters.append(f'uint64_t {attribute}')
    if list_attribute:
        parameters.extend([f'const uint64_t *{list_attribute}', f'size_t {list_attribute}_count'])
    parameters.extend(['const MeshPolicy *policy', 'MeshValue **result'])
    declaration = f'MeshApiStatus example_{case["function"]}('
    code.extend(['', declaration + 'MeshContext *ctx,'])
    code.extend(' ' * len(declaration) + parameter + ',' for parameter in parameters[:-1])
    code.extend([' ' * len(declaration) + parameters[-1] + ')', '{'])
    for index, (arg, _, format_id) in enumerate(operands):
        code.append(f'    MeshValue *{arg}_value = NULL;')
        if index:
            code.extend(['    if (status == MESH_OK)',
                         f'        status = mesh_value_import(ctx, "{format_id}",',
                         f'                                   {arg}, sizeof *{arg}, &{arg}_value);'])
        else:
            code.extend([f'    MeshApiStatus status = mesh_value_import(ctx, "{format_id}",',
                         f'                                             {arg}, sizeof *{arg}, &{arg}_value);'])
    code.append('    if (status == MESH_OK) {')
    policy_argument = 'policy'
    if case.get('enclosed_default'):
        code.extend([
            '        MeshPolicy enclosed = mesh_policy_default();',
            '        enclosed.precision = MESH_PRECISION_ENCLOSED;',
        ])
        policy_argument = 'policy ? policy : &enclosed'
    if probabilities:
        code.extend([
            '        const MeshAttr probabilities[] = {',
            '            {.key = "numerators", .kind = MESH_ATTR_U64_LIST,',
            '             .as.u64_list = {numerators, polynomial->axis_count}},',
            '            {.key = "denominators", .kind = MESH_ATTR_U64_LIST,',
            '             .as.u64_list = {denominators, polynomial->axis_count}},',
            '        };',
            f'        const MeshRequest request = {{"{case["operation"]}", probabilities, 2}};',
        ])
    elif attribute:
        code.extend([
            f'        const MeshAttr query = {{.key = "{attribute}", .kind = MESH_ATTR_U64, .as.u64 = {attribute}}};',
            f'        const MeshRequest request = {{"{case["operation"]}", &query, 1}};',
        ])
    elif list_attribute:
        code.extend([
            f'        const MeshAttr query = {{.key = "{list_attribute}", .kind = MESH_ATTR_U64_LIST,',
            f'                                .as.u64_list = {{{list_attribute}, {list_attribute}_count}}}};',
            f'        const MeshRequest request = {{"{case["operation"]}", &query, 1}};',
        ])
    elif string_attribute:
        key, value = string_attribute
        code.extend([
            f'        const MeshAttr query = {{.key = "{key}", .kind = MESH_ATTR_STRING, .as.string = "{value}"}};',
            f'        const MeshRequest request = {{"{case["operation"]}", &query, 1}};',
        ])
    else:
        code.append(f'        const MeshRequest request = {{.operation_id = "{case["operation"]}"}};')
    arguments = ', '.join(arg + '_value' for arg, _, _ in operands)
    call = (f'MESH_REGISTRY_REFERENCE_CALL(ctx, "{ident}", "{case["pin"]}",' if capture_reference
            else f'mesh_call_specialist(ctx, "{ident}",')
    code.extend([f'        const MeshValue *inputs[] = {{{arguments}}};',
                 f'        status = {call} &request, inputs,',
                 f'                                      sizeof inputs / sizeof inputs[0], {policy_argument}, result);', '    }'])
    code.extend(f'    mesh_value_release({arg}_value);' for arg, _, _ in reversed(operands))
    code.extend(['    return status;', '}'])
    return code


def reference_sections(ident, case):
    title = f'Typed inputs for {ident}'
    example_title = f'C example for {ident}'
    md = [f'### {title}', '']
    schemas = [(schema, format_id) for _, schema, format_id in case['operands']]
    schemas.extend(case.get('related_inputs', ()))
    for schema, format_id in dict.fromkeys(schemas):
        header, fields, layout = INPUT_SCHEMAS[schema]
        header_path = schema_header(header)
        md.extend([f'- `{format_id}` imports `{schema}` from `{header_path}`. '
                   f'Field order is `{fields}`. {layout}'])
    ownership = ('Pass an existing context and valid input descriptors. The caller owns the returned value on success '
                 'and releases it with `mesh_value_release`. ')
    if case.get('enclosed_default'):
        ownership += 'Pass `NULL` for the enclosed policy used by this example.'
    else:
        ownership += ('Pass `NULL` for the default exact policy. '
                      'For supported interval calls, set the policy precision to `MESH_PRECISION_ENCLOSED`.')
    code = sample_call(ident, case)
    math = f'mathematics/{case["math"]}'
    md.extend(['', case['note'], '', f'[Mathematical identity and bounds]({math})', '',
               f'### {example_title}', '', ownership, '', '```c', *code, '```', ''])
    return md


def verify_typed_inputs():
    tokens = re.compile(r'\w+|[^\s]')
    for name, (header, fields, _) in INPUT_SCHEMAS.items():
        header_path = schema_header(header)
        source = (ROOT / 'include' / header_path).read_text(encoding='utf-8')
        source = re.sub(r'/\*.*?\*/|//[^\n]*', '', source, flags=re.S)
        alias = re.search(rf'\btypedef\s+(\w+)\s+{name};', source)
        layout_type = alias[1] if alias else name
        declaration = re.search(rf'typedef struct\s*\{{([^{{}}]*)\}}\s*{layout_type};', source)
        if declaration is None or tokens.findall(declaration[1]) != tokens.findall(f'{fields};'):
            raise ValueError(f'{name} typed layout does not match {header_path}')


def c_string(value):
    # Byte escapes keep catalogue text independent of the compiler's charset.
    return '"' + ''.join(chr(b) if 32 <= b <= 126 and b not in (34, 92)
                         else f'\\{b:03o}' for b in value.encode('utf-8')) + '"'


def contract_header(contracts):
    rows = ((c_string(f'{specialist} {operation}'), text) for (specialist, operation), text in sorted(contracts.items()))
    overrides = ((c_string(implementation), text) for implementation, text in sorted(ROUTE_CONTRACTS.items()))
    output = ['/* Generated by tools/mesh_registry_docs.py --contracts-only. */']
    for name, records in [('registry_contracts', rows), ('registry_route_contracts', overrides)]:
        output.append(f'static const RegistryContract {name}[] = {{')
        output.extend(f'    {{ {key}, {c_string(value)} }},' for key, value in records)
        output.extend(['};', ''])
    return '\n'.join(output)


def example_attributes(example):
    if example.get('probabilities'):
        return {('numerators', 'U64_LIST'), ('denominators', 'U64_LIST')}
    attributes = {(example[field], kind) for field, kind in
                  [('u64_attribute', 'U64'), ('u64_list_attribute', 'U64_LIST')] if field in example}
    if 'string_attribute' in example:
        attributes.add((example['string_attribute'][0], 'STRING'))
    return attributes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dump', nargs='?', help='path to compiled mesh_registry_dump executable')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--contracts-only', action='store_true')
    mode.add_argument('--examples-c', type=Path, metavar='FILE')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    if args.examples_c is not None:
        verify_typed_inputs()
        fallback = ('#ifndef MESH_REGISTRY_REFERENCE_CALL\n'
                    '#define MESH_REGISTRY_REFERENCE_CALL(ctx, specialist, pin, ...) \\\n'
                    '    mesh_call_specialist(ctx, specialist, __VA_ARGS__)\n'
                    '#endif\n\n')
        code = fallback + '\n\n'.join('\n'.join(sample_call(ident, case, capture_reference=True))
                                        for ident, case in REFERENCE_CASES.items())
        return write_outputs({args.examples_c.resolve(): code + '\n'}, args.check)
    entries = catalogue_entries()
    contracts = dict(BRIDGE_CONTRACTS)
    contracts.update({(e['id'], op['request']): op['contract'] for e in entries for op in e['operations']})
    outputs = generated_files(entries, REFERENCE_CASES)
    outputs[CONTRACT_HEADER] = contract_header(contracts)
    if args.contracts_only:
        return write_outputs(outputs, args.check)
    if not args.dump:
        parser.error('the compiled registry dump is required for documentation generation')
    verify_typed_inputs()
    defaults = subprocess.check_output([args.dump, '--defaults'], encoding='utf-8')
    config = (ROOT / 'docs/reference/types/configuration.md').read_text(encoding='utf-8')
    budget = config.split('## MeshBudget', 1)[1].split('## MeshPolicy', 1)[0]
    documented = re.findall(r'^\| `(\w+)` \| ([\d,]+) \|', budget, re.M)
    if sorted((name, value.replace(',', '')) for name, value in documented) != sorted(
            tuple(line.split()) for line in defaults.splitlines()):
        raise ValueError('MeshBudget defaults differ from docs/reference/types/configuration.md')
    raw = subprocess.check_output([args.dump], encoding='utf-8')
    registry = {}
    current = None
    for line in raw.rstrip('\n').split('\n'):
        if line.startswith('@@ '):
            current = line[3:]
            if current in registry:
                raise ValueError(f'duplicate registry ID {current}')
            registry[current] = []
        elif current is None:
            raise ValueError('registry output has data before the first ID')
        else:
            registry[current].append(line)
    expected = {e['id'] for e in entries}
    groups = expected | {'core'}
    if list(registry) != [entry['id'] for entry in entries] + ['core']:
        raise ValueError(f'catalogue/registry mismatch: missing {sorted(groups - set(registry))}; extra {sorted(set(registry) - groups)}')
    schemas = registry_schemas(line.split()[1] for routes in registry.values() for line in routes)
    references = set(REFERENCE_CASES)
    if references != expected:
        raise ValueError(f'specialist reference mismatch: missing {sorted(expected - references)}; '
                         f'extra {sorted(references - expected)}')
    for ident, routes in registry.items():
        operations = set()
        for line in routes:
            specialist, implementation, operation, *_ = line.split()
            if specialist != ident:
                raise ValueError(f'{implementation} is in the wrong registry group {ident}')
            operations.add(operation)
            expected_contract = ROUTE_CONTRACTS.get(implementation) or contracts.get((ident, operation))
            signature, _, encoded = line.partition(' contract=')
            if not expected_contract or ' status=' not in signature or not encoded or json.loads(encoded) != expected_contract:
                raise ValueError(f'{implementation} has a missing or stale compiled status or contract')
        if ident == 'core':
            continue
        entry = next(entry for entry in entries if entry['id'] == ident)
        required = {op['request'] for op in entry['operations']}
        if required - operations:
            raise ValueError(f'{ident} is missing registered requests {sorted(required - operations)}')
        example = REFERENCE_CASES[ident]
        operands = ','.join(format_id.split('/', 1)[0] for _, _, format_id in example['operands'])
        attrs = example_attributes(example)
        if not any(parts[2:4] == [example['operation'], operands] and schemas[parts[1]].accepts_keys(attrs)
                   for parts in (route.split() for route in routes)):
            raise ValueError(f'{ident} reference example has no registered signature accepting those attributes')
    from mesh_manual import registry_pages
    pages = registry_pages(entries, registry, schemas, REFERENCE_CASES, reference_sections)
    outputs.update({ROOT / 'docs' / path: value for path, value in pages.items()})
    return write_outputs(outputs, args.check)


def write_outputs(outputs, check):
    differs = False
    for path, data in outputs.items():
        try:
            label = path.relative_to(ROOT)
        except ValueError:
            label = path
        if path.exists() and path.read_text(encoding='utf-8') == data:
            continue
        if check:
            print(f'out of date: {label}', file=sys.stderr)
            differs = True
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(data, encoding='utf-8')
            print(f'wrote {label}')
    return int(differs)


if __name__ == '__main__':
    sys.exit(main())
