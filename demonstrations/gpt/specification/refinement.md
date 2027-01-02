# G5-P2 · M16 · Certifying ambiguous learned stores

[F30](product.md) · [G5 mathematics, M13](mathematics.md) · [O22](operations.md) · [Retained schedules](schedules.md) · [C](../reference/refine.c) · [Lean](../formal/GPT/Refinement.lean)

## One scalar from one revision

Given the current checkpoint and the exact host inputs to a public Mesh
tile, which binary32 number should the next model step consume? Use
nearest, ties to even, and canonical positive zero. Return the result
exactly widened to binary64. Keep the original interval for the signed
error bound, including when the answer required further work.

* **Score.** For a query at position $t$ and any key at $s\le t$, use the
  64 post-`tanh` binary64 entries of each, all in $[-1,1]$. The 1,024
  weights $A_{aij}$ are binary32 exactly widened. With zero-based
  row-major indices, the conventional scalar is
  $2^{-8}\langle\bigotimes_a q_a,(\bigotimes_a A_a)\bigotimes_a k_a\rangle$.
  Its compact reevaluation uses
  $2^{-8}\prod_{a=0}^3 \sum_{i,j=0}^{15} A_{aij}q_{ai}k_{aj}$.
  Use the original key even if a transformed key is already cached.
* **Projection.** Multiply a dense row by the input $X$, with the dense
  coefficient at $(u,v,i,j)$ equal to $\sum_{r=0}^1 A_{rui}B_{rvj}$.
  For a single output $ue+v$ replay $\sum_{r,i,j} A_{rui}B_{rvj}X_{ij}$.
  The up dimensions $(a,b,c,e)$ are $(8,12,16,24)$ and the down
  dimensions are $(16,24,8,12)$. Each term occupies 416 widened
  binary32 slots, first $ca=128$ for $A$, then $eb=288$ for $B$.
  $X$ is the finite binary64 input of shape $a\times b$.
  Accumulate both terms before applying the activation or residual.

These are local rules for every affected head and map, in training,
replay and inference. The selected value enters the ordered trace.
Retained binary64 intermediates still serve the specified reverse pass.
No rounded score certificate licenses reuse after changing an operand.
An independent conventional evaluation must agree at **every** store
to qualify as a matched run under M13.

## Decision and refusal

[`refine_score` and `refine_map`](../reference/refine.h) require a
finite, ordered, enclosing `MeshInterval` for the same operands. The
caller obtains it via [the public tiles](../reference/tiles.c).
[`compact_row`](../reference/ensemble.c) calls `score_box` to divide
the score endpoints by 256. Multiplication back by 256 is exact for
these quotients. If it fails to recover an endpoint, move the quotient
one binary64 neighbour outward. A nearest quotient cannot be farther
from the true quotient than that neighbour, so this also encloses a
quotient rounded to zero. Map intervals are already in store units.

1. **Direct.** If both endpoints are in $[-\mathrm{FLT\_MAX},
   \mathrm{FLT\_MAX}]$ and round to the same binary32 value, return it.
   The caller supplies valid inputs and their enclosure. This fast
   test does not rescan the weights or diagnose a stale certificate.
2. **Wider.** Otherwise, `replay` checks the operands of this scalar
   and evaluates the triples in the displayed order in `long double`.
   A pair of binary32 weights multiplies exactly. For a score, bracket
   $Aq$ by adjacent representable values on either side of the rounded
   product. Multiply the interval by the last operand, exchanging
   endpoints for a negative operand. Take one outward neighbour after
   each endpoint multiplication and each partial addition. For scores,
   start at $1/256$, multiply by each of the four sum intervals, and
   widen the extrema of all four corner products. Intersect the result
   with the original box. Reject an empty intersection. Test this
   intersection directly for one binary32 cell without a binary64
   intermediate cast.
3. **Exact.** If still ambiguous, reevaluate just this scalar as a signed
   integer with a shared power-of-two denominator. Check it against
   the original endpoints clipped to the admitted finite range, using
   integer comparisons. Round once by the rule below.

