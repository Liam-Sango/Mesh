# G2 mathematics

[Product](product.md) · [Lean index](record.md) · [Mesh mapping](specialists.md)

## AC-M01 · The full calculation

The physical model is a scalar pressure field with inertia, centered
damping and a conservative spatial flux. Write it in scaled units as
$m p_{tt}+d p_t=\nabla\cdot(k\nabla p)+q$. The declared problem is its
**discrete** initial value problem. Take a square lattice with positive
spacing $h$ metres and step $\Delta t$ seconds. Both methods use the same
sampling, one pressure unit $P$ pascals and cell centers $(xh,yh)$.
A value $u_i^n$ denotes pressure divided by $P$ at time $n\Delta t$.

| Symbol | Domain and interpretation |
| --- | --- |
| $N=(N_x,N_y)$, $p=(p_x,p_y)$ | Positive full and tile dimensions in cells. Indices start at zero. $L=N_x N_y$, $B=p_x p_y$. Stored offset $y N_x+x$ or $y p_x+x$. |
| $n,T$ | Step and final step with $0\le n\le T$. Inputs provide $u^{-1},u^0$. No implicit velocity initialization. |
| $\ell_i,r_i$ | Integer loss 0 or 1 and fixed-zero restoring weight 0 to 2. Mass $m_i=8-\ell_i$, centered damping $d_i\Delta t/2=\ell_i$. |
| $w_{ij}$ | Oriented west, east, south, north face weights in 0 to 2, respectively. Each is $k_{ij}(\Delta t/h)^2$. Opposite faces between neighbors have equal weights. |
| $g_i,z_n$ | Signed integer source mask and drive at step $n$, each in $[-1,1]$. Input length $H\ge1$, zero thereafter. Scaled forcing $q_i^n\Delta t^2=8g_i z_n$ in pressure units. |

Here all coefficients after scaling are dimensionless. The integer
profile defines the admissible media and sources for this project.
Do not round a supplied physical problem into the profile. Larger initial
integers are unnecessary for the profile. Initial levels also lie in
$[-1,1]$, with later states unrestricted. Physical scalings are positive
rationals. Machine limits are in [architecture](architecture.md).
The Lean identities use rationals and hold more broadly than this profile.

Neighbors use signed offsets modulo $N$ in each axis. A zero conductance
removes a face including its diagonal contribution. A rigid exterior
uses a cut across the outer seam. A fixed-zero exterior also contributes
its specified weight to $r_i$, giving flux $-r_i u_i$. The other side
of any cut must also have zero coupling across it. A damping layer uses
$\ell_i>0$. This models dissipation without promising zero reflection.
Count both faces on a two-cell axis, including parallel edges. A self
face on a one-cell axis has zero flux.

Let $v_i=u_i^{n-1}$, $u_i=u_i^n$, $y_i=u_i^{n+1}$ and
$F_i(u)=\sum_{j\sim i}w_{ij}(u_j-u_i)-r_i u_i$. The equation is

$$
(8-\ell_i)(y_i-2u_i+v_i)+\ell_i(y_i-v_i)=F_i(u)+8g_i z_n.
$$

The full stencil solves independently at each cell using the old layers

$$
y_i=2u_i-v_i+\frac{F_i(u)-2\ell_i(u_i-v_i)}{8}+g_i z_n.
$$

Then shift $(u,v)\mapsto(y,u)$ and advance the tape once. Do this
exactly $T$ times. Never read a newly written neighbor during that step.
For a unit pulse at $(0,0)$ from rest with unit faces, no loss or wall
and zero drive after step zero, the first pressure there is 1. At step
two it is $3/2$ and each distinct axial neighbor reads $1/8$ on a 5 × 5
torus. The site two west is still zero. A 10 × 10 domain repeating that
tile has a receiver at $(9,0)$ with the same $1/8$ reading across the seam.

## AC-M02 · Admissibility and propagation

