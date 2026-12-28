# Discrete specialist work bounds

The dispatch names below are scoped by their specialist and input kind. Bounds
include the worst case for complete execution. A failed validation or work gate
can shorten execution. Numeric work uses the shared scalar width bounds. Older
routes using a kernel reservation admit their envelope as a unit.

## Explicit maps, products and relations

| Specialist | Dispatch | Worst-case accounting |
| --- | --- | --- |
| S09 unary tables | `map.compose`, `map.evaluate`, `map.preimage_count`, `map.image_count`, `convert.affine` | Each of n Boolean tables has two entries. Composition looks up both outputs and evaluation selects one. With c constant tables, the image size is 2^(n−c) and a matching target has 2^c preimages. A mismatch gives zero. Affine conversion writes the bias and diagonal into a packed representation with `n*ceil(n/64)` matrix words. The probe reserves output payload bytes plus n + 512, with zero payload term for sparse counts. |
| S10 packed affine maps | `map.evaluate`, `map.compose`, `map.image_count`, `map.preimage_count` | Evaluation uses one packed row dot product per result bit. Composition combines rows and separately transforms the offset. Counting reduces the coefficient matrix one pivot at a time. At most the smaller matrix dimension can pivot, with a scan of rows and a row-width XOR for every possible elimination. Consistent preimages are counted from the free columns. |
| S11 binary linear constraints | `constraints.intersect`, `constraints.count`, `constraints.witness`, `constraints.project` | Intersection stacks packed equations. For m equations and n variables, elimination searches at most mn pivot positions and uses at most `m*min(m,n)` XORs of augmented rows. Count returns zero on inconsistency or 2^(n−rank) otherwise. A witness sets free bits to zero and scans up to mn entries to find pivot labels. Projection onto h retained labels eliminates only n−h columns and adds 3nh + n + mh + m for label resolution and residual equations. |
| S12 controlled XOR | `convert.control_xor`, `map.evaluate`, `map.compare`, `map.compose`, `map.compare_composed`, `map.count_constraints` | With k controls on n bits, evaluation computes k parities and selects one of 2^k masks. Comparison and composition can visit all masks. Composition computes the control image of each inner mask, and a comparison can solve for a distinguishing input. Constrained counting solves one system per context. With r rows including controls and both constraint sets, it allows (n+r+2)^3 structural units and four natural-number allowances at n+1 bits per context, plus 4096 setup units. |
| S13 product sets | `convert.indicator`, `set.intersect`, `set.contains`, `set.count`, `set.map_coordinatewise` | Intersection merges sorted lists. Each cursor advances at most its own capacity, so the probe allows L+R for left and right capacities L and R. The output fits in L slots. Membership scans up to L values. Mapping inserts distinct images into sorted lists, allowing up to L² search and shift steps. The rank-one Boolean indicator uses one cell per possible coordinate value, or one scalar for no axes. Counting multiplies list lengths with a width of one plus the sum of their ceiling base-two logarithms, treating empty lists as zero contributions. |
| S14 relations | `relation.compose`, `relation.power`, `relation.endpoint` | Composing m×n and n×p relations visits mnp terms and writes mp cells. Binary powering uses at most two square products per exponent bit. With no attributes, endpoint retains the relation for one unit and zero extra live bytes. With `row` and `col`, it copies one indexed scalar and reserves two scalar allowances plus 4096 units. |

## Decision diagrams and graphs

- S32 ROBDD dispatches predicate conjunction, disjunction and negation,
  function conditioning and evaluation, and constraint count and witness.
  A binary apply has at most the product of the operands' node counts after
  including the terminals. A unary rebuild visits only one graph's nodes.
  The checked workspace ceiling includes the apply states, unique-table
  work, and result. Evaluation follows one path. Counting includes skipped
  variables between adjacent labels, so the count needs at most one more bit
  than the axis count. A witness traverses a satisfying path and emits one
  assignment.
