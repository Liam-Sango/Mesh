# G2 mathematics

[Product](product.md) · [Operations](operations.md) · [Lean index](proofs.md) · [Mesh mapping](specialists.md)

Use **M07–12** for the physical barrier and room experiments. They
extend the spatial argument to 2D and 3D, restore SI materials and
define the user measurements. M01–06 retain the independently checked
AC2 coefficient profile as a small calibration and wide-integer test.
Symbols are local to each profile. Both solve a conservative discrete
wave equation at the original grid resolution.

## AC-M01 · AC2 full calculation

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
profile defines the admissible media and sources for AC2 only.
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
checks the local work and face identities and square bounds.
[Ledger.lean](../formal/Acoustics/Ledger.lean) proves the finite
incidence sum, global work, nonnegativity and passive decay. Represent
the restoring diagonal as a bond to a fixed-zero auxiliary vertex.
Its velocity and pressure terms vanish. The extra stiffness charge
there can be covered by any artificial mass greater than the charge,
without altering any physical sum.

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

## AC-M07 · Physical problem and direct stencil

The ACP job asks for pressure $p$ in Pa and optional velocity and energy
diagnostics in a stationary, linear, heterogeneous fluid. Start from
$m p_t=-\nabla\cdot V-dp+q$ and $\rho V_t=-\nabla p$.
The discrete problem below defines the reference answer. It includes
grid dispersion, interface averaging and boundary reflections.

| Symbol | Definition and units |
| --- | --- |
| $N,P,L,B,A$ | Logical extents and proposed periods in 2 or 3 axes, products $L=\prod N_a$, $B=\prod P_a$, multiplicity $A=L/B$. Use positive dividing periods for reuse. |
| $i,n,h,\Delta t,\Omega$ | Zero-based cell center $hi$, integer time $n\Delta t$, common spacing in m and time step in s. Volume per cell is $h^3$ or $h^2$ times 1 m of extrusion depth in 2D. Index $x$ fastest, then $y$, then $z$. |
| $\rho_i,c_i,m_i,d_i$ | Positive density in kg/m³ and velocity in m/s, compressibility $m_i=1/(\rho_i c_i^2)$ in Pa⁻¹ and nonnegative damping conductance in Pa⁻¹ s⁻¹. |
| $\lambda,\rho_e,b_e$ | $\lambda=\Delta t/h$, $\rho_e=(\rho_i+\rho_j)/2$ on an open face and $b_e=\lambda^2/\rho_e$. Keep orientations distinct, including parallel faces or self-neighbors. |
| $r_i,\gamma_i$ | Sum of $b_e$ for fixed-zero ghost links and $\gamma_i=(\Delta t/2)(d_i+\sum_f 1/(hZ_f))$ for absorbing faces. Both in Pa⁻¹. |
| $s_i^n$ | Dimensionless injection over interval $n$, positive for compression. Sum rational mask times waveform over sources. Before step zero all sources vanish. |

Open faces transmit to adjacent cells, including explicitly paired
periodic seams. Rigid faces impose zero normal velocity. A pressure-release
link uses a ghost cell of pressure zero and density $\rho_i$ at distance
$h$. An absorbing boundary enforces outward velocity
$(p_i^{n+1}+p_i^n)/(2Z_f)$ with positive acoustic impedance $Z_f$ in
Pa s/m. The normal-incidence matched setting is $Z_f=\rho_i c_i$.
It dissipates energy. It need not eliminate discrete or oblique reflections.
A cut separates the two adjacent cells. Specify each exposed side.
Topological wrapping in the formula never restores a cut link.

Start from rest $p^{-1}=p^0=0$, $V^{-1/2}=0$ or a compatible restart.
Orient each dynamic face once from $i$ to $j$. The face velocity in m/s
and the pressure satisfy

$$
\rho_e(V_e^{n+1/2}-V_e^{n-1/2})=\lambda(p_i^n-p_j^n),
$$
$$
m_i(p_i^{n+1}-p_i^n)=-\lambda\sum_{\rm out}V_e^{n+1/2}
-\gamma_i(p_i^{n+1}+p_i^n)+s_i^n.
$$

