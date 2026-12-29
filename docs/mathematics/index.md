# Mathematical notes

Use these notes to check why a calculation works, which assumptions make
it valid and where its resource estimates come from. For the C interface,
start with the [specialist index](../specialists/index.md). For a comparison
with dense computation, see [computational costs](../concepts/computational-complexity.md).

## Find an identity or bound

| Specialists | Notes | Key question |
| --- | --- | --- |
| S01–S07 | [Original families](legacy.md) | How can counts, moments and sensitivities avoid enumerating repeated inputs? |
| S08 | [Arithmetic](arithmetic.md) | When can two sparse counts be compared without expansion? |
| S09–S14 | [Discrete maps, sets and relations](discrete.md) | How do rank and local cardinality determine global counts? |
| S15, S16, S34 | [Separated functions](separated.md) | Which reductions can run one axis at a time? |
| S17–S19 | [Tensor trains and operators](tensor.md) | Which bonds grow during multiplication and application? |
| S20–S22 | [Matrix kernels](matrix.md) | How do low rank, sparse fill and band width affect work? |
| S23, S24 | [Boolean and Walsh expansions](symbolic.md) | What does a change of basis cost? |
| S25, S26 | [Sparse and separated polynomials](polynomial.md) | How do exponent size and term count enter an integral? |
| S27, S29 | [Response families](simulation.md) | When do endpoint checks or finite polynomial expansions suffice? |
| S28, S40, S41, S50 | [Structured numerical methods](structured_numeric.md) | How are reduced systems, divided differences and modular transforms computed? |
| S30, S31, S37–S39 | [Sequences, automata and probability](process.md) | When can a transition or summary replace a long sequence? |
| S32, S33, S36 | [Diagrams and finite graphs](structured_discrete.md) | Which states or factor tables does a query visit? |
| S35 | [Numeric DAG paths](dag.md) and [integer paths](process.md) | Which edges count toward reachability? |
| S42, S44, S49 | [Fields and geometry](structured_fields.md) | What happens at a breakpoint or when an axis is removed? |
| S43 | [Box bounds](bounds.md) | Which correlations are lost when boxing an affine image? |
| S45, S46 | [Differentiation](expression.md) | How are contributions from shared nodes combined? |
| S47, S48 | [Stencils and convolution](grid.md) | Which direction does a positive tap read? |
| S51–S55 | [Factor inference](inference.md) | Which separator tables can answer several queries about the same model? |
| S56–S60 | [Circuits and decision diagrams](compiled.md) | How can one constraint system support weighted counts, witnesses and sampling? |
| S61–S63, S65, S91 | [Symmetry and moments](symmetry.md) | Which counts and expectations survive a reduction or affine update? |
| S64, S66, S67, S71, S72 | [Exact linear systems](exact-systems.md) | How do I verify a basis, plan fill, reuse factors or condense an interface? |
| S68–S70, S74, S75 | [Verified solves and networks](verified-systems.md) | How do I certify an iterate, fit a sparse design or query a grounded network? |
| S76–S80 | [Polynomial, jet and Haar transforms](transforms.md) | How do I reuse evaluation points, compute formal derivatives or certify a compressed field? |
| S73, S81–S83, S85 | [Spectral solves and reduced models](reduction.md) | How do I reuse spectra, apply nested blocks or check the error of a reduction? |
| S86, S88–S90, S99 | [Optimization and convex support](optimization.md) | How do I apply curvature, verify an optimum or combine directional bounds? |
| S92–S95, S100 | [Combinatorics and sampling](combinatorics.md) | How do I count parses, evaluate trees, transform subsets, select a basis or estimate a mean? |
| S84, S87, S96–S98 | [Validated continuous calculations](validated.md) | How do I bound a series, integral or flow, certify a root or differentiate a regular branch? |

## Read the notation

- N includes zero. Z denotes signed integers and Q denotes exact rational
  numbers. GF(2) uses XOR for addition and AND for multiplication. Boolean
  aggregation uses OR for addition and AND for multiplication.
- In min-plus arithmetic, a sum selects the minimum and a product adds
  costs. Positive infinity is the additive identity. Zero is the
  multiplicative identity. An empty path therefore has cost zero.
- `Σ` denotes a sum and `∏` a product. `Aᵀ` denotes transpose and `⊗`
  denotes a tensor or Kronecker product. A CP representation adds product
  terms. A TT representation multiplies a chain of matrix slices. An MPO
  represents an operator with a similar chain.
- The arity of an axis is the number of coordinate choices on it. Its ID
  is a label. The order of labels matters when matching operands.
- A scalar-operation count treats one arithmetic operation as one step.
  The cost of that step can grow with the number of bits. Bounds for
  planning also include validation, scratch and retained results.
  [Precision](../guides/precision.md) and [budgets](../guides/resource-budgets.md)
  explain why mathematically valid requests can still be refused.

## Check what a guarantee covers

A result can be an exact representation of an observation with a narrower
meaning than the application needs. Read the operation's assumptions
before composing it with another request.

| Observation | Independent check | Limit of the conclusion |
| --- | --- | --- |
| [A Markov quotient](symmetry.md#s62--verify-a-markov-partition) | Sum the original chain's state probabilities by block after one step. | A block total does not determine the distribution inside the block. |
| [A finite series](transforms.md#using-a-series-as-a-polynomial) | Multiply the truncated reciprocal by its source and check coefficients through the retained order. | Evaluating the truncated polynomial need not give the reciprocal of the evaluated source. |
| [A sampler draw](compiled.md#s59--sample-a-positive-mass-assignment) | Replay a fixed prefix from its first bit when supplying more randomness. | Discarding incomplete draws can change the distribution. |
| [A sampled mean](combinatorics.md) | Recompute the rational mean of the selected values. | The population confidence statement also requires the declared randomness assumptions. |

For input and result encodings, follow the [operation reference](../reference/operations/index.md).
For scalar costs and growth under composition, see [comparing computational costs](../concepts/computational-complexity.md).
