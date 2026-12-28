# Simulation and process work bounds

The counts below use the declared shape of an admitted input. Where a
probe multiplies a count by `mesh_num_bound`, the count refers to
scalar calls and the multiplier uses the probe's domain and width.
Setup, storage passes and publication use the remaining terms of
the corresponding probe formula.

## Simulation

**S27 rank-one response.** In
`rank_probe` and its kernels (`src/specialists/simulation/s27_response.c`),
let `n` be the system dimension and `k` the number of parameters.

| Registration after `S27.` | Worst-case count and argument |
| --- | --- |
| `solve` | LDL visits the lower triangle and sums at most `n` terms per entry. Triangular solves take at most `n²` updates each, and response construction visits `n+k` slots. The probe allows `8n³ + 12n + 8k + 64` calls. Lifted matrix minors bound factor widths, with substitution cross-products priced at the widened width. |
| `response.evaluate` | One scan of `k` binary configuration coordinates forms the shared update. The kernel writes `n` components, each with constant scalar work. The envelope is `4n + 8k + 32`. |
| `observation.evaluate` | The shared parameter scan again takes `k` iterations. The final scalar is obtained with constant work for its stored degree. The same `4n + 8k + 32` envelope applies. |
| `observe` | Two dot products over the response vectors require at most four scalar calls per coordinate. Axis metadata uses `k` slots. The envelope is `4n + k + 16`. |
| `energy` | Validate the square matrix and allow the full LDL fallback. The bilinear forms visit each matrix cell a constant number of times. Add `16n²` to the solve envelope and price at the larger of the lifted bilinear width and the PSD factorization width. |
| `extrema` | For each parameter the kernel tests for positive, negative and possibly zero weight. It keeps two length-`k` configurations, scans each to evaluate its endpoint and compares the two values when the configurations differ. It publishes one or both values, or one value with its witness. The scalar envelope is `4n + 8k + 32`. |
| `sensitivity` | Once the selected axis is validated, scale and publish the derivative response with linear component work. The envelope is `3n + k + 16`. |

**S29 layered interaction.** In `response_meta` and
`interaction_probe` (`src/specialists/simulation/s29_interaction.c`),
let `n`, `e`, `v`, and `c` denote rows, edges, variables, and
the checked support cap per row.

- **Layered solve** admits at most `n*c` stored terms. Traversing an
  edge can propagate each of the source row's `c` terms once, plus
  one setup. Inserting a propagated term can scan or move a prefix of
  up to `c` cells, each with a packed mask and numeric cell. This
  gives the product of the `(c+1)e+n` candidate bound and the scalar
  plus prefix cost. Path length bounds the number of coefficient
  factors. A path in the layered system uses each edge at most once,
  so the product of edge and base denominators clears every term.
- **Layered evaluate** packs the `v` input bits and tests each stored
  monomial against `ceil(v/64)` mask words. The probe allows `v+2`
  steps per term and one output step per row. **Layered expectation** replaces a support test
  by up to six scalar steps per variable for a local probability
  contribution and allows the same two additional term steps.
  The checked probability denominators widen the scalar envelope.

**S100 Monte estimate.** The probe and estimator (`src/specialists/simulation/s100_monte.c`)
require a power-of-two table size `n` and a nonempty tape containing
whole draws of `max(1, log2(n))` bits. Finding the range takes up to
`2(n−1)` comparisons. The estimator validates every tape bit and
accumulates one table entry per draw for a nonconstant table. A constant
table skips the concentration check and accumulation, then copies the
common value. The probe allows `6*(model entries+tape entries+8)` calls.
With `D` draws, the sum's denominator divides the product of at most
`min(D,n)` distinct table denominators. For model width `B` the probe
uses the larger of the tape width and
`(B+1)*(min(D,n)+6)+2*bit_length(D)+4`, including the range square
and count growth.

## Process

- **S30 recurrence term, prefix sum, advance.**
  `mesh_process_probe_recurrence` (`src/specialists/process/s30_recurrence.c`)
  uses the order plus one as a matrix dimension `t`, including the
  prefix accumulator. Binary powering requires at most two matrix
  products per exponent bit and final state application is quadratic.
  Term and prefix sum return one component. Advance publishes the
  order-sized state. The modular envelope is
  `512*t³*(1+bit_length(exponent))+8192`. The numeric envelope
  uses `4*t³*(1+bit_length(exponent))+t²+t` calls at the
  widened scalar tariff. The legacy signed branch caps the result
  width at 62 bits and reserves `256*t³` units.