Use the opposite velocity sign at the other endpoint. The outward sum
includes open and ghost velocities. Impedance flux is already in $\gamma$.
Subtract the previous pressure equation and substitute the face impulses.
Writing $u=p^n$, $v=p^{n-1}$ and $y=p^{n+1}$ gives the full-grid update

$$
(m_i+\gamma_i)y_i=(2m_i-r_i)u_i+(\gamma_i-m_i)v_i+
\sum_{j\sim i} b_{ij}(u_j-u_i)+(s_i^n-s_i^{n-1}).
$$

The artificial preceding pressure equation holds at rest. Conversely
the recurrence preserves the first-order equation by induction from
that base. The positive denominator fixes a unique next pressure.
Advance **every** cell synchronously for $T$ steps. A pressure-only run
can eliminate velocities. When energy is requested also advance each
dynamic velocity once and include it in the restart. Reject a grid unless
$2\sum_j b_{ij}+r_i<4m_i$ at each cell. M10 derives this sufficient bound.

A pulse is a finite rational table with zero tail. A continuous drive
uses a nonempty periodic table of length $H$ at index $(n+\phi)\bmod H$
for every $n\ge0$. Store the absolute clock. The first sample always
follows silence. For example a pulse with unit normalized injection
at step zero has normalized pressure forcing $1,-1,0,\ldots$.
A synchronized sheet launches two plane fronts in a uniform medium.
Retain the backwards front, other screens and all later interactions.
Label the time window of an incident-front experiment.

For an A06 square-drive edit require even $H>0$ dividing every
selected window length $W$. Fill the first half with one, the second
with minus one and reset phase to zero. The fundamental has
$k=W/H$ cycles per window, so $k\le W/2$ and $f_k=1/(H\Delta t)$.
Retain the edited channel values before weighting for M11.

## AC-M08 · Exact spatial representation and action invariant

Project coordinates componentwise modulo $P$. A supplied tile **defines**
the logical scene by translation. For a full scene compare every original
cell with its representative, including primitive material records,
directed boundary types and parameters, source identities, masks and
whole schedules. Check reciprocal open links, opposing cuts, any initial
pressure history and all dynamic face state. Check the proposed periods
even if all early pressures vanish. Use a whole axis for nonrepeated
exterior data. A unique aperture edit, isolated late source or changed
impedance can invalidate an otherwise silent fold. Refuse that fold
before propagation. An explicit $P=N$ always supplies the identity map.

The relation includes equality after projection of the full scene,
pressures, history and owned velocities, equality of time, observation
cursor and any analysis prefix. Each signed offset satisfies
$\pi((i+\delta)\bmod N)=(\pi(i)+\delta)\bmod P$. Thus every flux and
velocity increment, including a seam crossing, reads equivalent data.
Source differences agree at the common clock. The same normalized
equation gives identical next pressure, history and velocity. Induct
over arbitrary finite advances. Sampling any ordered list commutes
with projection. Deterministic analyses of that list agree. M10 covers
global sums. Checkpoint encoding preserves all state needed by future
actions. Prefix and suffix compose by ordinary iteration. Reset restores
entry. An edit creates a fresh problem and certificate. Refused commands
leave the last committed boundary available. A budget failure supplies
no later observations.

[Construction.lean](../formal/Acoustics/Construction.lean) models
physical inputs, table indexing, first differences and the four face
laws. For outgoing direction $j$ let $a=\lambda/\rho_e$ on a link
and $a=\lambda/\rho_i$ on a ghost. Set velocity multipliers to
$(a,-a)$ or $(a,0)$, respectively. Add $\lambda a$ to the tap or
restoring coefficient. A rigid side contributes nothing. An impedance
side adds $\lambda/(2Z)$ to loss and has no stored velocity. Construct
the same material from projected inputs before propagation.
[Balance.lean](../formal/Acoustics/Balance.lean) proves the resulting
first-order balance at every step from rest.
[Physical.lean](../formal/Acoustics/Physical.lean) proves finite-domain
entry, offset and tap preservation, evolution, indexed observations and
restart for arbitrary dimension. The velocity row stores the two
endpoint multipliers $(\lambda/\rho_e,-\lambda/\rho_e)$, second zero
for ghosts and both zero for inactive faces. In the formal model absent
velocity lanes start and stay zero. Material values and clocks are exact.
[Analysis.lean](../formal/Acoustics/Analysis.lean) gives a separate
normalized 3D example with all six open faces, repeated pulses and
a nonzero seam reading at step two. Runtime checks establish that a
real job supplies legal rows, geometry and initialization.

