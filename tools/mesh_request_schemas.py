"""Checked request attributes for compiled built-in implementation IDs.

The registry generator requires exact coverage of the compiled dump. Schemas
group implementations only when their request validators accept the same keys.
The format headers, catalogue and route contracts describe operand guards.
"""

from collections import Counter
from typing import NamedTuple


class Schema(NamedTuple):
    required: tuple = ()
    optional: tuple = ()
    constraint: str = ''
    empty_alternative: bool = False

    def describe(self):
        def fields(items):
            return ', '.join(f'`{name}` ({kind})' for name, kind in items)

        parts = []
        if self.required:
            parts.append(('Supply together ' if self.empty_alternative else 'Required ') + fields(self.required) + '.')
        if self.optional:
            parts.append(f'Optional {fields(self.optional)}.')
        if self.empty_alternative:
            parts.append('An empty attribute list is also accepted.')
        if self.constraint:
            parts.append(self.constraint)
        return ' '.join(parts) or 'No attributes.'

    def accepts_keys(self, attributes):
        if not attributes and self.empty_alternative:
            return True
        return set(self.required) <= attributes <= set((*self.required, *self.optional))


def component(schema):
    return schema._replace(required=(('component', 'U64'), *schema.required),
                           constraint='Select an existing component label. ' + schema.constraint)


AXIS_SELECTION = Schema((('axes', 'U64_LIST'), ('indices', 'U64_LIST')), constraint=(
    'Use equally long lists. Each axis ID must be present and distinct, and each coordinate is zero-based and below its arity. Both lists can be empty.'))
PROJECT = Schema((('axes', 'U64_LIST'),), constraint='List distinct axis IDs to sum out. An empty list keeps all axes.')
TILE = Schema((('starts', 'U64_LIST'), ('sizes', 'U64_LIST')), constraint=(
    'Supply a zero-based start and extent per axis in order, within its arity. Extents can be zero.'))
PROJECTED_TILE = TILE._replace(required=(*PROJECT.required, *TILE.required), constraint=(
    'Supply distinct `axes` to sum out, then one zero-based start and extent per remaining axis in its original order.'))
SAMPLE = Schema((('count', 'U64'), ('points', 'U64_LIST')), constraint=(
    'Supply `count` points flattened in point-major order, one zero-based coordinate per axis at each point.'))
COMPONENT = Schema((('component', 'U64'),), constraint='Select an existing component label. The route returns a retained reference to the selected function.')


def dense_policy(schema):
    return schema._replace(constraint=schema.constraint + ' This TT route requires `allow_dense = true` and `compact_only = false`.')


