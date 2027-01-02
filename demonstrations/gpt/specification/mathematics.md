# G5 · Mathematical specification

[Product](product.md) · [Operations and costs](operations.md) · [Proofs](proofs.md) · [Numerical evidence](verification.md)

## 1–2. Problem and notation

Estimate next-byte probabilities, differentiate their mean negative log
likelihood, update a learned model and generate continuation bytes. Fix
the entire causal function on every admitted prefix, including every
logit, gradients in named coordinates, optimizer state and the next draw.
The two executions may differ in representation, intermediate schedule
and whether an unavailable budget is reported. A refusal produces no
observation. Index from zero. Use row-major arrays, last coordinate
fastest, output row first for every linear map. Column vectors below
denote one token. Scalars are dimensionless except loss in natural-log
units per byte, information in bits per byte, counts, bytes and seconds.

| Symbol | Meaning and domain |
| --- | --- |
| $V,T,t,s$ | Alphabet and context limit 256 each. Current position $0\le t<T$, visible key $0\le s\le t$. For a window length $l$, write $E=l(l+1)/2$ |
| $D,F,L,H,h$ | Channels 96, hidden 384, blocks 4, heads 4, value width 24. Head order followed by channel within head |
| $B,l$ | Independent windows per update and predictions per window. Target at offset $t+1$. Normalize by $Bl$ |
| $d,n,N$ | Operator axes, local width and $N=n^d$. Training $d=4$, $n\in\{2,4,8,16\}$. Five axes only for the operator stress case |
| $i,j,u,v$ | Local matrix row and column or ordered Cartesian multi-indices as appropriate. $u_0$ most significant |
| $A_i,q_{ti},k_{si},z_{si}$ | Learned local $n$-square matrix, projected query and key after tanh, transformed key. Each vector has $n$ entries |
| $R,X,A_r,B_r$ | Feed-forward term count, input reshaped into an $a\times b$ matrix, factors $c\times a$ and $e\times b$. Rank means stored term count, no assertion of minimality |
| $\theta,P,g,\mu,\nu,j$ | Complete learned array, its active length, gradient, first and second moments, number of committed optimizer updates. Overbars denote cotangents |
| $\rho,\sigma$ | Shared score or map store and deterministic stream state. The smooth calculation uses identity for $\rho$ |

## 3–4. Conventional calculation and scale

**M01.** Encode one byte as its unsigned integer, with no padding token,
normalization, delimiter or EOF token. Validate the split before slicing.
Read $Bl+1$ bytes, offset $bl$ for batch row $b$, and move the cursor by
$Bl$ exactly once after success. Windows share a boundary byte but no
target index. Validation resets position and never consumes training
data. Check all size products before allocation. Reject missing targets.
For nonempty length $l≤256$ and batch $B>0$, first check $i<N$
for cursor $i$ and training split length $N$. Require
$B≤⌊(N-1-i)/l⌋$ before forming the product. Failure returns the
unchanged state without starting a tape. Read from the original cursor
throughout the batch. Publish the new cursor with the optimizer state.