## AC-M09 · Exact row operation

Write $M_i=m_i+\gamma_i$, $a_i=D/M_i$, $z_i^n=(s_i^n-s_i^{n-1})/M_i$.
Choose a common positive integer $D$ clearing the normalized pressure
coefficients and positive $K$ clearing the normalized injections. Take
LCMs of reduced denominators, including mask-weighted table entries
divided by $M_i$ before summing. No joint-period expansion is needed.
With $k=K D^n$, represent the two layers by $ku,kv$.

For each site $i$, source $a$ and valid table index $j$, reduce
$w_{iaj}=\mathrm{mask}_{ia}X_{aj}/M_i$. Fold their denominators
into $K$ starting at one, including zero as $0/1$. This is the
least common scale for the individual entries. A selected sample
is an entry or zero, so both the sum and its time difference are
integral after multiplication by $K$ and by every later $k$.
T27 has $M_i=5/4$ at a driven site with mask $1/4$. With pulse off,
$X=\pm5$ gives $w=\pm1$ and $K=1$, while $X=\pm1/3$ gives
$w=\pm1/15$ and $K=15$. The mask alone gives the incorrect
scale five in both cases. [Exact.lean](../formal/Acoustics/Exact.lean)
connects this construction to the bank drive, pressure and spectral window.

For a strip of $W$ cells gather nine operands per output, in order
`current, previous, -x, +x, -y, +y, -z, +z, drive`. The pressure operands
are scaled by $k$, absent taps read zero, and the last operand is
$kz_i^n$. Each row of the $W\times9W$ integer CSR has coefficients

$$
a_i(2m_i-r_i-\sum b_{ij}),\quad a_i(\gamma_i-m_i),\quad
(a_i b_{ij})_{\text{six faces}},\quad D.
$$

Omit the drive column where the mask is identically zero. Dotting
produces $Dk y_i$ by M07. A strip can reuse the same matrix across
rows with identical coefficients. Read only old neighbors until the
whole tile has succeeded. Multiply old current by $D$, rotate buffers
and advance the clock exactly once. The new history and current share
the next scale. This proves the integer invariant by induction.
Use rational arithmetic separately for velocity and energy. Never
import a rounded row. [Analysis.lean](../formal/Acoustics/Analysis.lean)
checks elimination, division, the gathered sum and scaled row for any
tap list. [Banks.lean](../formal/Acoustics/Banks.lean) models the actual
two retained numerator arrays and common scale. It proves that one
gathered update followed by rotation preserves the encoding, then that
the decoded reading at **any** logical site after **any** number of steps
equals the direct physical field. This uses rational algebra with
nonzero mass plus loss and positive scales.
[Bounds.lean](../formal/Acoustics/Bounds.lean) proves LCM divisibility,
integer scaling, integer dot products and the row-growth estimate.
Packing, import, integer ranges and the C loop are checked separately.

Select the fixed-width R12 export only with a signed range proof.
Otherwise read the exact scalar sign and decimal digits, and accumulate
the magnitude in little-endian radix $b=2^{32}$. For each digit start
carry $c$ at the digit, set $a=10x_j+c$ and write $a\bmod b$ into
limb $j$, carrying $\lfloor a/b\rfloor$ to the next limb. The same
rule with multiplier $D$ and initial carry zero rescales old current
for history. Use full multi-limb multiplication for a multi-limb $D$.
Check final carry before promotion. Remove high zero limbs on import
and encode zero with sign zero. [Limbs.lean](../formal/Acoustics/Limbs.lean)
proves that the signed operands survive this round trip. In T28 the
host holds exact pressure numerators and $16^n$ throughout.

## AC-M10 · Acoustic energy

For the physical profile report the staggered discrete energy in joules

