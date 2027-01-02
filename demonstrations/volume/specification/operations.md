# Volume operation inventory

[Requirements](product.md) · [Mathematics](mathematics.md) · [Proofs](proofs.md) · [Public pins and host steps](specialists.md) · [Record](record.md)

**Author checks passed for O01–O12.** The [axiom audit](evidence/axioms.txt)
and [C output](evidence/check.txt) are E15–E17. These decisions concern
the specified mathematics and fixed reference cases. See the [record](record.md) for review scope.
Production delivery and comparative measurements remain separate. The mandatory G1 reduction is the O01 input ratio for T04.
O02 and O12 count evolution and outputs separately.

## Required behavior

| Functional IDs | Mathematical operations | Engineering and application tests |
| --- | --- | --- |
| F01 | O01–O07, O11–O12 | Offline driver and display T06–07 |
| F02 | O01, O11–O12 | Loading and persistence T07–08, T12, T15, T17 |
| F03 | O02–O04, O07, O11 | Step selection, restart T07–08, T11, T18 |
| F04 | O02–O03, O11 | File validation T08, T12, T15 |
| F05 | O04, O11–O12 | Query and stream limits T07, T10, T12, T17 |
| F06 | O08–O09, O11 | Physical diagnostics and reuse T09, T11, T16 |
| F07 | O05–O06, O11 | Reports and export T07, T10 |
| F08 | O04, O10–O11 | Target grids and precision T10, T16 |
| F09 | O03–O04, O11–O12 | File replay and previews T11–12, T15, T17 |
| F10 | O01–O12 | Comparison driver, attribution and timed trials T06, T14, T16 |
| F11 | O01, O11–O12 | Limits, workers and reports T07, T12, T14, T17 |
| F12–F13 | Engineering only | Embedding, builds and distribution T06, T12–13, T15 |
| F14 | O03, O06–O07, O11 | Metadata and restart T07, T11, T16, T18 |

## From construction to checked result

Names below refer to `Volume.` declarations in the [proof index](proofs.md).
Use [check.c](../reference/check.c) for T02–T05, [physical.c](../reference/physical.c)
for T19 and [dense.c](../reference/dense.c) for the independent small
oracle. Route IDs expand to exact public requests in [specialists](specialists.md).
All rows require the same validated geometry, job prefix, boundary,
precision and order on both paths. See [verification](verification.md)
for the fixed inputs, adverse cases, check counts and evidence scope.