Set $\pi(i)=(x\bmod p_x,y\bmod p_y)$. Require each tile length to
divide its full counterpart. For supplied tiles define the original field
by expansion. For full inputs test separately that the complete row of
coefficients including gain, both input pressure levels and any boundary
terms are identical at $i$ and $\pi(i)$ for **every** physical cell.
The one common drive fixes the entire future source. No prefix test is
sufficient for independent drive streams. Check physical admissibility
and units before this comparison. Receiver positions need no symmetry.

The state relation equates the full static model, time, future tape and
both full pressure layers with their decoded counterparts. Entry follows
by the checked identities or by construction. For every signed direction
$d$, divisibility implies

$$
\pi((i+d)\bmod N)=(\pi(i)+d)\bmod p .
$$

Hence each term of the full flux equals the corresponding term of the
tile flux. Substitution into M01 commutes with expansion, including the
history and drive shift. Induction proves equality at every step.
[Wave.lean](../formal/Acoustics/Wave.lean) treats the fields as periodic
extensions on integer pairs. A full input only needs equality on its
rectangle, since extension modulo $N$ preserves that equality by the
same divisibility law. The theorem does not assert that waves are
independent inside tiles. Energy propagates across every coupled seam.

## AC-M03 · Exact sparse execution

Let $k_0=1$, $k_{n+1}=8 k_n$. Store the column

$$
X_n=k_n [u^n,\ u^{n-1},\ z_n,\ldots,z_{n+H-1}]^\mathsf{T}
$$

on the tile. Concatenation uses complete layers followed by the tape.
The single integer matrix $A$ has dimension $D=2B+H$. Its top row
for each site has the following additive entries.

| Column | Coefficient |
| --- | ---: |
| Current center | $16-2\ell_i-r_i-\sum_j w_{ij}$ |
| Current neighbor, once per face | $w_{ij}$ |
| Prior center | $2\ell_i-8$ |
| First drive register | $8g_i$ |

The next $B$ rows copy the old current layer with multiplier 8. The
remaining rows shift in the next drive register with multiplier 8 and
write zero at the end. Combine coincident columns by addition. Multiplying
out gives $X_{n+1}=A X_n$ with no rounding. The tape is zero outside its
initial finite support. [Operator.lean](../formal/Acoustics/Operator.lean)
proves this for a zero-extended tape, including the final shift and
recovery by division through the strictly positive $k_n$. It models
mathematical rows. C layout, indexing and Mesh arithmetic are checked
by the independent oracle.

## AC-M04 · Observations and restart

For every requested $(n,x,y)$ return the representative numerator at
$\pi(x,y)$ and binary denominator exponent $3n$. Preserve order and
multiplicity even for coincident representatives. A rectangular frame
is a row-major list of these observations. A complete frame must emit
all $L$ values. This proves equality of all requested samples and of the
first nonzero arrival, including a missing arrival. Certified numerical
error relative to the specified discrete calculation is zero on successful
exact executions. A rendered preview is a secondary lossy visualization.

Save both scaled layers, scaled remaining tape, step and all inputs
defining the identical matrix. The shift is autonomous on that augmented
state, so restarting after $n$ and running $j$ more steps equals running
$n+j$ steps. A changed medium, gain, drive, spacing or boundary is a new
job. A full grid with one localized gain at the origin and none at
$(p_x,0)$ when $p_x<N_x$ violates entry before the pulse even starts.
An end wall repeated only by a translation in $x$ admits no corresponding
fold in $y$. Refuse the invalid period. With $p=N$ the quotient is the
identity and there is no pressure-slot reduction.

## AC-M05 · Physical checks

Let $K u=-F(u)$, $M=\mathrm{diag}(8-\ell_i)$ and sum once per
undirected face, retaining parallel edges. Define

$$
2E(u,v)=\sum_i [(8-\ell_i)(u_i-v_i)^2+r_i u_i v_i]
          +\sum_{ij} w_{ij}(u_i-u_j)(v_i-v_j).
$$