SCHEMAS = {
    'none': Schema(),
    'factor marginal': Schema(constraint='No attributes. The elimination order supplied at import determines the scope. The one-factor result keeps unlisted axes in their original order.'),
    'bit assignment': Schema((('input', 'U64_LIST'),), constraint='Supply one 0 or 1 per input axis in declared order.'),
    'bit target': Schema((('target', 'U64_LIST'),), constraint='Supply one 0 or 1 per output axis in declared order.'),
    'bit width': Schema((('bits', 'U64'),), constraint='Width of the modular arithmetic, including zero.'),
    'legacy nonlinear width': Schema((('bits', 'U64'),), constraint='Explicit comparison width. Use at least four bits.'),
    'legacy control width': Schema((('bits', 'U64'),), constraint='Explicit width of the shared-control XOR map. Use at least four bits. The width and packed storage must fit the native size and context budgets.'),
    'horizon': Schema((('horizon', 'U64'),), constraint='Finite query horizon. Zero yields no counted events.'),
    'exponent': Schema((('exponent', 'U64'),), constraint='Shift each dyadic exponent by this amount, subject to checked U64 addition.'),
    'retained axes': Schema((('retain', 'U64_LIST'),), constraint='Use distinct existing axis IDs in the requested output order. An empty list projects onto zero axes.'),
    'set point': Schema((('point', 'U64_LIST'),), constraint='One zero-based coordinate per product axis in order, each below its arity.'),
    'set images': Schema((('images', 'U64_LIST'),), constraint='One image per stored set element, in factor order and stored element order. Each image must be below the arity of its axis.'),
    'power': Schema((('power', 'U64'),), constraint='The relation must be square with matching row and column labels. Zero requests its semiring identity.'),
    'relation endpoint': Schema((('row', 'U64'), ('col', 'U64')), constraint='Use zero-based row and column positions for one entry. Without attributes the call returns a retained relation.', empty_alternative=True),
    'finite coordinates': Schema((('indices', 'U64_LIST'),), constraint='One zero-based coordinate per axis in declared order, each below its arity.'),
    'Boolean coordinates': Schema((('indices', 'U64_LIST'),), constraint='One 0 or 1 per Boolean axis in declared order.'),
    'axis selection': AXIS_SELECTION,
    'group counts': Schema((('counts', 'U64_LIST'),), constraint='One multiplicity per stored factor entry. Use group order, with one multiplicity per local coordinate, summing to the group repeat count.'),
    'labelled axis': Schema((('axis', 'U64'),), constraint='Select an existing axis ID.'),
    'Bernoulli probabilities': Schema((('numerators', 'U64_LIST'), ('denominators', 'U64_LIST')), constraint='One probability per input axis in order. Each denominator is positive and each numerator is at most its denominator. The probabilities are independent.'),
    'rational box': Schema(tuple((key, 'U64_LIST') for key in ('lower_numerators', 'lower_denominators', 'upper_numerators', 'upper_denominators')), constraint='One signed rational endpoint per axis in both bounds. Numerators use zigzag encoding (0, 1, 2, 3 represent 0, −1, 1, −2). Denominators are positive and each lower bound is at most its upper bound. Boolean-polynomial coefficients use Z or Q.'),
    'spectral noise': Schema((('numerator', 'I64'), ('denominator', 'U64')), constraint='Supply a noise multiplier between −1 and 1, with positive denominator. A Z spectrum requires denominator 1.'),
    'rank-one configuration': Schema((('configuration', 'U64_LIST'),), constraint='One bit per rank-one parameter in input order.'),
    'rank-one sensitivity axis': Schema((('axis', 'U64'),), constraint='Select a zero-based parameter position in a first-order response family.'),
    'rank-one extremum': Schema((('mode', 'STRING'),), constraint='Linear observations support `min`, `max`, `both`, `min_with_witness`, and `max_with_witness`. A quadratic energy supports `max` and `max_with_witness` and requires a positive semidefinite form.'),
    'recurrence index': Schema((('n', 'U64'),), constraint='Use the zero-based term index, transition count, or number of terms in the prefix. The prefix excludes the term at `n`. Growing coefficient bounds require `n < SIZE_MAX`. GF(2), interval and modular routes accept the full U64 index range subject to work and storage limits.'),
    'word': Schema((('word', 'U64_LIST'),), constraint='A word in input order, with each symbol below the alphabet size. An empty word is valid.'),
    'word length': Schema((('length', 'U64'),), constraint='Exact length of the words to aggregate. Zero uses the empty word.'),
    'repeated word': Schema((('word', 'U64_LIST'), ('repeat', 'U64')), constraint='Each word symbol must be below the alphabet size. Repeat the complete word this many times. Zero repeats use the empty word.'),
    'BDD restriction': Schema((('axis', 'U64'), ('value', 'BOOL')), constraint='Select an existing Boolean axis ID and the value to which it is fixed.'),
    'factor coordinates': Schema((('input', 'U64_LIST'),), constraint='One zero-based coordinate per factor-graph axis in order, below the axis arity.'),
    'tropical minimum': Schema((('mode', 'STRING'),), constraint='Use `min` or `min_with_witness`.'),
    'graph source': Schema((('source', 'U64'),), constraint='Use a zero-based vertex index below the vertex count.'),
    'graph endpoints': Schema((('source', 'U64'), ('target', 'U64')), constraint='Use zero-based vertex indices below the vertex count.'),
    'Markov steps': Schema((('steps', 'U64'),), constraint='Number of transition steps. Zero uses the initial distribution.'),
    'Markov rewards': Schema((('steps', 'U64'), ('numerators', 'U64_LIST'), ('denominators', 'U64_LIST')), (('negative', 'U64_LIST'),), 'Supply one reward magnitude fraction per state with positive denominator. Optional signs are one 0 or 1 per state, with 1 meaning negative. Zero steps use the initial distribution.'),
    'Markov conditioning': Schema((('indices', 'U64_LIST'),), (('steps', 'U64'),), 'Use distinct state indices below the state count. The selected event must have proved positive probability. Omitting `steps` uses the initial distribution.'),
    'PGF cutoff': Schema((('k', 'U64'),), constraint='Inclusive count cutoff. `k + 1` must fit size_t. Prefix PMF returns entries 0 through `k`. CDF returns cumulative mass through `k`.'),
    'transform direction': Schema(optional=(('inverse', 'BOOL'),), constraint='Omitting `inverse` or passing false selects the forward transform. True selects the inverse. Signal length must be a power of two up to 2^23.'),
    'box endpoint': Schema((('axis', 'U64'), ('upper', 'BOOL')), constraint='Use a zero-based coordinate position. False selects the lower endpoint and true the upper endpoint.'),
    'component label': Schema((('component', 'U64'),), constraint='Label the single component in the new wrapper. The wrapper retains the input function.'),
    'component selection': COMPONENT,
    'field projection': PROJECT,
    'component projection': component(PROJECT),
    'component slice': component(AXIS_SELECTION),
    'field tile': TILE,
    'TT tile': dense_policy(TILE),
    'component tile': component(TILE),
    'field projected tile': PROJECTED_TILE,
    'TT projected tile': dense_policy(PROJECTED_TILE),
    'component projected tile': component(PROJECTED_TILE),
    'field sample': SAMPLE,
    'TT sample': dense_policy(SAMPLE),
    'component sample': component(SAMPLE),
    'numeric vector entry': Schema((('index', 'U64'),), constraint='Use a zero-based stored position below the length of the vector.'),
}