| ID | Construction and result | Proof and executable correspondence |
| --- | --- | --- |
| O01 · M01 | Generate signed point or clipped tent factors or take supplied profiles. Validate positive extents, term count and layout. Expand into the full dense field or use R01. | `entry`, `source_sum`, `amplitude`, `admissibility_examples`. T02–04 `source` versus `expand` or analytic impulses. T19 `plumes` versus explicitly clipped 3-D `plume_field`. O12 covers refusal. |
| O02 · M02 | Distinct signed offsets per axis, 1–31 finite weights each. Form direct neighborhoods or R02 → R03/R04 separable convolution. Preserve zero omissions and periodic aliases. | `valid_offsets`, `stencil_value`, `dense_outer`, `step_correct`. T19 `custom` tests a signed shift pair, tabulated five-tap blur and identity both on the input and on H. `custom_direct` checks all 60 cells each time. `offset_table` rejects duplicates and overflow. |
| O03 · M03 | Heat H is three binomial sweeps. Advance at fixed rank, reuse immutable prefixes, replay initial factors and append passes. Read every prefix requested, including zero. | `pipeline`, `rank_bound`, `resume`, `trace`, `diffusion`, `periodic_total`. T02–04 `filter`, `run`, `observe` and T19 `clocks` against `direct` or impulse responses. Zero and periodic T02 corners differ. H² and independent branches use a retained H state in the small tests. |
| O04 · M04 | Select points, rectangular windows, sections or the full grid. Index the dense array directly or take R06 → R08 → R09, skipping R06 on the original CP. Last surviving coordinate fastest. | `point_value`, `tile`, `full_output`. T03 `window` checks each of 60 cells on each state. T19 `sections` checks all three orientations (20, 15, 12 values) by independently scanning dense indices. T04 probes include empty regions. |
| O05 · M04 | Sum z over each requested xy coordinate or R06 → R07 → R08 → R09. Report the sum and multiply by positive h_z for the line integral. | `project_correct`, `projected_tile`, `project_terms`, `line_integral`. T03–04 projections, T19 `projection` on a nonzero-origin 2 × 3 window versus six direct five-cell sums with factor four. |
| O06 · M04 | Sum exactly the requested cells. Use R11 → R05 for the initial whole field, R05 after a pass, or R08–09 and host addition for a proper box. R12 scales the sum by the cell volume. | `total`, `tile`, `box_integral`. T19 `totals` and `regional` check initial and evolved sums and integrals against independent numerators. The initial corner sum is −27/4 K and the integral −54 K m³. |
| O07 · M03–04 | For a thermal, heat-only prefix with positive capacity scale O06 by C via R10. Label only cubic heat histories with positive diffusivity using R13. | `box_energy`, `periodic_energy`, `energy_domain`, `clock_domain`, `clock_change`. T04 `energy` checks both capacities. T19 `joules` checks −162 and −324 J initially, then the evolved region against dense data. `clocks` compares H and H² probes at equal physical time. T20 [exact.c](../reference/exact.c) feeds Q totals and corner entries into `pulse` under both boundaries, checked by `pulse_joules` and `direct`. Check bad capacity, units, mixed history, unequal spacing and zero diffusivity. |
| O08 · M05 | First and second centered differences on each axis, identities elsewhere. Use direct neighbors or six serial R04 branches on H, O04 and R12 to divide by h or h². | `physical_row`, `gradient_second`. T03 Q unit-spacing and T19 `derivatives` on (1,2,4) compare every coordinate including all faces against `direct`, 360 physical components per boundary. |
| O09 · M05 | Sum the three O08 second differences at matching positions in one tile. Keep the original state for every branch. | `laplacian`, `branches`. T19 `derivatives` compares all 60 sums with independently scaled dense second differences. |
| O10 · M04 | R14 maps a target center back to fractional index. Gather up to eight O04 values with the source exterior rule and blend. Repeat on an ordered uniform target lattice. | `physical_inverse`, `fractional_range`, `blend_row`, `aligned`, `trilinear`, `resample`. T03 midpoint R04. T19 `sample`, `resample` versus `quarter_sample` searching integer tent supports. Both boundaries include aligned, finer, coarser, negative and high exterior samples. `third_sample` checks a non-dyadic index −1/3 independently against integer-weighted neighbors. |
| O11 · M06 | Exact Q or enclosed Mesh arithmetic. R15 propagates both endpoints during host arithmetic. Compare against exact values, reject excess width and failed containment. | `dot_error`, `read_error`, `history_error`, `mul_covers`, `enclosed`, `width_error`. T02–05 `equal` checks canonical Q or interval endpoints. T19 `add`, `scale`, `within`, `verify` test cancellation, signed scales, wide and displaced intervals against exact dyadics. |
| O12 · M07 | Count extents and rank before expansion. Refuse unsupported inputs, budget failures and excessive output without substituting another field. | `diagonal_not_one`, `admissibility_examples`, `full_output`, `cubic_comparison`. T05 `check_rank` refuses then recovers all four diagonal entries. `check_limit` refuses a one-byte output budget. T19 `term_count_ok` checks 0, 512 and 513. T03 checks complete output. |

## Comparative cost ledger

Derived successful schedules, in scalar entries and operations. A tap
slot is one multiply and one add. A tile term on d surviving axes costs
d multiplies from a unity seed plus one addition in S49. Fused or
optimized implementations may do less. For d = 3 write V(m) = 4Rm,
for d = 2 write W(m) = 3Rm. Each includes constructing m explicit
values. Dense point reads require m accesses. Both write m values per
channel. Use M01's N = abc, S = a+b+c, P = RS and Q = R(a+b).
Charge the common generation once, then compare each path starting
with the same input. T19 has N = 60, P = 24, Q = 14.

