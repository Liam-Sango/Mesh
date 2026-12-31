# G1 mathematical specification

[Product](product.md) · [Operations](operations.md) · [Proofs](proofs.md) · [Routes](specialists.md) · [Verification](verification.md)

The task is to evolve a sampled scalar field, compute diagnostics at
selected times and read spatial observations without first expanding the
whole volume. The primary scientific example is diffusion of excess
temperature relative to a fixed ambient value. The same operators apply
to a signed, dimensionless scalar field. This is a discrete model.

## M01 — Coordinates, input and meaning

There are $a,b,c>0$ sample centers on axes $x,y,z$ with fixed IDs
10, 20, 30, in that order. Use zero-based indices $i,j,k$ in the
half-open ranges. The dense address is $(ib+j)c+k$. Define
$N=abc$, $S=a+b+c$, $R>0$ supplied terms, $P=RS$ coefficients.
Let $h_x,h_y,h_z>0$ be spacings in metres and $o$ the position of
sample $(0,0,0)$. Physical coordinates are $o+(ih_x,jh_y,kh_z)$.
For thermal data, a sample is a cell value in kelvins above ambient.

For a generated triangular plume of radius $d>0$ cells, use the axis
profile $\max(0,1-|i-i_0|/d)$ on the stored centers. Clip at the
grid edge, even for a periodic evolution. Multiply the x profile by
the signed amplitude once. The independent T19 case takes $d=2$.

The input is a canonical polyadic (CP) list of triples of one-dimensional
tables. For a term $q$ write its factors as $u_q,v_q,w_q$.

$$
D(r)_{ijk}=\sum_{q=0}^{R-1}u_q(i)v_q(j)w_q(k).
$$

One factor carries the field unit and the other two are dimensionless.
There is no implicit normalization or separate weight. Within term $q$
the bases are $qS,qS+a,qS+a+b$. For a validated array these disjoint
ranges exhaust $[0,P)$. Restricting them to the respective finite
index types constructs the three functions in `Volume.Term`.
The supplied factors define the input. A dense baseline expands exactly
these factors. No decomposition of arbitrary dense data is assumed.

A point source of amplitude $A$ at $(i_0,j_0,k_0)$ is one product of
three indicators, with $A$ on the first. A separable plume can instead
use three sampled profiles. Overlap means addition, including cancellation
for signed inputs. $R$ counts terms, not the minimum possible tensor rank.

## M02 — Finite rows and filtering

A row is an ordered list of pairs (input index, weight). Its value on
a factor is the sum of the weighted entries. Repeated indices contribute
repeatedly. An empty row gives zero. A convolution tap of offset $s$
at output $j$ reads **$j-s$**. For a length $n$ axis use one of

- **Zero**. Omit the tap when $j-s$ lies outside $[0,n)$. Do not
  renormalize. The exterior has zero excess temperature.
- **Periodic**. Read the unique residue $(j-s)\bmod n$ in $[0,n)$.
  At $n=1$ or $2$ distinct taps can hit the same entry.

Use one boundary mode for the three axes in a pass. An identity row
picks one entry with weight one. Row operators $A,B,C$ may differ by
axis. Suppressing the output indices, the direct calculation is

$$
F(U)=\sum_{(i,p)\in A}p
      \sum_{(j,q)\in B}q
      \sum_{(k,s)\in C}s\,U_{ijk}.
$$

The practical dense algorithm applies the inner axis first and uses
intermediate arrays or streamed slabs. The compact algorithm takes three
sets of row products independently on each term. By distributivity, on
a single product the result is $(Au)(Bv)(Cw)$. Additivity extends this
identity to every finite term list, including signed data.

## M03 — State evolution

Write $L$ for the transformation that maps every term to $(Au,Bv,Cw)$.
M02 gives $D(Lr)=F(D(r))$ at every coordinate. Rows for an evolution
step have the same output and input axis sets. Therefore every new term
has the required type for the next step. Folding the equality over any
finite ordered list proves it for the complete history. The number of
terms is unchanged. Two branches may read the same state. Appending
steps to a retained immutable state agrees with replay of the combined
history. This identity concerns the mathematical state, not plan validity.

### Preservation through a job

Fix the validated M01 input, units, geometry, boundary, diffusivity and
any supplied heat capacity, ordered expanded passes, heat labels and
ordered query list. At prefix $t$ relate
the dense state $U_t$ to the stored list $r_t$ when both have this same
history and position, $r_t$ has the original $R$ terms on the original
axes, and $U_t=D(r_t)$ **at every coordinate**. Entry uses the supplied
list and its expansion. The step equality above and length preservation
establish the relation at every prefix, including zero passes.