$$
E_n=\frac{\Omega}{2}\left[\sum_i m_i(p_i^n)^2+
\sum_e\rho_e V_e^{n-1/2}V_e^{n+1/2}\right].
$$

Count each open or ghost face once. Compute the next half velocity
from $p^n$ for reading without consuming a pressure step. Multiply the
pressure balance by $y_i+u_i$. Each internal power term cancels the
change of the corresponding face product by the two velocity impulses.
A ghost contributes no exterior pressure work. Therefore

$$
E_{n+1}-E_n=W_n-L_n,\quad
W_n=\frac{\Omega}{2}\sum_i(y_i+u_i)s_i^n,\quad
L_n=\frac{\Omega}{2}\sum_i\gamma_i(y_i+u_i)^2.
$$

Split $L_n$ by the two parts of $\gamma_i$. Emit the signed residual
$E_{n+1}-E_n-W_n+L_n$ and cumulative totals. In a repeated scene multiply
the representative sum by $A$, including each seam bond once per copy.
This is a global ledger. A cropped picture cannot determine it.

For positivity expand four times each face product as the square
of the sum minus the square of the difference. The latter times
$\rho_e$ is $b_e(p_i-p_j)^2$. Bound it by $2b_e(p_i^2+p_j^2)$ on
each open face and $b_e p_i^2$ for a ghost. M07's strict test leaves
a positive pressure coefficient and nonnegative velocity squares.
The unforced ledger cannot grow. [Analysis.lean](../formal/Acoustics/Analysis.lean)
proves the local site and edge identities, square split and repeated
sum. [Ledger.lean](../formal/Acoustics/Ledger.lean) proves the
finite sum and pressure stability with the same incidence convention
as M05. Each counted ghost has zero exterior pressure at both times.
The AC2 functional
in M05 is a separate recurrence diagnostic.

## AC-M11 · Response, transmission and rendering

For a rectangular window of $W=2^j$ samples, $j\ge1$, starting at
pressure step $b\ge1$, let $\omega=\exp(-2\pi i/W)$. For requested
$0\le k\le W/2$ return $f_k=k/(W\Delta t)$ in Hz and the unnormalized
complex pressure sum

$$
Y_k=\sum_{r=0}^{W-1}p^{b+r}\omega^{kr}.
$$

Input $X_k$ uses the selected source table evaluated on intervals
$b-1+r$, before spatial weighting. Thus sample zero in each window
has phase zero. Return $H_k=Y_k/X_k$ for an excited reference.
For multiple drives this is the response to the combined excitation
relative to the selected channel. To isolate a channel excite it alone.
Compare otherwise identical runs with $R_k=Y_{screen,k}/Y_{open,k}$
and squared magnitude $R_k\overline{R_k}$ at the same receiver. This is a
pressure-squared ratio. It does not measure integrated transmitted
power. A zero denominator yields `undefined` with reason. A zero
numerator has zero magnitude and undefined phase. Label every finite
window and its transient or periodic drive. Periodic excitation alone
does not establish steady state.

Use exact rational polynomials in $\omega$, reducing exponents modulo
$W$ and negating those in the upper half. The resulting basis has
$W/2$ terms because $x^{W/2}+1$ is irreducible over the rationals
(substitute $x+1$ and apply Eisenstein at 2, or use the linear case).
Keep ratios as numerator and denominator polynomials, conjugating by
negating exponents. Check each zero, phase and excitation decision
directly as follows. The display has no role in the check.

Let $n=W/2$ and let $P$ be a reduced ascending array of length $n$.
All zero coefficients prove an exactly zero value. Otherwise require
a rational inverse certificate $Q$ of length $n$. Multiply **without**
folding and take $M$ from coefficients $n$ through $2n-2$. Check all
coefficients of

$$
P(x)Q(x)=1+(x^n+1)M(x).
$$

Each low coefficient must equal the corresponding high one plus
the constant unit at offset zero, padding the last high slot by zero.
At the selected forward root the product is exactly one, proving
the denominator or numerator nonzero. Failure to produce or verify
a certificate is an arithmetic error or resource refusal. It cannot
be classified as silence. No frequency or divisor is dropped.