# Implementation IDs are explicit, including the routes that require an empty list.
ATTRIBUTE_ROUTES = {
    'factor marginal': ('S33.factor_graph.marginal.v1',),
    'bit assignment': (
        'S09.unary.evaluate.v1',
        'S10.affine.evaluate.v1',
        'S12.control.evaluate.v1',
        'S32.robdd.evaluate.v1',
    ),
    'bit target': (
        'S09.unary.preimage_count.v1',
        'S10.affine.preimage_count.v1',
    ),
    'bit width': (
        'S01.affine.compare.v1',
        'B01.affine.modular.v1',
    ),
    'legacy nonlinear width': (
        'S04.xor.compare.v1',
    ),
    'legacy control width': (
        'B02.legacy.control.v1',
    ),
    'horizon': (
        'S06.event_count.v1',
    ),
    'exponent': (
        'S08.scale_pow2.sparse.v1',
        'S08.scale_pow2.legacy.v1',
    ),
    'retained axes': (
        'S11.constraints.project.v1',
    ),
    'set point': (
        'S13.product.contains.v1',
    ),
    'set images': (
        'S13.product.map.v1',
    ),
    'power': (
        'S14.relation.power.v1',
    ),
    'relation endpoint': (
        'S14.relation.endpoint.v1',
    ),
    'finite coordinates': (
        'S15.cp.evaluate.v1',
        'S18.tt.evaluate.v1',
        'S34.tropical.evaluate.v1',
        'S48.field.eval.v1',
    ),
    'Boolean coordinates': (
        'S23.boolean.evaluate.v1',
        'S24.walsh.evaluate.v1',
        'S29.layered.evaluate.v1',
    ),
    'axis selection': (
        'S15.cp.condition.v1',
        'S15.cp.sum_conditioned.v1',
        'S18.tt.condition.v1',
        'S18.tt.sum_conditioned.v1',
        'S34.tropical.condition.v1',
        'S49.field.cp.slice.v1',
        'S49.field.tt.slice.v1',
    ),
    'group counts': (
        'S16.grouped.evaluate_counts.v1',
    ),
    'labelled axis': (
        'S23.boolean.partial.v1',
        'S26.cp.derivative.v1',
    ),
    'Bernoulli probabilities': (
        'S23.boolean.expectation.v1',
        'S29.layered.expectation.v1',
    ),
    'rational box': (
        'S23.boolean.box_integral.v1',
    ),
    'spectral noise': (
        'S24.walsh.noise.v1',
    ),
    'rank-one configuration': (
        'S27.response.evaluate.v1',
        'S27.observation.evaluate.v1',
    ),
    'rank-one sensitivity axis': (
        'S27.sensitivity.v1',
    ),
    'rank-one extremum': (
        'S27.extrema.v1',
    ),
    'recurrence index': (
        'S30.recurrence.term.v1',
        'S30.recurrence.prefix_sum.v1',
        'S30.recurrence.advance.v1',
    ),
    'word': (
        'S31.dfa.evaluate_word.v1',
    ),
    'word length': (
        'S31.dfa.total_length.v1',
    ),
    'repeated word': (
        'S31.dfa.repeat_word.v1',
    ),
    'BDD restriction': (
        'S32.robdd.condition.v1',
    ),
    'factor coordinates': (
        'S33.factor_graph.evaluate.v1',
    ),
    'tropical minimum': (
        'S34.tropical.extrema.v1',
    ),
    'graph source': (
        'S36.csr.reachability.v1',
    ),
    'graph endpoints': (
        'S36.csr.witness_path.v1',
    ),
    'Markov steps': (
        'S37.markov.evolve.v1',
    ),
    'Markov rewards': (
        'S37.markov.expectation.v1',
    ),
    'Markov conditioning': (
        'S37.markov.condition.v1',
    ),
    'PGF cutoff': (
        'S38.pgf.prefix_pmf.v1',
        'S38.pgf.cdf_prefix.v1',
    ),
    'transform direction': (
        'S41.ntt.v1',
    ),
    'box endpoint': (
        'S43.box.endpoint.v1',
    ),
    'component label': (
        'S49.field.from_cp.v1',
        'S49.field.from_tt.v1',
    ),
    'component selection': (
        'S49.field.to_cp.v1',
        'S49.field.to_tt.v1',
    ),
    'field projection': (
        'S49.field.cp.project.v1',
        'S49.field.tt.project.v1',
    ),
    'component projection': (
        'S49.field.component.project.cp.v1',
        'S49.field.component.project.tt.v1',
    ),
    'component slice': (
        'S49.field.component.slice.cp.v1',
        'S49.field.component.slice.tt.v1',
    ),
    'field tile': (
        'S49.field.cp.tile.v1',
    ),
    'TT tile': (
        'S49.field.tt.tile.v1',
    ),
    'component tile': (
        'S49.field.component.tile.v1',
    ),
    'field projected tile': (
        'S49.field.cp.projected_tile.v1',
    ),
    'TT projected tile': (
        'S49.field.tt.projected_tile.v1',
    ),
    'component projected tile': (
        'S49.field.component.projected_tile.v1',
    ),
    'field sample': (
        'S49.field.cp.sample_points.v1',
    ),
    'TT sample': (
        'S49.field.tt.sample.v1',
    ),
    'component sample': (
        'S49.field.component.sample.v1',
    ),
    'numeric vector entry': (
        'mesh.vector.entry.v1',
    ),
}