For each legal query take its prefix, then apply M04 or the M05 branches
without committing a pass. Equality for each read gives equality of the
ordered sequence, including repeated queries, with identical coordinates,
units and multiplicities. Replay reuses the same input and prefix. After
a failed action the last complete prefix still applies. Refusals and
partial output never satisfy a requested observation. Validation, clocks,
serialization and rollback are host obligations checked by T08–T12 and T18.

### Thermal step

For one heat step $H$, use offsets $(-1,0,1)$ and weights
$(1/4,1/2,1/4)$ on each axis. Equivalently, each directional pass is
$I+\frac14\Delta_{\rm index}$ with second difference $[1,-2,1]$.
Their product is the specified step. It includes mixed differences and
differs from one simultaneous seven-point Euler step. For a cubic grid
with spacing $h$ and constant positive diffusivity $\kappa$ in m²/s,
label step $t$ by elapsed time $t h^2/(4\kappa)$ seconds. On unequal
spacings report steps only. Generic filtering does not advance thermal
time. Track a separate derivation if filters are mixed with heat steps.

For $0\le U\le M$, each row has nonnegative weights summing to at most
one. Its output lies in $[0,M]$ by monotonicity and the bound on the
weighted constant. Applying this three times and inducting over the
steps gives the discrete maximum principle. It also bounds perturbations
in the maximum norm by applying the triangle inequality to each row.
This stability statement does not certify a continuum PDE solution,
a particular material, or a discretization error.

On periodic axes each neighbor shift is a cyclic permutation. The
weighted sum of the three shifted totals is the original total because
the weights sum to one. This holds per factor, so the product of its
axis sums is unchanged per term. By addition and induction the global
sum and cell-volume integral are conserved for every number of heat
steps. Zero padding has no such guarantee. An impulse next to a face
loses part of its weight to the exterior.

The smoothing preset uses the same binomial row. Repeating it gives
a discrete Gaussian-like blur. A user may supply sampled Gaussian
weights or other finite rational taps. The declared finite table is
authoritative. Apply the maximum principle only when the row conditions
hold. A derivative is not a smoothing row.

## M04 — Observations and reductions

After any history, contract the factors with observation rows and sum
their products over terms. M02 gives the same result as observing the
dense field. Each observation has its own output extent.

| Observation | Rows or calculation |
| --- | --- |
| Point, rectangular region, cross-section | Pick one coordinate per axis per output. For a section fix one coordinate and preserve order on the other two. Emit the requested rectangle with the last axis fastest. |
| Depth projection | Sum in $z$. For each term let $s_q=\sum_k w_q(k)$. Store $(s_q u_q,v_q)$, then tile the plane. The first surviving factor carries the scale. A physical line integral multiplies the result by $h_z$. |
| Sum and integral | $T=\sum_q(\sum_i u_q(i))(\sum_j v_q(j))(\sum_k w_q(k))$. The cell-volume integral is $h_xh_yh_z T$. An integral of temperature has units K m³. A separate energy observation requires volumetric heat capacity. |
| Interpolation | For index coordinate $l+\theta$ with integer $l=\lfloor l+\theta\rfloor$ and $0\le\theta<1$, weight $l,l+1$ by $1-\theta,\theta$ using the same boundary. Take the product over three axes. The midpoint fixture uses offsets $-1,0$ with equal weights. |
| Resampling | For a requested uniform grid of sample centers, map each physical coordinate back to a fractional index using $(p_d-o_d)/h_d$ and apply the preceding rows. Stream the observations. No claim of conserved mass under resampling. |

A projected tile agrees because $(s_q u_q(i))v_q(j)=u_q(i)v_q(j)s_q$.
It retains $R$ terms with $R(a+b)$ coefficients. A bounded region sum
uses unit weights over each selected index range. A host summing an
explicit region must charge for the emitted cells.

### Energy above ambient

For a uniform material with volumetric heat capacity $C>0$ in J/(m³ K),
the signed excess energy in an index box $B$ is

$$
E_B=C h_x h_y h_z \sum_{(i,j,k)\in B} T_{ijk}.
$$

Here $T_{ijk}$ is the cell's excess temperature in K. The constant
factor distributes over the sum. Hence M04 can contract the profiles
first and scale a single total. The same calculation covers the whole
grid. Periodic heat steps preserve the whole-grid energy by M03.
A subregion can gain or lose energy through its faces. Zero exterior
can also change the whole-grid energy. A negative result denotes a
deficit relative to ambient.

Hold material properties fixed within each job. Changing $C$ scales
the observation. Changing diffusivity changes the duration of a preset
step on a cubic grid. At a fixed physical time compare the appropriate
numbers of steps, recording both counts. Never infer heat capacity
from diffusivity. Only accept energy at the initial state or following
heat steps alone. This model assumes constant material properties.

