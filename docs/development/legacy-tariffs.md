# Legacy, bridge, and core route work bounds

The thirteen encoded facade registrations are in legacy routes (`src/specialists/legacy/routes.c`).
The facade keeps input codes borrowed and can allocate one temporary
encoded result, an outer result handle, and up to three tuple children.
The v2 route admission bound is `1536 + G*P` work for `G` stored groups,
with `P=384` for S02, S03, and S07, `P=13440` for S05, and `P=0`
for the other encoded routes. Its live allowance is output retained
bytes plus 2048 bytes and, for tuples, three handle allowances. Callback
planning, allocation, copies, actual kernel visits, and result decoding
spend this work. The individual callback plan estimates are v1 charges
and are bypassed by the v2 bridge. See core bridge (`src/core/core.c`)
and [planner bounds](planner-work-bounds.md) for the surrounding costs.

Below, `U(d,B)` and `S(d,B)` denote the scalar work and scratch
allowances from [scalar work bounds](scalar-work-bounds.md). Bytes and
all dimensional products in the admission formulas use the checked
builder in the cited implementation.

## S01 through S07

| Implementation | Worst-case work and representation |
| --- | --- |
| `S01.affine.compose.v1`, `S01.modular.compose.v1` | Read two pairs of signed coefficients and perform two checked multiply-adds, one with a zero addend. Each uses a bounded signed-word branch sequence and returns early on overflow. Modular composition uses already-bound equal widths and the same coefficient kernel. The result is again two signed coefficients. |
| `S01.affine.compare.v1`, `S01.modular.compare.v1` | Read two coefficient pairs, take two magnitude differences, and run two unconditional 64-round trailing-zero scans. The profile charges `2*(2+6*64)=772` units plus input and profile byte passes. The decoder compares the two valuations and the query width using fixed work. It emits two compact counts with at most two power-of-two terms per count, and at most one witness. Neither the loop bound nor output storage scales with the cardinality of the comparison domain. |
| `B01.affine.modular.v1` | Read two signed coefficients from the source code, re-encode the same pair, and attach the requested width in metadata. The conversion is constant work and constant new storage for every admissible width. |
| `S02.moments.v1` | One fixed-size record per Bernoulli group. A group has at most four metered nonnegative products, two interval additions, three interval finite checks, one count conversion, one probability complement, and fixed loads and sign handling. Using the leaf ceilings below, this fits 384 units without iterating over repeated trials. The final mean and variance each occupy one interval child. |
| `S03.rayleigh.v1` | One fixed-size record per group of two-dimensional vector and matrix factors. A nontrivial group has up to five normalizations and one final quotient division, eight interval multiplications including rescaling by group count, five interval additions, three finite checks, one count conversion, and bounded normalization and packing overhead. The local norm and energy are fixed-size interval temporaries. Zero-count and scalar-matrix shortcuts shorten the arithmetic. |
| `S04.xor.compose.v1` | Exactly sixteen table rows. Each computes the updated control context and combines two masks in a four-unit visit, totaling 64 kernel units. The result is a sixteen-row encoded table. |
| `S04.xor.compare.v1` | Exactly sixteen table rows, at most three units each plus a profile copy. Decode the matching and nonmatching row counts with a shared exponent reflecting the free coordinates. Only a bounded number of count terms and at most one witness are retained. |
| `S05.parity.v1` | Every group performs exactly 64 powering rounds with two parity combines per round and one more combine into the total. The general combine is at most 100 units. Each of the two endpoint evaluations uses two six-unit complements, two nonnegative products of at most 13 units each, and one eight-unit addition. Endpoint assembly and shortcut checks fit the remaining eight units. The `129*100 + 64*4 = 13156` arithmetic-and-round ceiling leaves 284 units in the per-group allowance for record loads and local setup. Final reflection and decoder work fit the fixed portion. |
| `S06.summarize.v1` | For each of eight starting contexts, inspect eight post-step states to find the first event. A deterministic eight-state walk cannot reach a new state after these eight steps, regardless of free bits. Kernel work is `8+8*8*12=776` units plus a fixed copy. The output stores one first-hit record per context and fixed counters. |
| `S06.event_count.v1` | Visit eight first-hit records, charging five units per record. Compare each against the requested horizon and the no-hit sentinel. The horizon does not cause additional trajectory steps. Return one sparse count scaled by the same free-coordinate multiplicity. |
| `S07.sensitivity.v1` | Each nonempty group contributes its multiplicity times slope divided by base. At most one divide, one count conversion, one multiplication, one addition and three finite checks per group plus fixed record and branch work. This covers arbitrary repetition counts without expanding the encoded product. |