Multiply M01 by $y_i-v_i$, sum over sites and pair opposite faces.
The mass difference factors as a difference of squares. Each face
contributes its old cross term minus its new cross term. Therefore

$$
2(E(y,u)-E(u,v))=\sum_i [8g_i z_n(y_i-v_i)-\ell_i(y_i-v_i)^2].
$$

This gives conservation without drive or loss and nonincrease under
unforced damping. For $\delta=u-v$,

$$
8E(u,v)=\delta^\mathsf{T}(4M-K)\delta+(u+v)^\mathsf{T}K(u+v).
$$

The stiffness form is a sum of nonnegative squares. Using
$(a-b)^2\le2(a^2+b^2)$ per face, enforce
$2\sum_j w_{ij}+r_i<4(8-\ell_i)$ at every site as a sufficient
stability condition. The energy controls differences. A free constant
mode can drift with nonzero mean velocity. No bound on arbitrary driven
solutions or continuum error follows. [Energy.lean](../formal/Acoustics/Energy.lean)
checks the local work and face identities and square bounds. The finite
sum and incidence argument above is a paper derivation.

## AC-M06 · Cost and refutation

The full stencil evaluates M01 at $L$ sites per step. M02 lets M03
advance the same field with $B$ new pressure rows per step. The result
remains in that representation at every step, so for $T>0$ the ratio is

$$
\frac{TL}{TB}=\frac{2L}{2B}=\frac{N_x}{p_x}\frac{N_y}{p_y}.
$$

The first fraction counts new pressure evaluations over the run. The
second counts retained pressure values across two time levels, also
defined at step zero. T05 uses $L=16{,}384$, $B=64$ and $T=10$, giving
163,840 versus 640 updates and 32,768 versus 128 retained values.
Both ratios are 256. A pressure evaluation counts one new site value
regardless of the arithmetic used to produce it. History copies, drive
shifts, reconstruction and output are accounted for separately.

Each top row has at most seven nonzeros, the copy rows have $B$ and
the tape has $H-1$. Thus $Z\le 8B+H-1$. CSR stores $D+1$ offsets, $Z$
indices and $Z$ numbers. The top row absolute sum is at most 32
under M01 (its diagonal is nonnegative). All other row sums are at
most eight. Induction gives $\|X_n\|_\infty\le32^n$. A signed width
of $5n+2$ bits suffices for a completed component, with checked wider
temporaries on the direct path. At ten steps even the uncollected dense
formula has intermediate magnitude at most $64\cdot32^9<2^{63}$.
Never extrapolate fixed-width execution to arbitrary horizons.

For a compact job, native full and tile setup cost $O(L+H)$ and
$O(B+H)$ respectively. A full input scan adds $O(L)$ to either compact
path. Production CSR formation costs $O(B+H)$ by sorting at most seven
terms per top row. The small reference scans a full scratch row for
simplicity. Count $Z$ coefficient products and at most $Z$ additions
per Mesh step, versus four face differences and products plus local
terms per native cell. Small-coefficient arithmetic with $b$-bit
magnitudes costs $O(1+b)$ bit work per term under linear limb routines.
Widths grow over time. Mesh dispatch, big integer internals, admission,
formatting and entry extraction must also be measured.

Use two native layers by overwriting history after its local read. Mesh
holds the imported matrix, old and new $D$-vectors concurrently during
application, plus implementation scratch. Include simultaneously live
input descriptors during import. Release them before stepping. Read
distinct representatives once per observation step and restore the
requested order. With $R$ receivers and frames of areas $A_j$, write
$Q=(T+1)R+\sum_j A_j$ samples plus the restart. Streaming needs only
the selected tile values and one output row in addition to state.
Count bytes at actual widths and include the host input, runtime,
headers, checkpoint, driver, output buffers and scratch in each phase.
Process peak is measured over the entire schedule. Small repeats,
a long tape, wide numerators or full output can dominate. Any disagreement
refutes the affected correctness claim. A peak or runtime loss refutes
that measured advantage independently of the slot identity.