## M05 — Derivative branches

From the same state, for each axis $d$ use identity rows elsewhere.
For offsets $(-1,0,1)$ the first derivative has weights
$(1,0,-1)/(2h_d)$ and second derivative $(1,-2,1)/h_d^2$.
This sign follows from $j-s$. The first three branches form the
gradient in K/m. Add the three second differences at the requested
points to get the Laplacian in K/m². Exterior samples follow M02,
including at the boundary. Do not use a product of second differences.

M03 applies separately to each path. Summing observations of those paths
gives the observation of the operator sum by linearity. Run branches
serially and accumulate the requested tile. Concatenating the three CP
lists would require up to $3R$ terms. Repeatedly applying general sums
of operators is outside the rank-preserving evolution contract.

## M06 — Guarantees and limits

Lean uses exact rational arithmetic. Finite binary inputs denote rationals.
Exact Q observations must agree as rational values. In the enclosed path,
the input intervals must contain the intended values. Each operation must
return a valid enclosure and the final widths must satisfy the declared
observation tolerance. The interval implementation and C arithmetic are
separate trust boundaries. See [the numerical tests](verification.md).
Fitting, truncation, coarsening the grid or omitting a requested read
changes the job and cannot qualify.

For a perturbed field with maximum error $e_t$, let $B_t$ be the product
of the largest absolute row sums on the three axes. Each weighted sum
amplifies the previous error by at most its absolute row sum. If an
additional local error is bounded by $\delta_t$, then
$e_{t+1}\le B_t e_t+\delta_t$. Heat has $B_t\le1$. Projection may
amplify error by $c$, a total by $N$, and a second difference by
$4/h_d^2$. More precisely, let $e_0$ bound construction error in the
decoded field and $\delta_t$ bound the maximum difference between a
computed step and the exact step on that computed input. Include errors
in weights and all conversions. Repeated substitution gives

$$
e_t\le e_0\prod_{j=0}^{t-1}B_j+
\sum_{i=0}^{t-1}\delta_i\prod_{j=i+1}^{t-1}B_j .
$$

Empty products equal one. Through any supported history a read with
absolute row norm $L$ and additional error $\eta$ has error at most
$L e_t+\eta$ by the same argument. Add component bounds for sums,
including the Laplacian, and account for physical scaling and export.
For energy, scale the sum error by $C h_x h_y h_z$ and include rounding
of the scale and product. Enclose every multiplication on the interval
path, including for negative temperatures.
This estimate is conditional on those local bounds. In the interval
path, correct outward rounding at entry and at each primitive encloses
the exact expression by induction. Containment and final width give
an a posteriori bound even after cancellation. No universal binary64
roundoff or width limit follows. T19 checks reference outputs independently.
T16 repeats this at the application boundary.

For the finite dyadic input envelope in the [architecture](architecture.md),
form index decisions in exact arithmetic. Express source and target
coordinates in $2^{-16}$ m integer ticks. Subtract the source origin
after forming target origin plus index times stride. A token contributes
at most $2^{40}$ ticks in magnitude, so the signed numerator magnitude
is at most $(8191+2)2^{40}<2^{54}$, and the positive denominator is
at most $2^{40}$. Euclidean quotient and remainder give the lower
index and exact fractional weight. Map both integer neighbors before
rounding any weights. For a non-dyadic weight enclose the ratio of
remainder and denominator by outward division, then enclose its complement.
The remainder and denominator here are exactly representable in binary64.
Use exact rational arithmetic or outward interval operations for other
derived constants, including reciprocal spacing and time labels.
For a positive divisor interval use the reciprocal of the upper
endpoint for the lower bound and conversely, rounding outward. Reject
a divisor enclosure containing zero or a nonfinite result. M06's
expression proof starts from these enclosed leaves. T19's two resampling grids
use exact dyadic coordinate arithmetic and weights. Its additional seam
probe uses the integer remainder rule and outward division for 1/3.

## M07 — Cost model

The [operation ledger](operations.md) gives comparative counts at the
executed dimensions for construction, each observation, the complete
T04 arithmetic schedule and the cases with extra reconstruction work.

Count scalar slots before assigning byte widths. For tap lengths
$k_x,k_y,k_z$ the following schedules visit at most these many weighted
entries per pass, counting a padded tap as a slot.

| Schedule | Tap slots per pass | Main state |
| --- | --- | --- |
| Direct expanded stencil | $N k_x k_y k_z$ | $N$ input and $N$ result |
| Conventional separable dense sweeps | $N(k_x+k_y+k_z)$ | Two reusable $N$ banks for out-of-place sweeps |
| Factored sweeps, native or Mesh | $R(ak_x+bk_y+ck_z)$ | $P$ per full bank |