| ID | Conventional schedule | Compact schedule, intermediates and comparison |
| --- | --- | --- |
| O01 | Generate or read P coefficients, then two multiplies and one add per term per cell. Retain N values. | Import P descriptors into P coefficients. No N allocation. T19 avoids 360 expansion operations. P < N exactly when R < N/S. T03 at R = 6 reverses the comparison, 72 versus 60. |
| O02 | Dense separable sweeps use N(kx+ky+kz) padded slots and two N banks. Direct oracle uses N kx ky kz neighborhoods. | R(akx+bky+ckz) slots, 3P coefficients at publication plus any other retained state. Both use the same tap tables. T19 custom 480 versus 62 padded slots per pass. For a full read add V(60) = 480 operations to compact work. No universal saving once outputs are included. |
| O03 | Each heat pass uses 9N slots. Replay repeats the prefix. | 3P slots per pass including the preset blur. Reuse costs one retained P, avoiding a replay. T19 H uses 540 versus 72 slots. Branch publication counts the common source once. |
| O04 | m accesses and writes. A streaming sink can retain only its current tile. | V(m) extra arithmetic, R scale slots, m entries and labels plus host copies. T19 sections cost 376 arithmetic operations. Full export has equal output count and additional compact reconstruction work. |
| O05 | For m depth pixels, mc additions, m multiplications for physical lines. | R(c+1+a) arithmetic for S49 projection, Rb copies and W(m) readout plus the same m physical multiplications. P+2Q publication, then P+Q and tile storage. T19 m = 6 costs 30 versus 18+36 before line scaling, a loss. Reuse the plane for more windows without a second projection. |
| O06 | B cells cost B additions, with B = N for a full sum. Use one scalar accumulator. | For the whole field R(S+3) mathematical operations, plus R unity-seed multiplies in the pinned reducer. T19 costs 32 versus 60. A proper box here costs V(B)+B, or 72 versus 8 for the corner. Both paths multiply the sum by a precomputed volume once per integral. |
| O07 | Reuse the sum or integral, then one capacity multiplication per output. One clock label costs three multiplications and one division. | Same host operations, constant extra space, no intrinsic gain. For T04 use a precombined capacity-volume factor per material. Changing only capacity reuses temperatures. Changing the number of steps requires O03. |
| O08 | Direct neighbor differences cost two reads and a subtraction for first derivatives, three reads and three arithmetic operations for second differences, per axis and point, before scaling. | In d, R(S+2n_d) padded slots for a 3-tap row and two identities, then V(m) per component. T19 six branches cost 240 slots and 2,880 reconstruction operations. Both paths scale 360 components. For m = 60 direct local diagnostics are cheaper. Serial publication requires 3P, then two P banks and tile storage. |
| O09 | Two additions per point after O08. | Same if initialized with the first result. T19 starts at zero on both paths, 180 additions per 60-value tile. Retain just one accumulator tile. No rank growth or arithmetic saving. |
| O10 | Coordinate conversion, floor and weights per point. Read g nonzero in-domain corners in all, g ≤ 8m. For a weighted sum from zero use g products and g additions. | Same host blend, plus V(g) and singleton tile overhead. T19’s two grids have m = 35, g = 88 zero or 188 periodic. The y middle sample aligns. For −1/3 add one or two corner reads, two endpoint scales by a reciprocal bound and a hull. No arithmetic saving. Both stream in target order with constant extra storage. |
| O11 | A scalar estimate takes one word. A checked dyadic numerator and shared denominator need width determined by M07. | Interval payload has two endpoints per value before metadata. Host addition costs two endpoint additions and two outward steps. Signed constant multiplication costs two products and two outward steps. A general product tests four corners. No precision-cost saving. Count limbs and conversions separately on Q. |
| O12 | Size arithmetic is constant per shape, validation reads the same input and tap tables. Full export needs N writes. | Same count checks. `offset_table` uses at most k(k−1)/2 offset comparisons per axis. No output reduction. Refusals consume work but never enter success ratios. |

### T04 at 2048³

`payload_example`, `cubic_comparison` and `capacity_counts` give the
mandatory **8,589,934,592 / 18,432 = 4,194,304 / 9 ≈ 466,034×**
input slot ratio at equal widths. Two heat passes cost **154,618,822,656
versus 110,592** padded slots, ratio 2048²/3. The input shape and
term count are the same in the executed interval case. The source,
retained H and projection publication at H² occupy 2P+2Q = 61,440
coefficient slots, greater than 3P alone. Tiles contain at most 27
values. These counts omit metadata and allocator overhead. The measured
context peak is 6,394,630 bytes.

`capacity_arithmetic` checks the following scalar ledger with common
inputs and precomputed material scales. Count no scalar arithmetic for
copying or addressing. Use two disjoint observation sets, each with
82 point reads, 28 projected pixels, one total and two energy conversions.

| Stage | Dense scalar arithmetic | Compact scalar arithmetic |
| --- | ---: | ---: |
| Expansion once | 9N | 0 |
| Two heat passes | 36N | 12P |
| Each set | 28c + N + 2 | V(82) + R(c+1+a) + W(28) + P + 4R + 2 |
| Derived sum | 403,727,040,516 | 285,130 |

Both have **222 Mesh-comparable scalar observations and four energy
outputs**, with no output saving. T04 uses analytic impulse checks at
scale. Dense figures here are derived for the declared sweeps, without
a dense allocation or timing at this size. The arithmetic model excludes
validation, indexing, metadata, copies, conversions, bit complexity and
verification. The application protocol measures those production costs
and the whole process separately. No elapsed-time ratio follows.

### O06–07 and O11 · Exact VOL1 readout · T20

Per boundary and sign, one rank-one 2³ step counts 18 padded compact tap
positions (12 in bounds with zero exterior) versus 72 for three dense sweeps or 216 for the direct oracle.
R05 contracts the three two-entry factors. R06, R08 and R09 recover
one corner. R10 parses two signed Q scalars, at most six bytes apiece,
into two integers, with one remainder, division and scaling product
per accepted scalar. Preserve the source and evolved factors through
readout plus a one-entry tile. Four material products give four
observations. The dense oracle uses eight entries of each of two 60-cell buffers and applies
eight products, eight additions and a corner product per material.
Both could share an already summed box and scale at equal cost. No
speed or storage claim follows from this small precision check.