- **S31 DFA evaluate word, total length, repeat word.**
  The DFA probe (`src/specialists/process/s31_automata.c`)
  reserves two word-length scans for legacy evaluate, one to validate
  and one to walk. Repeat builds one word map per state and composes
  maps along the repetition count's bits. Total length constructs a
  summed transition matrix and uses at most two square matrix products
  per exponent bit. The weighted forms account for word products and
  powers using a cubic product envelope and five numeric matrices of
  scratch. The tariff also includes weight growth along a path and,
  for totals, the logarithm of the number of words.
- **S35 DAG path total, reachability, shortest path**, for both
  `S35.dag` and `S35.numeric_dag`.
  The two DAG probes (`src/specialists/process/s35_dag.c`)
  exploit topological order. Each edge is visited once. Path total
  multiplies its weight by the source accumulator and adds the result.
  Reachability propagates one flag. Shortest path performs a
  min-plus candidate update and retains one predecessor per vertex.
  The witness can visit at most `n` vertices. The legacy probe uses
  `256*(n+e)+8192` and caps path total at 60 edges. The numeric
  probe uses `8*(n+e+8)` scalar units plus 16384 and widens the
  min-plus intermediate to account for two rational cross-products.
- **S37 Markov evolve, expectation, condition.**
  `markov_schedule` and the Markov probe (`src/specialists/process/s37_markov.c`)
  choose between repeated row products and matrix powering. Each
  square contributes `n³` pairs and each row product `n²`.
  The common envelope is four scalar calls per pair plus `8n` calls
  for evolve and expectation or `24n` for condition. Conditioning
  includes scanning and renormalizing the selected states.
  Expectation adds `16n` at the reward arithmetic width for the
  final dot product. Transition powers through exponent `k`
  have denominators dividing `T^k`, where `T` clears the
  transition matrix denominators.
- **S38 PGF prefix PMF, CDF prefix, moments12.**
  The grouped-count probe (`src/specialists/process/s38_grouped_counts.c`)
  bounds the active prefix by a truncated support of length `n`.
  A truncated product has at most `n²` coefficient pairs and
  powering uses at most two products per multiplicity bit. For
  `g` groups and `r` random trials the probe uses
  `4*(1+bit_length(r))*(g+1)*n²` scalar calls. PMF also accounts
  for publishing the full requested length. CDF can return unity
  when the prefix covers the support. Moments12 sums the group
  contributions to mean and variance directly, with a budget of
  `16*(g+1)` calls.
- **S39 statistics summarize, merge, moments12.**
  The statistics probe and kernels (`src/specialists/process/s39_statistics.c`)
  reserve one unit for summarize because import already aggregates
  the rows and the route retains the existing value. Merge adds
  corresponding raw cells. Moments12 normalizes the first moments and
  uses one constant-size formula per covariance cell. For the
  computed cell count `c=1+d+d²`, the numeric probe allows
  `8c` scalar calls for merge and `32c` for moments12. The legacy
  reserve for these two routes is `32768c+8192` units.
- **S62 lumping quotient and rewards.**
  The lumping probe (`src/specialists/process/s62_lumping.c`)
  allows `4*(n²+n)` scalar calls to sum transition rows by
  destination class and compare rows in the same source class.
  Rewards adds at most `8n` calls to validate agreement within
  each class and publish representative values. Numeric row
  scratch scales with the partition shape.
- **S65 population factorial, ordinary, moments.**
  The population probe (`src/specialists/process/s65_population.c`)
  allows `1+6k` scalar calls for one factorial moment of total
  order `k`. The ordinary routes add `10k(k+1)` calls for
  basis conversion and retain three rows of `k+1` cells.
  Moments repeats the ordinary computation over the checked
  `n`-element multi-index basis. All three probes add `16nd` for
  indexing across `d` dimensions, taking `n=1` for scalar queries.
  For population size `N`, the basis coefficients sum to at most
  `N^k`. A common denominator is the falling factorial `(N)_k ≤ N^k`.
  The lifted numerator can therefore reach the scale of `N^(2k)`.
  The probe allows `1+2k*bit_length(N)` bits.
- **S91 moments get and apply.**
  The moments probe (`src/specialists/process/s91_moments.c`)
  prices get as one scalar publication and validates and ranks
  one vector of `d` orders. Each suffix requires at most
  `min(d,k)` binomial recurrence steps for maximum total order
  `k`, giving `16d*(1+min(d,k))` structural units. Apply
  computes `n` dot products of length `n`, with one product
  and one addition per pair. The denominator for each sum divides
  the product of the two input common denominators.

These arguments cover the registered kernel branches and identify the
probe envelopes they use. They do not establish that every visit has a
separate debit, that every branch was observed by the benchmark, or
that import, formatting and planner costs are covered by the same
kernel formulas. Those paths use their own accounting.