Each row slot in the model contributes one multiply and one addition
starting at zero. A direct input expansion separately takes two products
and an addition per term per cell. For $t$ identical tap lengths multiply
the per-pass expression by $t$. For varying lengths sum the passes.
An explicit tile of $m$ entries needs $O(Rm)$ scalar work and $m$
outputs. A depth projection uses $O(P)$ work before any plane tile.
A total also takes $O(P)$ work. Full output has an unavoidable $N$
writes even for one term. The full box visits $(i,j,k)$ in M01 address
order. Tiling with at most $m$ live values changes the space for a tile,
while $N$ values still cross the output boundary. For one scalar channel
this is $8N$ bytes for packed binary64 or $16N$ for pairs of binary64
endpoints. The actual CSV byte count includes coordinates, labels and
the chosen numeric encoding. Charge reconstruction, copies, formatting
and all writes on each backend. Time and work units are measured separately.

For the fixed heat kernel an integer factor of magnitude at most $A$
after $t$ passes can be written with denominator $4^t$ and numerator
magnitude at most $A4^t$. A three-factor cell then has denominator
$64^t$ and numerator magnitude at most $RA^3 64^t$ before reduction.
A total adds a factor $N$ to this bound. General rational taps and mixed
denominators require new width estimates. Count actual limbs, temporary
products and reduction costs in exact runs.

### Live arrays in the public route

At the pinned revision let $Q=R(a+b)$ for a depth projection. The
two-bank state transition is a logical count, not Mesh's allocation peak.

- S48 holds the input, a full temporary and the published copy during
  filtering, or $3P$ coefficient slots. Add $P$ for each additional
  distinct retained volume. A wrapper or a retained alias adds no second
  coefficient array. Count its handle and metadata separately.
- S49 projection overlaps the source with temporary and published plane
  factors, or $P+2Q$. The reference holds the first evolved state while
  observing a branch, adding another $P$ on that path.
- During tile output retain the source, projected field and any other
  live branch state, then count tile storage, labels, scratch, copied
  output and scalar extraction. Import can overlap the host descriptors
  with the Mesh copy. Include kernel descriptors, metadata, factor IDs,
  plan storage, allocated limbs and allocator overhead where present.

Take the maximum over simultaneous allocations. The named array counts
do not bound the process. Check process and context peaks independently.

### Worked scale and counterexample

For $a=b=c=2048$ and $R=3$, $N=8,589,934,592$ and $P=18,432$.
The exact ratio $N/P=4,194,304/9$ is about 466,034. Equal eight-byte
payloads give 64 GiB and 144 KiB. The large C check uses intervals,
not an eight-byte Mesh coefficient. For 4096³ and 8192³, $P$ is 36,864
and 73,728 respectively. At eight bytes per entry the corresponding
payloads are 512 GiB versus 288 KiB and 4 TiB versus 576 KiB.
The coefficient count grows linearly with side length at fixed $R$.
For two three-tap heat steps, the dense sweep model visits $18N$
tap slots and the compact model visits $6P$. These are derived counts
for evolution alone. T04 records the measured context peaks.

The small mixed case has $N=60$
and $P=36$. At $R=6$ on that grid, $P=72>N$ even before overhead.
Neither compact input nor speedup is guaranteed for arbitrary data.

### When separation fails

High stored cost alone does not imply a field cannot be represented.
Instead take an $n\times n\times 1$ array with $U_{ij0}=1$ for $i=j$
and zero elsewhere. Each column of any $R$-term representation is in
the span of its $R$ x profiles. The $n$ distinct unit columns are
linearly independent, so $R\ge n$. A matching construction uses term
$q$ with x and y indicators at $q$ and z factor one. At $n=2$ a
single term would force the two diagonal products to agree, yet $1\ne0$.
T05 checks that rank refusal and the complete two-term answer. At
$n=513$ the field lies outside the 512-term job envelope. T17 must
refuse it. Dropping the last term already changes $(512,512,0)$ from
one to zero at input. Import tests the supplied count, without inferring
minimum rank from a failed call.

## Worked two-cell boundary case

Take a unit impulse at the origin of a $2\times2\times2$ cube. In the
periodic case both neighbors of coordinate 1 wrap to 0. The axis weight
is $1/2$ and the opposite corner receives $1/8$. With zero padding only
one neighbor contributes, giving $1/64$. This distinguishes the boundary
rules even when two tap positions alias. The [Lean witness](../formal/Volume/Example.lean)
and [dense oracle](../reference/dense.c) check both conventions.