For construction, when $n=1$ take the reciprocal of the nonzero
constant. Otherwise form $P(x)P(-x)$ by signed cyclic reduction at
$x^n=-1$. All odd coefficients cancel in mirrored pairs. The even
ones give $U(x^2)$ at half width. Recursively invert $U$ modulo
$y^{n/2}+1$, lift the inverse by inserting zeros at odd positions,
multiply by $P(-x)$ and reduce again. Irreducibility explains why
a nonzero input stays invertible. The independent final identity,
checked by [Certificate.lean](../formal/Acoustics/Certificate.lean),
justifies every successful decision without assuming irreducibility
or trusting this producer.
The complex values and phase are determined without trigonometric
roundoff. The user display includes a numerical complex readout.
Enclose each component to absolute width $10^{-6}$ in its stated
units using rational bounds or mark the preview unresolved. Use
$(\cos\theta,\sin\theta)=(-1,0)$ at $W=2$. Each doubling of $W$
halves the angle. Its cosine and positive sine are the nonnegative
square roots of $(1+c)/2$ and $(1-c)/2$ for preceding cosine $c$.
Negate sine for the forward root. Intersect radicand bounds with
$[0,1]$. Enclose each endpoint square root separately by exact bisection
from $[0,1]$, comparing the squared midpoint with the endpoint.
After $r$ halvings each endpoint bracket has width $2^{-r}$.

Use interval Horner evaluation on ascending arrays traversed in reverse.
Negation reverses endpoints. Add endpoints in order. Enclose the four
signed endpoint products and use their minimum lower and maximum upper
bound. This works across zero. For precision $r$ use units of $2^{-r}$,
round every lower endpoint down and every upper endpoint up, including
when forming radicands, converting coefficients and dividing. A
nonnegative midpoint passes a grid threshold exactly when its square
rounded up passes it. Bisection starts from zero and one and stops
at adjacent grid values. Zero and one have exact square roots.
For division multiply numerator and denominator by the conjugate of
the denominator. Require a strictly positive lower endpoint for its
sum of squares. For the resulting positive denominator interval,
take extrema of the four endpoint quotients. Start with 16 bisections,
double and recompute if a quotient is unsafe or a component remains
too wide. Stop at the A05 limits and mark unresolved on failure.
[Interval.lean](../formal/Acoustics/Interval.lean) and
[Preview.lean](../formal/Acoustics/Preview.lean) check root bracketing,
complex Horner enclosure, conjugate division, the width condition and
the entire retry sequence. Exact files and zero decisions never depend
on this preview.
For $W=8,k=2$ the factors simply repeat $1,-i,-1,i$.
[Spectrum.lean](../formal/Acoustics/Spectrum.lean) proves the signed
power rule, coefficient collection, direct window correspondence,
zero and phase decisions, conjugate product and clamped quantizer.
The A05 pixel before clipping is the greatest integer at most
$128+p/\text{scale}$. A negative fractional remainder in truncating
integer division requires subtracting one. AC2 uses the same rule with
its pressure unit and 16 levels per unit. Application tests cover
canonical output and animation encoding.

## AC-M12 · Work, storage and limits

Each complete step evaluates $L$ conventional or $B$ representative
pressure rows with at most six neighboring taps. With at most $S$ active
sources per site this costs $O((6+S)T)$ scalar operations per site,
plus validation, formation, imports, analysis and output. Geometry
and period checks scan every supplied record and mask. Count the cost
of construction from parameters, including any full input scan. S21
uses $T B/W$ calls on equal-width strips, up to $9W$ nonzeros per matrix,
$W+1$ offsets, $9W$ input and $W$ result numbers plus export. Split the
last strip as needed. With a bounded cache count all rebuilds. At peak
include three pressure buffers, material and mask storage, source tables,
cached matrices, one gather and descriptor arena, live vector pair,
Mesh temporaries, readback, diagnostics, analysis and output buffers.
Only two levels carry over. A conventional implementation can overwrite
old history and use two arrays.