The fixed interval leaf costs used here are at most 8 for addition,
20 for multiplication, 13 for nonnegative multiplication, 10 for
division, 4 for count conversion, and 2 for a finite check. Each has
a fixed binary64 representation. Constant shortcut conditions pay for
their checks. See interval metering (`src/core/interval.c`) and
the individual callbacks in legacy specialists (`src/specialists/legacy`).

At import, the grouped facade admits `512+G*max(256,232+sizeof(adapted_group))`
for moments and `512+256*G` for the other legacy families. Each grouped
encoder may inspect all groups during planning and encoding, including
noncontributing groups. Moments also converts all public input records
to the encoder layout. Axis accounting sums repeated counts in one
linear pass and permits a carry per group. It never allocates repeated
trials, matrix factors, or product terms. The separate affine pipeline
import admits `512+256*stage_count` and composes each stage once.
Import work belongs to fixture construction or explicit import calls
rather than to the operation-only route bounds.

## B02 through B11 bridges

| Implementation | Shape bound |
| --- | --- |
| `B02.legacy.control.v1` | For `n` declared axes and four controls, use `w=ceil(n/64)` packed words per row. Materialize `n` labels and write one control bit per label and sixteen constant legacy masks. The remaining words are zero-initialized. The shared control probe allows `(n+6)^3 + 16*(n+6)*5*8 + payload_bytes + 4096` work and `4*(n+1)+2*payload_bytes+4096` live bytes. Actual bridge traversal is linear plus packed payload initialization. See control conversion (`src/specialists/discrete/s12_control_xor.c`). |
| `B03.unary.affine.v1` | Read one two-value Boolean table per axis, write a possible bias bit and one diagonal bit, and copy two axis lists. Allocate and initialize the full packed matrix with `n*ceil(n/64)` words. Probe work is `payload_bytes+n+512` and live allowance is `2*payload_bytes+2048`. See unary conversion (`src/specialists/discrete/s09_unary_maps.c`). |
| `B04.product.indicator.v1` | Produce one Boolean CP term with factor length equal to the sum of axis arities, or one scalar for zero axes. Zero the factor buffer once, set a one per stored allowed value, and build the CP output. With `cap` stored values the probe uses `(n+1)*U(Nat,1)+payload_bytes+2*cap+4096`. Live allowance is `S(Nat,1)+2*payload_bytes+4096` to cover overlapping temporary and retained factors. See product sets (`src/specialists/discrete/s13_product_sets.c`). |
| `B05.cp_to_tt.v1` | For `n>1` and rank `r=max(1,terms)`, at least two boundary coordinates carry only one rank bond. If `s` is the sum of extents, at most `(s-2)*r²+2*r` coefficients are allocated. Each populated slot copies a source factor, and other slots are initialized to zero. At zero or one axis the probe instead budgets `(terms+1)*s` scalar allowances for factorwise summation or the scalar result. Work is those scalar allowances plus 4096 units, and live storage includes the train and scalar scratch. See CP-to-TT (`src/specialists/linear/s18_tensor_train.c`). |
| `B06.kronecker_to_mpo.v1` | Replace each vector extent from B05 by the matrix area of that axis. The two boundary cores still contribute at least two local entries in total at one rank bond each. The probe has the same core-cell ceiling for multiple axes with five header words per axis plus one. On one axis at most `(terms+1)*s` scalar allowances cover summing the local matrices, where `s` is the local matrix area. See Kronecker-to-MPO (`src/specialists/linear/s17_kronecker.c`). |
| `B07.boolean.walsh.v1`, `B08.walsh.boolean.v1` | For input support degrees `k_i`, expansion generates at most `C=sum(2^k_i)` packed supports, each requiring at most `k_i` position tests. Use the checked probe capacity, which can exceed this exact count. Sorting touches at most `C*ceil(log2(C))` index positions over merge levels. Coalescence may process all `C` entries. B07 computes a power of two and divides per nonconstant term before signed copies. B08 shifts each candidate by the selected subset size. The work bound budgets per-axis input scans, packed sorting and coalescence, and six raw-width scalar allowances per candidate. Candidate storage, two index buffers, and scalar scratch coexist. See symbolic probe (`src/specialists/algebra/symbolic_module.c`) and Walsh conversion (`src/specialists/algebra/s24_walsh.c`). |
| `B09.boolean.cp.v1` | Produce one CP row per monomial, with two local entries per axis or one scalar entry when there are no axes. Only one coefficient slot per row carries an input coefficient. Other entries are Boolean constants represented in the output domain. For `C=terms*max(1,2*n)`, the probe uses `(C+1)*U(d,B)+payload_bytes` and includes both the temporary factor array and retained CP in its live allowance. See symbolic probe (`src/specialists/algebra/symbolic_module.c`). |
| `B10.separable.cp.v1` | Admit 32 work units and retain the existing CP handle after one unit. There is no traversal of the factors and no new retained payload. See separable field routes (`src/specialists/fields/grid_module.c`). |
| `B11.grid.kronecker.v1` | For `n` axes, dense axis block cell bound `D`, sum of lengths `s` and maximum taps `t`, the probe allows `n*D+s*t` base operations plus cell and axis initialization. The resulting work is `4*(n*D+s*t+n*D+n)*U(d,B)` plus output retention, scratch and the fixed 1024 margin. Every tap can coincide at a periodic offset, so width must cover a full sum of taps. See grid probe (`src/specialists/fields/grid_module.c`) and [field tariffs](field-tariffs.md). |

