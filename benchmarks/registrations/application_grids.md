# Graph, probability, model, signal and spatial comparisons

These five programs contribute 81 pinned implementations and 243 comparison
points. Each table describes the prepared representation and the observable
checked outside the timer. See [the comparison inventory](comparisons.json)
for the exact levels and method of each implementation.

## Graphs

| Family | Cases and comparison |
| --- | --- |
| S14 | Square cyclic two-band relations of orders 2, 4 and 8. Compare composition and squaring with a dense product at every pair of endpoints. A separate indexed read varies the surrounding matrix order. |
| S31 | Run a two-state parity automaton at increasing word lengths. Scan transitions for direct and repeated words. Propagate state counts for the total over all words. |
| S35 | Compare the two graph imports with edge scans of topologically ordered chains. Check the path product, reachability, shortest distance and every vertex of the witness. The scan is specialized to chains. |
| S36 | Use directed cycles with one outgoing edge per vertex. Compare against successor walks and mutual reachability. Check component equivalence independently of label numbers. |

## Probability and statistics

| Family | Cases and comparison |
| --- | --- |
| S02, S05 | Scan independent dyadic Bernoulli groups. Check the weighted mean, variance and odd-parity recurrence against the reported intervals. |
| S37, S62 | Advance a deterministic finite chain using dense row propagation. Check the distribution, conditioning and reward expectation. Aggregate each row by block and compare the quotient trajectory and rewards. |
| S38 | Count fair-coin outcomes by Pascal recurrence at increasing trial counts. Sum the prefix for the CDF. For moments, expand the group into per-trial numerators before timing and sum the mean and variance contributions over denominator four. The scan is linear in trials. A closed form is also available for identical coins. |
| S39 | Increase feature dimension. Compare aliasing, addition of independent sufficient statistics and conversion to a mean vector and population covariance. Check the resulting entries. |
| S65 | Enumerate labelled unordered pairs without replacement from two equal categories. Compare factorial and ordinary moments and all entries of the degree-two moment table. |
| S91 | Compare a univariate affine update against a binomial expansion for a deterministic input. Read the individual moments separately. |
| S100 | Replay 24, 48 and 96 supplied signs and check the exact mean and reported bound parameters. The reference scans a predetermined tape with known parameters. This checks arithmetic and replay only. It cannot verify independence of draws, empirical coverage or randomness quality. |

## Models and optimization

| Family | Cases and comparison |
| --- | --- |
| S27 | Enumerate all sign configurations of a one-dimensional rank-one family with 2, 4 and 6 parameters. Store exact rational responses, then check unit projection, squared energy, derivatives, selected entries and extrema. Lookup timings assume a prepared table. |
| S28 | Compare the updated solution and observations against direct diagonal division and summation. The identity base has one diagonal update. The reference exploits that structure. |
| S29 | Enumerate assignments of the Boolean variables in a two-layer system. Check the solution entries, selected assignment and uniform expectation against the triangular equations. |
| S34 | Use a single tropical term on two axes. Compare point queries, restricted slices and the minimum with its witness to dense enumeration. |
| S50 | Increase sample count in a single-column ridge problem. Check the normal equation and evaluate penalized residuals at prescribed weights. Exact and interval queries have separate pins. |

## Signals and spatial operations

| Family | Cases and comparison |
| --- | --- |
| S41 | Compare every modular transform entry with direct polynomial evaluation at powers of a primitive root. Check linear convolution using a schoolbook product. |
| S80 | Compute signed block sums on an odd integer ramp. Reconstruct samples by tree paths, scatter labelled coefficients, threshold details and compare the squared-error certificate to direct sample differences. The separate error read uses a cached value. |
| S44 | Compare diagonal three-dimensional transforms with affine matrix products, point evaluation and transformed bounds. Composition, evaluation and single-box transforms vary coefficient magnitudes. Only instance bounds increase the number of groups. |
| S47, S48 | Apply the zero-padded five-point stencil, construct Kronecker factors, evaluate the Rayleigh quotient and apply a causal box filter on square grids. Compare the resulting sample values with conventional dense loops. Lookup and unwrapping have prepared inputs. |
| S99 | Compare positive-direction support on point clouds and boxes with dot-product scans and corner selection. Check stored values, sums, hulls, direction pullbacks and translations. The map has a single output coordinate. |

## Storage and interpretation

For these programs `reference_bytes` counts logical bytes of the active answer
and declared working arrays on prepared inputs. A reference to an existing
object costs a pointer. Prepared tables can be much larger than their lookup
results. Unused array capacity, stack frames, compiler temporaries and the
oracle's copy are excluded. The single-call admission experiment uses this
charge. The reference code reuses fixture-owned storage.

Exact integer or rational observations use bounded arithmetic on these
instances. Enclosed checks use known representable values and test containment.
A numerical agreement at these sizes gives no error bound for other inputs.
The dense or enumerative method is a concrete baseline, and a faster
specialized conventional algorithm may exist.