A malformed request or box, an invalid replay operand, a nonfinite
bound, inconsistent certificates, an exact result outside the admitted
range or a capacity failure returns `NAN`. The witness checks finiteness
before a store can be consumed. It cannot continue using a nominal value
on failure. The direct and wider checks rely on enclosing arithmetic,
never on an empirical error tolerance. If $[l,u]$ was the supplied box,
$x$ the exact scalar and $y$ the result, $l-y\le x-y\le u-y$.

## Integer certificate

Write a nonzero input as $m\,2^{e-p}$, with signed $p$-bit integer $m$
from `frexp` and exact `ldexp`. Store $m\,2^{s+e-p}$ with $s=172$
for $p=24$ or $s=1126$ for $p=53$. The least subnormal has $e=-148$
or $-1073$ respectively, so shifts are nonnegative. Zero has numerator
zero. Equal-scale sums retain the scale and products add scales.

* Each score axis has scale $172+2(1126)=2424$. Its numerator in
  magnitude is at most $256(2^{300}-1)2^{2252}<2^{2560}$. Each prefix
  fits 80 radix-$2^{32}$ words. The four-axis product fits 320 words.
  Include the division by 256 in the final scale $4(2424)+8=9704$.
* Both maps have scale $2(172)+1126=1470$. Every partial magnitude is
  bounded by $768(2^{300}-1)^2(2^{2150}-1)<2^{2784}$.
  Endpoint comparisons need at most $9704+128$ bits after clipping.
* `multiply` uses schoolbook unsigned products. One word product plus
  the prior digit and carry is at most $(2^{32}-1)^2+2(2^{32}-1)
  =2^{64}-1$. Opposite signs subtract the smaller magnitude with borrow.
  A zero magnitude resets the sign.

For magnitude $N$ at final scale $s$, discard
$k=\max(s-149,\lfloor\log_2 N\rfloor-23)$ bits, using $s-149$
for zero. Let $d=2^k$, $q=\lfloor N/d\rfloor$ and $r=N\bmod d$.
Increment $q$ when $2r>d$ or when $2r=d$ and $q$ is odd. The guard
bit tests the half-step and any lower set bit distinguishes a larger
remainder. Restore sign and scale. The increment can cross the smallest
normal or a binade boundary. The kept integer is at most $2^{24}$.
The resulting binary32 value is exactly representable in binary64.
Clipping the admissible **input** to this rounding rule excludes
magnitudes beyond `FLT_MAX` even if rounding would return a finite value.

## Proof and executable correspondence

All unqualified theorem names below are in [`GPT.Refinement`](../formal/GPT/Refinement.lean).
Its dependency is [`GPT.Retained`](../formal/GPT/Retained.lean), importing
[`GPT.Numerics`](../formal/GPT/Numerics.lean) and
[`GPT.TensorHead`](../formal/GPT/TensorHead.lean).

| Obligation | Lean declarations and premises | C operation |
| --- | --- | --- |
| Choice, local error, disjoint refusal | `selected` uses `GPT.Numerics.certify`, enclosing boxes, monotone store, in-range exact value. `disjoint` covers empty intersection after direct ambiguity | `select_store`, `cell` |
| Score scaling | `scale_box` uses nearest binary64 quotients and exact multiplication back. A mismatch allows one outward neighbour on that side | `score_box` |
| Outward reevaluation | `triple`, `GPT.Retained.replay_sound`, `wide_score` use primitive outward inequalities and `GPT.Numerics.corners` | `replay`, `compact_row` |
| Construction and exact algebra | `units`, `shifted`, `encoded`, `product`, `total`, `axes`. `expanded` at $(4,16,172,1126)$ and `structured` at the two shapes above reduce to `GPT.Tensor.score_eq`, `term_eq` and `ffn_eq` | `encode`, `term`, `exact` |
| Capacity and digit arithmetic | `encoding`, `sum_bound`, `prod_bound`, `capacity`, `carry`, `borrow` under the input bounds above | `multiply`, `accumulate`, `compare` |
| Rounding | `spacing` and `neighbours` bracket all representable magnitudes, including the next binade. `guard_sticky`, `nearest` and `signed_nearest` prove the minimum distance and tie parity. `max_finite` and `finite` bound the selected answer | `bit`, `store` |
| Witnesses and resource bounds | `examples`, `costs`, `word_work` | `refine_checks`, `refine_counts` |