- S33 factor graphs support normalize, expectation, unit-mass expectation,
  evaluate, sum, marginal and witness. Each elimination step scans its
  active factors and traverses the Cartesian extent of the joined scope.
  The import records and checks the largest intermediate table against
  max_terms. Each visited cell can multiply every relevant factor and
  add into its projected destination. An expectation adds the observable
  pass, and the unit-mass route skips the separate mass pass. A marginal
  retains uneliminated coordinates. A witness can rescan one recorded
  scope per reverse elimination step. Evaluation uses one coordinate lookup
  per factor after validation. Reduced-prefix width includes the denominator
  and assignment growth recorded by the planner.
- S36 CSR dispatches reachability, witness path and strongly connected
  components. A traversal can visit every vertex and edge once per pass.
  Reachability needs a vertex bitmap, the witness also needs predecessors
  and up to one vertex per output position, and SCC includes reverse
  adjacency and both traversals. For n vertices and e edges the planner
  prices these linear passes at 40n + 32e, 64n + 32e, and 160n + 128e,
  respectively, plus setup, scratch and output.

## Decomposition inference

The registered `inference.*` operations are S51 validate and bag, S52
prepare, total and marginal, S53 condition and witness, S54 statistics and
normalize, and S55 topk. Validation charges the precomputed structural
validation envelope and can check every bag, separator, and constraint
incidence. Bag extraction emits five header fields and one entry per shared
coordinate. Bag queries check the index against the number of bags.

Let visits count represented bag-case traversal and cuts count the
additional separator traversal represented in metadata. Prepare allocates
two directions per edge plus every cached cell, each with the message
stride. Condition uses a single direction in its additional scratch.
The scalar call envelopes are 16 and 4 times cases times (visits + cuts)
times stride for prepare and condition, respectively. Cached total copies
one scalar. Marginal and statistics walk their result lengths. Normalize
divides each non-total statistic by the cached total and allows twice the
entry width. Witness follows the top-k path with k = 1. Trace joins allow
(k + 1)^3 candidate operations per visit and case, each at 16 times the
assignment width of n + 1. The witness and top-k output length ceiling is
1 + k(n + 1).

## Circuits, frontier and weighted diagrams

- S56 `circuit.total` folds the circuit in dependency order. Each
  arithmetic input contributes at most one product or sum step per
  incidence of the corresponding node type. `circuit.witness` follows
  feasible alternatives in the computed structure and accounts for
  traversal and output, with 16 units per counted term in the witness
  envelope. Both add setup and live storage work.
- S57 `frontier.compile` and `frontier.bdd` process the layered
  transitions against represented state visits. The shared structural
  term is 32 times edges times visits. The BDD branch adds the quadratic
  node-table bound and BDD validation. The circuit branch adds numeric
  work for constructing the weighted transitions. The import checks
  axes, rows, incidences, nodes, edges and values against max_terms.
- S58 dispatches `set.union`, `set.intersection`, `set.count`,
  `set.contains`, `set.witness` and `set.enumerate`. Apply pairs
  bound union and intersection. Counting processes each node from its
  children and uses at most axis count plus one bits. Membership traces
  one represented selection. Witness emits at most one row, and
  enumeration bounds the output by checked axis count times the supplied
  limit, plus its header. Each row allows a descent and backtracking over at most one node
  per axis in each direction, plus a full row copy.
- S59 `circuit.prepare` computes and retains the counts/weights needed
  for conditional draws. `circuit.sample` prices draw traversal plus the
  entire bit limit. A rejection can consume more bits without advancing
  the traversal but cannot exceed that limit. Draw work is 32 times the sum of visits
  and limit, with twice the result bytes added.