**M02.** Initialize, in physical parameter order, successive
$\sigma'=(1664525\sigma+1013904223)\bmod 2^{32}$,
$w=\operatorname{RN}_{32}[r(2\sigma'/2^{32}-1)]$. The generator is
deterministic, with no claim of independent randomness. Draw also for
zero-radius slots. Stream for decoding starts separately at the same
seed. Token and position tables use radius .04. For each block allocate
norm gain then shift (draw at zero, set gain to one), Q,K,V,O, second
norm, up and down. Ordinary Q,K,V and up use .04, O and down .02.
Expanded first-block Q and K each have $4n+72$ rows, radius .175
in the default fixture. First $4n$ rows serve head zero. Structured
first up and down use .24 and .18 on both factors. Append final norm,
then Expanded $A$ at .125 plus a rounded identity on each axis.
All maps except normalization are bias-free. Moments, step and cursor
start at zero. The additional paired-initialization control overwrites
all common rows from Standard before the first step.

**M03.** Embed $x_t=U[\mathrm{byte}_t]+P_{\rm pos}[t]$.
For each affine norm use $\bar x=\sum_i x_i/D$,
$r=(\sum_i(x_i-\bar x)^2/D+10^{-5})^{-1/2}$, $z_i=(x_i-\bar x)r$,
$y_i=\gamma_i z_i+b_i$. Compute one normalized input per block row.
For ordinary heads project it independently into $Q_t,K_t,V_t$.
Compute $a_{ts}=Q_t^T K_s/\sqrt{24}$ only for visible positions.
For any finite nonempty score list take $m=\max a$,
$p_s=\exp(a_s-m)/\sum_j\exp(a_j-m)$. Mix $\sum_s p_s V_s$.
Concatenate the heads, project through O and add the block input to
obtain $u$. The second sublayer returns
$u+W_d\,G(W_u\,\mathrm{LN}_2(u))$ with independent parameters,
$G(x)=x(1+\tanh(c(x+.044715x^3)))/2$, $c=.7978845608028654$.
This tanh version of GELU is the specified function on both paths.

**M04.** Apply four blocks then the final norm and tied output matrix
$U$. For target $y$ evaluate the loss as $(m-a_y)+\log\sum_i\exp(a_i-m)$
on the vocabulary logits, including recomputation. Subtract the target
**before** adding the logarithm. The unshifted sum followed by target
subtraction can round to zero loss at a common offset of $2^{60}$.
Translation cancels exactly in the mathematical argument. For finite
inputs the same result follows when the shifted differences and the
target gap remain identical. A translation that erases differences
during input rounding does not satisfy that premise. Report mean $J$, $J/\log2$ and $\exp J$.
Equal logits imply probability $1/V$, loss $\log V$, 8 bits and
perplexity 256. Readout always includes all logits before sampling.
The ordinary model uses 493,248 learned coordinates. Its matrix and
attention visits, excluding elementwise work, are

$$
lVD + L[l(4D^2+2DF)+2EHh].
$$

## 5–7. Construction and operations

**M05. Expanded.** Replace only the first score function. Construct four
query vectors and four key vectors with the learned projections above
followed by elementwise tanh. Define the conventional feature vectors
$Q_t[u]=\prod_i q_{ti}[u_i]$, $K_s[v]=\prod_i k_{si}[v_i]$.
Define the conventional operator and score independently by

$$
W[u,v]=\prod_i A_i[u_i,v_i],\qquad
a_{ts}=\rho\left(\frac1{n^2}\sum_u Q_t[u]\sum_v W[u,v]K_s[v]\right).
$$

The reference builds W at $n\le8$. At $n=16$ the feature comparator
uses the identity below to form a complete transformed feature vector
per key. It also forms the complete query and uses the ordinary dot.
It charges this reuse. It never claims to time a 16 GiB matrix.
The factor route forms $z_{si}=A_i k_{si}$ once, then

$$
b_i=q_{ti}^Tz_{si},\qquad a_{ts}=\rho(n^{-2}\prod_i b_i).
$$

The scale is $1/\sqrt{N}$, hence $1/256$ at the flagship. Keep scaling
outside the product. Split the Cartesian sums by distributivity to get
$(WK_s)[u]=\prod_i z_{si}[u_i]$, then split the outer sum. No fitted
rank or discarded contribution occurs. Store only local keys on the
compact score route. For an arbitrary, nonseparable input keep all $N$
values, apply each matrix to the fibers of its axis starting with the
last, retaining boundaries for reverse. This is a separate host exercise.

**M06. Structured.** Up uses $(a,b,c,e)=(8,12,16,24)$, down
$(16,24,8,12)$. Learn independent parameter sets. The direct weight
is $W_{ij,uv}=\sum_r A_r[i,u] B_r[j,v]$. Apply

$$
Y=\rho\left(\sum_{r=0}^{R-1} A_r X B_r^T\right).
$$

Use $XB_r^T$ first on the host up pass, $A_r X$ first on down.
The public Mesh calculation represents $X$ by **all** $a$ basis-row
products and applies the sum before reading the $ce$ cells. Apply GELU
after up and before down. Resolve residual addition after down. This
does not assume an activation stays separable. Other blocks are ordinary.

The [R-series checkpoint conversion](roundtrip.md#r2--image-and-coordinate-contract)
is a second M06 instance. Fixed two-by-two selectors carry four free
quadrant matrices per projection. M08 then uses zero selector tangent.
The explicit [reindexing](roundtrip.md#r5--existing-proof-coverage-and-executable-checks)
connects these dimensions to the same graph semantics.

**M07. Differentiation.** Backpropagate from $(p-\mathrm{onehot}(y))/(Bl)$.
A map $y=Wx$ contributes $W^T\bar y$ and $\bar y x^T$. Scatter input
cotangents to both embedding tables, adding the output projection
cotangent to the same token table. Split residual cotangents to both
branches. For norm put $w=\bar y\odot\gamma$, then
$\bar x=r(w-\mathrm{mean}(w)-z\,\mathrm{mean}(w\odot z))$,
$\bar\gamma=\bar y\odot z$, $\bar b=\bar y$. With
$t=\tanh(c(x+.044715x^3))$, $G'=(1+t+x(1-t^2)c(1+3\cdot.044715x^2))/2$.
For an attention output cotangent $g_t$ accumulate
$\bar V_s\mathrel{+}=p_sg_t$, $d_s=g_t^TV_s$,
$\bar a_s=p_s(d_s-\sum_jp_jd_j)$. Ordinary dot pullbacks multiply
the opposite vector by the scaled cotangent.

**M08.** Expanded uses $g_i=n^{-2}\bar a_s\prod_{j\ne i}b_j$.
Compute by prefix and suffix products, including zeros. Add $g_i z_{si}$
to $\bar q_{ti}$ and $g_i q_{ti}$ to $\bar z_{si}$. After **all**
queries use $A_i^T\bar z_{si}$ and add $\bar z_{si}k_{si}^T$ to the
factor gradient. Multiply the projection cotangents by $1-q^2$ and
$1-k^2$ respectively. General mode sweeps reverse axis order and add
an outer product per fiber. Structured contributes
$A_r^T\bar Y B_r$, $\bar Y B_r X^T$ and $\bar Y^T A_r X$
to $X,A_r,B_r$ respectively. Sum repeated uses. The dense derivative
is pulled back into these same coordinates. The ordinary free $W$
gradient alone is insufficient. See [tensor proofs](tensor-proofs.md)
and [network calculus](nn-proofs.md).

**M09.** Accumulate gradients before clipping. For Euclidean norm greater
than one divide by it. At zero or one keep the gradient. With $j$ the
new one-based count, $\mu'=.9\mu+.1g$, $\nu'=.999\nu+.001g^2$,
$\hat\mu=\mu'/(1-.9^j)$, $\hat\nu=\nu'/(1-.999^j)$,

$$
\theta'=\mathrm{RN}_{32}\left(\theta-.001
  \left(\frac{\hat\mu}{\sqrt{\hat\nu}+10^{-8}}+.01\theta\right)\right).
$$

Decay all slots. Constant rate, no dropout or random reshuffling.
The second moment stays nonnegative. Recompute from the same frozen
weights and stored block inputs if using activation checkpoints. Free
derived weights and invalidate caches on commit.

## 8–9. Semantics and execution

**M10.** For greedy selection choose the smallest ID at the maximum.
For positive temperature $\tau$, take first k in descending score and
ascending ID order. Assign weights $\exp((a_i-a_{\max})/\tau)$,
multiply the next unsigned draw divided by $2^{32}$ by the sum, select
the first cumulative weight **strictly greater** than that target.
Zero temperature consumes no draw. Clip no logits. In finite executions
require each subtraction and scaled difference finite, every evaluated
exponential finite and strictly positive, and every actual softmax
probability strictly positive after normalization. Require finite positive
partition sums. This covers attention and output softmax as well as
the top-k weights. An underflow to zero returns RANGE before committing
a draw or any other change. Reject invalid arguments separately. Emit the selected
byte and append it. On exceeding capacity discard the oldest byte,
renumber positions from zero and rerun the full retained prompt.
A checkpoint includes the current prefix and next stream state.

**M11.** The relation pairs matching layout, weights, moments, data,
step, cursor, prompt, seed and complete causal interpretation. A cache
row must denote the same projection at its own prefix. Dense extra
arrays must denote the expansions under M13. Empty caches are rebuilt on demand.
M05–06 establish entry and every layer's rewrite. M07–09 preserve
coordinates and gradients, M10 preserves the draw and next prefix.
Induction over commands preserves the full trace, including resume and
refusals under common admissibility. Availability may differ under a
budget. [Public calls](specialists.md) implement precise subexpressions.
[Alternative graph experiments](routes.md) fix their own small inputs.

## 10–12. Resources and growth

**M12.** A Cartesian matrix has $n^{2d}$ entries, its local factors
$dn^2$. At $d=4,n=16$ the exact ratio is **4,194,304×**.
Independent learned scalars remain 1,024 even if the logical matrix is
full rank. The whole evaluation array replaces just these slots in the
501,952-slot model. Include both the factors and the expansion if both
are retained. [Operation counts](operations.md) give the full schedules,
intermediate growth and break-even points. Do not confuse bytes reported
by an interval context with a packed array of binary32 coefficients.

**Two loss comparisons.** Fix the data, evaluation order and checkpoint
at a given step. Write $L_i(M,r)$ for mean held-out loss in nats per
byte on trial $i$ for model $M$ evaluated by route $r$.

* **Representation.** For a matched evaluation of $M$, require
  $L_i(M,\mathrm{Mesh})-L_i(M,\mathrm{explicit})=0$ under M13.
  The same-model test also requires the complete ordered observations
  and state transitions. Equal means alone cannot certify a match.
* **Architecture.** For an independently trained Standard model, use
  $d_i=L_i(M)-L_i(\mathrm{Standard})$ on matched data. The exploratory
  screen tests $\sum_i d_i / m\le 1/50$ for $m>0$. The guide comparison
  requires the complete panel and $\max_i d_i\le 1/50$. The
  [Shakespeare panel](practice.md) also requires improvement from
  initialization. The margin applies only to the architecture claim.

Time-to-quality uses the earliest observed loss at or below four with
its actual elapsed time. Without a hit, report the last time and right
censoring. For equal positive work $b$ and positive seconds $(m,c)$,
time uses $m/c$ while the throughput ratio $(b/m)/(b/c)$ equals $c/m$.
The pilot reports conventional seconds per Mesh second for all phases.
[Verification](verification.md) fixes ranks, denominators, assumptions
and conditions for decisions. This analysis does not change model state.

## 13–15. Accuracy, admissibility and failures

**M13.** Prove the smooth algebra first. Then specify the executable
numerical model. Use binary32 checkpoint values exactly widened to
binary64, fixed-loop binary64 host reductions, no contraction or fast
math, default nearest-even, and the same compiler, elementary functions
and processor for strict replay. The shared stores $\rho$ are binary32
at each tensor score and each structured projection result only.
Backpropagate the smooth local differential at the stored forward
state. This is the usual training convention of carrying the incoming
adjoint across a precision store. It is not the derivative of a
discontinuous rounding function. The smooth directional oracle removes
these stores on both sides.

Treat host inputs to Mesh as point intervals. Addition rounds outwards,
multiplication encloses the four endpoint products, and the score scale
is a power of two. Require finite bounds, no unaccounted underflow and
a common nearest-even cell for both endpoints. Check that multiplying
each scaled endpoint back by the power of two recovers it exactly. If $[l,u]$ encloses $x$
and $\rho(l)=\rho(u)=v$, then $v=\rho(x)$ and
$l-v\le x-v\le u-v$. The eighth-grid fixture can refine a straddling
cell using the exact integer numerator and denominator 512. All
other ambiguous stores require a reported refusal or certified higher
precision replay before commit. A conventional floating evaluation can
serve as a paired witness only if its stored result agrees. Never claim
the unrounded dense summation is exact.

A product of four binary32 inputs can need more than 53 significant
bits. For example $(1+2^{-23})^4$ has an odd 93-bit numerator over
$2^{92}$. Both a conventional W and lifted features can be rounded
internally. For F20 report a binary64 inspection image. Multiply in
axis order starting at one, rounding each product to nearest-even,
last coordinate fastest. Take a difference as one binary64 subtraction
of two such entries. For FFN use the named term order with a rounded
product and addition per term. Preserve request order and duplicates.
Label this rendering separately from the exact polynomial. Never accept
it as a replacement checkpoint. For integer scale fixtures small exact
coefficients can use binary32 without this loss.

For every matched run, keep the ordered score trace before softmax,
and both FFN map outputs before the activation or residual. Canonicalize
zero and compare all stored scalars including masked-length-one cases.
Check replay before releasing any temporary copy. A single difference
disqualifies the pair, even when decisions and probabilities agree.
A standalone conventional caller must independently enclose each
store with the same cell test or label the run unverified. It can also
supply its ordered trace for later comparison against a certified run
with the same checkpoint, actions, inputs and scalar environment. Only
a complete match permits a preservation claim. Shared host primitives then
start from identical operands and use identical orders. Differential
drift versus the common finite computation is zero by induction for all
certified steps. Require matching clipping, sorting, CDF, stop and error
decisions. For a different numerical schedule require separate certified
bounds through every store and decision or reject it. A logit gap of
more than twice an absolute error bound suffices for strict order.
Do not use tolerance alone to accept a changed byte.

This gives a direct interpretation of preserved learning quality.
Starting from the same weights and optimizer state, the matched
forward values and equivalent pullbacks give equal factor gradients.
The same clipping and AdamW step then produce equal
weights and moments for the next batch. Iterating the [history and
restart results](lifetime.md) preserves the model's predictive
distribution and validation loss at each common read. Equal losses
also give equal bits per byte and perplexity under the same evaluation
rules. With the same prompt and sampling stream the generated bytes
agree, including any repetitions. This conclusion holds for every
finite history satisfying the graph, numerical and admission premises.
An executed comparison attests the history actually checked.

The proofs check exact finite algebra, specified scalar rules and
conditional bounds. Trust the primitive analytic evaluations and
derivatives, library interval contract, finite rounding, data layout
and compiler separately. There is no uniform error promise against an
infinite-precision trained network. A single free edit to $W_{00}$ in
the all-ones matrix violates the first-axis minor identity, so admit
only supplied factor coordinates. Exact cancellation, constant rows,
rank growth, over-budget work, stale bindings and ties have explicit
tests. Near-zero factors can erase a signal. Test actual gradients and
quality as independent observations.

## 16–20. Validation and falsification

For a worked two-key example see [R1](routes.md). The two raw scores
9 and −6 become 4.5 and −3. The second probability is
$1/(1+\exp(7.5))$. Ordinary normalization, trained inputs, all four
blocks and sequential feedback are exercised by the network reference.
[Proof obligations](proofs.md), [experiment protocol](verification.md)
and [record](record.md) identify the tests and retained outputs.
A wrong coefficient, propagated gradient, state, cache, label or decision
refutes equivalence. A missing materialization charge, an unachieved
ratio or a slower paired run refutes the corresponding resource claim
only. Exceeding the predefined excess loss margin refutes the
corresponding comparison with Standard. Record each decision separately.

## Retained contractions

**M14.** The [schedule specification](schedules.md) defines the causal
row and rectangular intermediates, reverse recurrences, cache invariant,
precision refinement and costs. It applies M13 to each changed store.
All other M01–13 inputs, parameter coordinates, host reductions and
decision rules carry over unchanged. The execution order never grants
permission to change the total rank or the order of nonlinearities.

## M15–22. Practical compact training and inference

These additional definitions govern the [practice profile](practice.md).
They retain the same byte task, host operations, optimizer, differential
through each precision store and sampling rule. The comparison changes
only the implementation of a fixed model. Standard and interventions
are separate experiments.

* [M15](combined.md) fixes the mixed projection widths, coordinate
  map, causal graph, forward and reverse passes for Combined. Apply
  M05 to each of its nine operators and M06 to the first block only.
* [M16](refinement.md) gives the executable M13 refinement. For this
  profile only, when dividing a score interval endpoint by 256 loses
  bits, widen the quotient by one representable neighbour outwards
  before the cell test. Reject inconsistent evidence. Refine from the
  original operands of the current revision. Neither a wider point
  estimate nor a previous revision's certificate licenses a store.
* [M17–20](lifetime.md) define the cyclic sequence of complete batches,
  accepted and refused transitions, equality over histories, valid
  projected rows, persistence and the read-only projection. The final
  complete update of a pass advances to the next epoch at origin.
* [M21–22](lifetime.md) count horizons, work, allocation and image
  boundaries and state the aligned-coordinate, masking, intervention
  and comparison rules. The proof of equal representation does not
  imply that disabling an operator has a beneficial or adverse effect.

An activation, gradient, moment or weight involving a changed address
must follow the corresponding M15 coordinate on both routes. There is
no optimizer state indexed by a logical matrix entry. Every accepted
update produces another instance of the same shape. This invariant
allows the operator coefficient ratio to persist across a history even
when the learned values change.