Lean proves the rational and integer mathematics. The C correspondence
trusts the public enclosure, source indexing, limb loops, IEEE binary
arithmetic with gradual underflow, nearest-even endpoint conversions,
`frexp`, `ldexp` and adjacent-value functions. Compile without fast math
or contraction. The reference checks the rounding mode and requires at
least 64 bits of `long double` precision and the declared extended
exponent range. It does not certify the computation of `tanh` or a
different processor's math library. Shared input bits and identical
subsequent operations give the M13 induction via `GPT.Numerics.zero_drift`.

**Worked checks.** In `refine_checks` a box with endpoints
$\pm 2^{-1074}$ still encloses both signs after scaling. A reversed
box is rejected before division. The four active weights are 4
and the corresponding query and key entries are 1. The score is 1.
Adding $2^{-22}$ to the first axis sum gives $1+2^{-24}$, tying down
to 1. Adding $3\cdot2^{-22}$ instead ties up to $1+2^{-22}$.
An extra $4\cdot2^{-1074}$ in the first sum breaks the first tie
upward by a detectable sticky bit. The fixture checks actual branch
counts, a negative score, a 320-word product outside range, both map
layouts, zero, subnormals, promotion to the smallest normal and
cancellation of opposite `DBL_MAX` terms. A forged positive interval
overlapping the cancellation's wider box fails the exact check.
Counters are restored after these host checks.

[`check_refinement`](../reference/practice.c) then obtains live public
intervals at $1+2^{-24}$ for the score and both map directions. Each map
uses two terms contributing 1 and $2^{-24}$ to the first output.
It requires all three original boxes to straddle, one exact call per
route, and all three stores to equal 1. The paired runs consume
exported boxes in `compact_row` and `project`.

## C09 · Additional work and storage

A successful call has one final outcome per route. For each row below
multiply the wider columns by `wider + exact` and the integer columns
by `exact`. Count `direct` only in the common endpoint check. Charge each score two
divisions, two multiplications back and up to two adjacent-value steps
for scaling.
`refused` records a failed call on a known route. A refusal can cost
the entire replay. Charge repeated occurrences, including recomputation.

| Scalar | Triples | Wide products | Wide adds | `nextafterl` | Integer products | Integer adds | Encodes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Score | 1,024 | 3,088 | 2,048 | 6,152 | 2,051 | 1,024 | 3,074 |
| Up | 192 | 576 | 384 | 768 | 384 | 192 | 578 |
| Down | 768 | 2,304 | 1,536 | 3,072 | 1,536 | 768 | 2,306 |

For $m$ triples and $h=4$ score axes or $h=0$ for maps, wider arithmetic
evaluates $3m+4h$ products and $2m$ additions at source level. The
compiler can share identical endpoint expressions. Add operand checks,
six extrema comparisons per outer product, intersection and another
cell test. Exact arithmetic uses $2m+\max(h-1,0)$ products, $m$
signed additions and $3m+2$ encodings including the endpoints. With
$L=320$ words, each product visits at most $L^2$ word pairs. Clearing,
normalization, signed addition, comparisons and encoding each cost
$O(L)$ word visits. Rounding can inspect $32L$ bits.

The serial path borrows all input arrays and creates no heap object.
On the reference ABI, seven simultaneous signed integers have
$7(320+2)4=9,016$ bytes of payload including sign and length. The
three sets of four 64-bit counters occupy 96 bytes. Also charge the
caller-owned box, one binary64 output, scalar locals, and compiler
stack frames. The wider pass streams triples with two interval
accumulators. It ends before the integer pass. No per-edge array of
integers persists. The full retained tapes and temporary Mesh export
remain charged to the caller.

These costs add to the scheduled path. The conventional comparison
already pays for explicit feature lifts or dense row evaluation and
needs either the full paired trace or independent enclosure under M13.
An ambiguous projection can cost more than a direct dense row, and
frequent integer reevaluation can exhaust any arithmetic advantage.
This certificate establishes store equality. It supplies no timing gain.