- S60 dispatches `function.add`, `function.multiply`,
  `function.evaluate`, `function.sum` and `function.weighted_sum`
  on the ADD signature. Binary work uses the operand-pair envelope,
  including terminal pairs that require rational arithmetic. Evaluation
  follows one ordered path. Sum folds every reachable node with the
  multiplicities of skipped labels, and weighted sum uses the paired
  diagram before summation. Rational growth and result allocation are
  checked separately.
- S61 `histogram.sum` weights each of c table entries by its word
  multiplicity. The multiplicities sum to d^n for n positions and d
  symbols. The probe adds the common denominator width and
  n*ceil(log2(d)) to the coefficient width when c exceeds one.
  `histogram.min`, `histogram.max`, `histogram.argmin` and
  `histogram.argmax` compare c−1 entries against the running winner,
  retaining the first tie. The arg routes reconstruct the winning
  histogram in at most c−1 advances and expand it into an n-symbol
  word. Each advance can scan d bins. For c > 1, the sum and arg
  routes reserve 8cd scan units. The scalar allowances are 2+6c for
  sum and 2+c for the other routes.
- S63 `group.orbits` accepts no attributes. For g stored permutations
  on n points, Burnside's sum scans at most g*n entries. The point
  route counts fixed points. With c colors, a cycle walk visits each
  point once per permutation and the fixed-coloring count is c raised
  to the cycle count. The accumulator needs at most
  n*ceil(log2(c)) + 1 + ceil(log2(g)) bits for colorings.

## Dense discrete kernels

- S92 `parse.count`, `parse.inside`, `parse.feasible`,
  `parse.minimum`, `parse.traceback` and `parse.gradient` visit the
  triangular set of spans. For n tokens and m symbols the allocation
  holds n²m chart cells. With p rules, each sweep has at most
  `p*(n + choose(n+1, 3))` lexical and binary split visits.
  Gradient uses the reverse pass and reserves 16 units per visit
  versus 6 for the other modes, plus `3*(5p+n)+2n²m` for input and chart
  passes.
  Traceback emits at most 2n−1 row choices and gradient one result per
  rule. A full parse tree has at most 2n−1 factors. Clearing the product
  of all rule denominators per factor also covers a partial sum and a
  derivative context with one factor removed.
- S93 `tree.weight`, `tree.best` and `tree.witness` accept a positive
  states attribute s. A node of rank j reads s^(j+1) tensor cells. The
  largest possible rank J is bounded by both n−1 and the largest tensor
  that fits in the model vector of length m. Because the sum of node
  ranks in a valid tree is n−1, the secant over ranks 0 through J bounds
  repeated tensor visits by n*s + (n−1)*(s^(J+1)−s)/J, with the
  correction taken as zero when J is zero. Add s for the root vector.
  The planner additionally allows n*s^(J+1) visits and prices the sum
  of both allowances at 3 for total weight or 16 for the multi-state
  extrema routes, then adds m for the model scan. The witness retains
  the extremizing decisions and returns n states. Summation can use
  up to s^n assignments with a common denominator drawn from all
  visited tensors. An extremizing candidate multiplies at most one
  entry per node and one root factor.
- S94 `subset.zeta` and `subset.mobius` admit power-of-two vector
  lengths. For length n, the initial copy visits n entries and each
  of log2(n) stages visits exactly n/2 disjoint pairs. Addition or
  subtraction uses one scalar operation per pair.
- S95 dispatches graphic and linear versions of `matroid.*_independent`
  and `matroid.*_basis`. For m elements, two stable sorts of at most
  2m endpoints and m weights and the logarithmic union-by-size walks
  fit m*(32 + 16*ceil(log2(max(m,1)))) + 4 structural units.
  Linear dimension d and target rank r add 8*m*d*(r+1) units for
  candidate-column elimination and the additional rank check. A
  residual ratio has a minor of order at most min(d,r+1). Clearing
  denominators on the minor support and allowing two ratios per
  temporary product bounds its arithmetic width. Validation requires
  r ≤ m and, for linear input, r ≤ d.