For B05 and B06, if there is one physical core a rational sum can use
all `terms` denominators simultaneously. The width is at most
`terms*input_bits+ceil(log2(terms))` in that branch, or just the input
width with the summation carry for integers. Multiple-core conversion
places coefficients directly without a rational sum. The interval
width stays fixed. The [tensor bounds](tensor-work-bounds.md) and
[algebra tariffs](algebra-tariffs.md) provide the shared arithmetic
and storage accounting used by these bridges.

## Core vector registrations

All three registrations are in core vector (`src/core/vector.c`).
Let `L` be length, `B_0` and `B_1` the coefficient widths, and `R`
the scalar output retention.

- `mesh.vector.entry.v1` validates the index and returns one scalar
  from the borrowed payload. It needs one scalar header and, for
  exact formats, one native number cell and a coefficient copy.
  The probe uses `R+256` work and `R` live bytes. The variable work
  of copying limbs grows linearly with width and is covered by the
  scalar's retained limb-byte allowance.
- `mesh.vector.sum.v1` makes at most `L` additions and returns one
  scalar. For integers the width is at most
  `B_0+ceil(log2(L))`, with a lower bound of one bit. For Q the
  lifted sum width is at most `L*B_0+ceil(log2(L))`. This covers
  any prefix as well as the final result.
- `mesh.vector.contract.v1` requires equal lengths and equal
  coordinate labels. It makes at most `L` label comparisons,
  `L` products and `L` additions. Use `B_0+B_1` in place
  of `B_0` in the width estimate for sum. Interval reductions
  use width 64. Empty reductions use the initialized zero.
- Each reduction's work admits
  `(k*L+2)*U(d,B)+L+R`, with `k=1` for sum or `k=2` for
  contraction. Live storage is `R+S(d,B)` plus heap limbs for
  up to three temporary numbers. The old partial sum, current
  product, and next sum may coexist. Native output emission is a
  separate shared charge.

## Proof limits

- The encoded route formulas cover metered work. The common fixed
  1536-unit bridge budget and 2048-byte live margin are engineering
  envelopes. This note does not enumerate every ABI-dependent
  header and callback wrapper size or prove the limits for arbitrary
  ABI configurations. The v2 and v1 code paths differ.
- B02, B03, and the tensor conversion paths contain structural loops
  or memory copies whose costs are represented by enclosing bounds
  and shared initialization tariffs. The bounds do not imply a
  separate debit for every initialization or traversal instruction.
- The symbolic conversion proof relies on checked candidate capacity,
  raw-width accounting through collision merges, and shared numeric
  and packed-sort bounds. A fixture matching the recount cannot
  replace those obligations at maximum support size.
- Core vector live and copy bounds rely on scalar metadata bounding
  both numerator and denominator and on the shared scalar allocator
  and reduction contracts. This note covers the registered operations,
  and excludes unrelated core exports and standalone callback use.
- These derivations and fixture tariffs provide different evidence.
  Fixture coverage does not establish all success and early-error
  paths at every admissible shape, coefficient width or budget.