NO_ATTRIBUTES = (
    # S01
    'S01.affine.compose.v1',
    'S01.modular.compose.v1',
    'S01.modular.compare.v1',
    # S02
    'S02.moments.v1',
    # S03
    'S03.rayleigh.v1',
    # S04
    'S04.xor.compose.v1',
    # S05
    'S05.parity.v1',
    # S06
    'S06.summarize.v1',
    # S07
    'S07.sensitivity.v1',
    # S08
    'S08.add.sparse.v1',
    'S08.add.legacy.v1',
    'S08.add.left.v1',
    'S08.add.right.v1',
    'S08.subtract.sparse.v1',
    'S08.subtract.legacy.v1',
    'S08.subtract.left.v1',
    'S08.subtract.right.v1',
    'S08.compare.sparse.v1',
    'S08.compare.legacy.v1',
    'S08.compare.left.v1',
    'S08.compare.right.v1',
    'S08.materialize.sparse.v1',
    'S08.materialize.legacy.v1',
    'S08.interval.bigint.v1',
    'S08.interval.i64.v1',
    'S08.interval.rational.v1',
    'S08.interval.natural.v1',
    'S08.rational.bigint.v1',
    'S08.rational.i64.v1',
    'S08.rational.natural.v1',
    # S09
    'S09.unary.compose.v1',
    'S09.unary.image_count.v1',
    'B03.unary.affine.v1',
    # S10
    'S10.affine.compose.v1',
    'S10.affine.image_count.v1',
    # S11
    'S11.constraints.intersect.v1',
    'S11.constraints.count.v1',
    'S11.constraints.witness.v1',
    # S12
    'F04.control.compare_composed.v1',
    'S12.control.count_constraints.v1',
    'S12.control.compare.v1',
    'S12.control.compose.v1',
    # S13
    'B04.product.indicator.v1',
    'S13.product.intersect.v1',
    'S13.product.count.v1',
    # S14
    'S14.relation.compose.v1',
    # S15
    'S15.cp.sum.v1',
    'S15.cp.contract.v1',
    'S15.cp.control_pullback.v1',
    'S15.cp.expectation.v1',
    'S15.cp.expectation_unit_mass.v1',
    'S15.cp.normalize.v1',
    'S15.cp.add.v1',
    'S15.cp.multiply.v1',
    # S16
    'S16.grouped.sum.v1',
    'S16.grouped.contract.v1',
    # S17
    'S17.kronecker.contract_applied.v1',
    'S17.kronecker.apply.v1',
    'S17.kronecker.compose.v1',
    'S17.kronecker.trace.v1',
    'S17.kronecker.transpose.v1',
    # S18
    'S18.tt.normalize.v1',
    'S18.tt.expectation.v1',
    'S18.tt.expectation_unit_mass.v1',
    'S18.tt.sum.v1',
    'S18.tt.add.v1',
    'S18.tt.multiply.v1',
    'B05.cp_to_tt.v1',
    'S18.tt.contract.v1',
    # S19
    'S19.mpo.contract_applied.v1',
    'B06.kronecker_to_mpo.v1',
    'S19.mpo.apply.v1',
    'S19.mpo.compose.v1',
    'S19.mpo.transpose.v1',
    'S19.mpo.trace.v1',
    # S20
    'S20.low_rank.apply.v1',
    'S20.low_rank.transpose.v1',
    'S20.low_rank.add.v1',
    'S20.low_rank.compose.v1',
    'S20.low_rank.trace.v1',
    # S21
    'S21.csr.apply.v1',
    'S21.csr.transpose.v1',
    'S21.csr.add.v1',
    'S21.csr.compose.v1',
    # S22
    'S22.banded.apply.v1',
    'S22.banded.transpose.v1',
    'S22.banded.compose.v1',
    'S22.banded.solve.v1',
    # S23
    'S23.boolean.add.v1',
    'S23.boolean.multiply.v1',
    'B07.boolean.walsh.v1',
    'B09.boolean.cp.v1',
    # S24
    'S24.walsh.multiply.v1',
    'S24.walsh.sum.v1',
    'S24.walsh.inner_mean.v1',
    'S24.walsh.laplacian.v1',
    'S24.walsh.inverse.v1',
    'S24.walsh.pullback.v1',
    'B08.walsh.boolean.v1',
    # S25
    'S25.poly.evaluate.v1',
    'S25.poly.evaluate.interval.v1',
    'S25.poly.add.v1',
    'S25.poly.multiply.v1',
    'S25.poly.derivative.v1',
    'S25.poly.integral.v1',
    'S25.poly.integral.interval.v1',
    # S26
    'S26.cp.evaluate.v1',
    'S26.cp.add.v1',
    'S26.cp.multiply.v1',
    'S26.cp.integral.v1',
    # S27
    'S27.solve.v1',
    'S27.observe.v1',
    'S27.energy.v1',
    # S28
    'S28.solve.v1',
    'S28.observe.v1',
    'S28.observe.interval.v1',
    # S29
    'S29.layered.solve.v1',
    # S32
    'S32.robdd.and.v1',
    'S32.robdd.or.v1',
    'S32.robdd.not.v1',
    'S32.robdd.count.v1',
    'S32.robdd.witness.v1',
    # S33
    'S33.factor_graph.normalize.v1',
    'S33.factor_graph.expectation.v1',
    'S33.factor_graph.expectation_unit_mass.v1',
    'S33.factor_graph.sum.v1',
    'S33.factor_graph.witness.v1',
    # S35
    'S35.dag.path_total.v1',
    'S35.dag.reachability.v1',
    'S35.dag.shortest_path.v1',
    'S35.numeric_dag.path_total.v1',
    'S35.numeric_dag.reachability.v1',
    'S35.numeric_dag.shortest_path.v1',
    # S36
    'S36.csr.scc.v1',
    # S38
    'S38.pgf.moments12.v1',
    # S39
    'S39.stats.summarize.v1',
    'S39.stats.merge.v1',
    'S39.stats.moments12.v1',
    # S40
    'S40.interpolate.v1',
    'S40.evaluate.v1',
    'S40.evaluate.interval.v1',
    'S40.monomial.v1',
    # S41
    'S41.convolve.v1',
    # S42
    'S42.piecewise.evaluate.q.v1',
    'S42.piecewise.evaluate.interval.v1',
    'S42.piecewise.integral.q.v1',
    'S42.piecewise.integral.interval.v1',
    'S42.piecewise.partial.v1',
    # S43
    'S43.box.intersect.v1',
    'S43.box.dot.v1',
    'S43.box.affine.v1',
    'S43.box.empty.v1',
    # S44
    'S44.affine3.instance_bounds.v1',
    'S44.affine3.compose.v1',
    'S44.affine3.evaluate.v1',
    'S44.affine3.aabb.v1',
    # S45
    'S45.expression.evaluate.v1',
    'S45.expression.forward.v1',
    # S46
    'S46.expression.gradient.v1',
    'S46.expression.vjp.v1',
    'S46.expression.vjp.interval.v1',
    # S47
    'S47.grid.cp.v1',
    'S47.grid.tt.v1',
    'S47.grid.rayleigh.v1',
    'B11.grid.kronecker.v1',
    # S48
    'S48.filter.cp.v1',
    'S48.filter.field.v1',
    'S48.field.sum.v1',
    'B10.separable.cp.v1',
    # S50
    'S50.ridge.v1',
    'S50.loss.v1',
    'S50.loss.interval.v1',
    # core
    'mesh.vector.sum.v1',
    'mesh.vector.contract.v1',
)


def registry_schemas(implementations):
    groups = {'none': NO_ATTRIBUTES, **ATTRIBUTE_ROUTES}
    if groups.keys() != SCHEMAS.keys():
        raise ValueError('Named request schemas and route assignments differ')
    counts = Counter(pin for pins in groups.values() for pin in pins)
    compiled = Counter(implementations)
    duplicates = sorted(pin for pin in compiled.keys() | counts.keys() if max(compiled[pin], counts[pin]) > 1)
    missing = sorted(compiled.keys() - counts.keys())
    stale = sorted(counts.keys() - compiled.keys())
    if duplicates or missing or stale:
        raise ValueError(f'Request schema coverage mismatch. Missing {missing}. Stale {stale}. Duplicate {duplicates}.')
    return {pin: SCHEMAS[name] for name, pins in groups.items() for pin in pins}