For signed width $w$ bytes the **three-buffer** layout uses $3wB$
versus $3wL$ bytes. At $w=8$, $B=1024^2$, $L=16384^2$, these are
25,165,824 and 6,442,450,944 bytes. Two levels cost 16 MiB and 4 GiB.
Over eight steps the counts are 8,388,608 versus 2,147,483,648 new
pressures. `flagship_cost` checks the arithmetic. The 256× factor
uses equal layouts or update counts. It supplies no process memory
or timing factor. The actual implementation can use different widths.

Bound the largest scaled pressure and forcing magnitude by
$U_n=U_0 R^n$ with $U_0\ge\max(1,K,K\max|z|)$ and $R$ at least $D$
and every absolute integer row sum including the drive. Bound $z$
by twice the sum of per-source absolute maxima after normalization.
Induct using the row and rescale. Budget sign plus magnitude, check
intermediates separately and widen **before** arithmetic. For the
T17–19 references $K=1$, actual normalized increments at most one,
nonnegative center, and $R=4D$ suffices. Hence $64^8=2^{48}$ and
$640^6<2^{57}$. Even the uncollected flux evaluation is bounded by
$16D(4D)^{n}$ at input step $n<T$, including the top-layer division
after exact cancellation. Each aligned spectral sum is bounded by
$8\cdot64^8$. T27 checks each normalized absolute sum against four
and normalized increment against one. With $K\le15$, $D\le360$,
$T=4$, $15·1440^4<2^{46}$ bounds the representative magnitudes.
The first-order oracle and ledger guard each separate rational
addition, product and division. General jobs may require much wider
integers.

T28 has $K=1,D=16$ and $T=32$. The numerator bound $64^{32}=2^{192}$
fits seven 32-bit magnitude limbs, with room for another factor of 16.
At most 58 digits and one sign byte are needed per scalar. The oracle
uses independent balanced digits in $[-2^{31},2^{31}-1]$. Store
$q=\lambda V/m=100V$ per owned face and use $P=kp$, $Q=kq$.
The normalized first-order update at the new scale is

$$
Q'_{ij}=16Q_{ij}+P_i-P_j,\qquad
P'_i=16P_i+16k\,s_i/m-\sum_{\rm out}Q'_{ij}.
$$

Cut faces stay zero. The source contributes 16 only at interval zero
on the sheet. If pressures and fluxes are bounded by $U=88^n$, a
new flux is bounded by $18U$ and new pressure by $88U$ for $n>0$.
At $n=0$ rest gives zero flux and first pressure at most 16.
Thus $88^{32}<2^{208}$ fits seven
balanced limbs. Each uncollected digit expression before splitting
is below $2^{37}$ in magnitude. Reject any residual carry. See the
[comparative costs](operations.md) for conversion and live storage.

The flagship uses scaled signed 64-bit integers to obtain exact S21
arithmetic and an eight-byte pressure slot. For T19 alone, a binary64
stencil using the same pre-normalized dyadic coefficients could also
represent every pressure, product and partial sum exactly. At step $n$
each fits a common denominator $16^n$ with numerator magnitude at most
$64^n$ by the absolute row sum. Through step eight this uses at most
49 significant bits, with exponents well inside the normal range for
nonzero values. This is a representability argument only. No FP64 run
is recorded, and the argument does not cover the layered room.

At maximum operand width $b$ bits count $O(b)$ bit work per addition
and $O(b^2)$ per schoolbook multiply or long division. Include LCM
and rational reduction steps, using actual widths for energy, velocity
and analysis. With energy enabled retain at most six oriented velocity
slots per site and count one extra face pass per step. For $Q$ requested
receiver/bin combinations budget $O(QW)$ rational additions and up to
$O(QW^2)$ operations for explicit polynomial products. Inverse
construction needs at most two length-$n$ products per level, so
the sum of product terms is below $8n^2/3$ plus one scalar reciprocal.
The independent certificate adds $n^2$ terms. The level widths sum
to less than $2n$, giving linear auxiliary coefficient storage.
All limbs, intermediate fractions, reductions and certificates count
against A05. Charge preview passes independently at each precision
as in [O12–14](operations.md). Streaming frames cost at least one
write per logical output value. Count restart and analysis history,
including duplicate samples. Full-domain output, loss of periodicity,
wide limbs, tiny tiles or repeated conversion can erase any peak or
time advantage. Compare measured application results independently.
