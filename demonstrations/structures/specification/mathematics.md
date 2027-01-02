# Mechanics and exact response calculations

[Product](product.md) · [Lean index](proofs.md) · [Execution](specialists.md) · [Tests](verification.md)

## ST-M01 · Meaning of a job

A job specifies the physical model, restraints, load cases, committed
changes, output order and accuracy. At every prefix the stored state
must decode to those same records. A solvable case denotes its **entire**
discrete equilibrium field and all derived observations. An unstable
case denotes a diagnostic. A resource refusal carries no answer.
Certification of an algebraic representation requires equality of the
decoded model as well as equality of the requested observations.

| Symbol | Definition and units |
| --- | --- |
| $j,e,m,n$ | Zero-based coordinate or member index, member count and free coordinate count |
| $L,c$ | Positive length in mm and unit local axial direction |
| $E,G,\nu,\rho$ | Young and shear moduli in kN/mm², Poisson ratio and mass density in kg/mm³ |
| $A,I_y,I_z,J$ | Section area in mm², bending moments of area and torsion constant in mm⁴ |
| $T_e,b_e$ | Gather and rotate global coordinates to the local frame, or extract signed axial extension |
| $K,u,f,r$ | Stiffness, displacements in mm and rotations in radians, forces in kN and moments in kN mm, residual reactions |
| $P,g$ | Free-coordinate injection and prescribed lift, with zeros on the complementary coordinates |
| $s$ | Normalized member station from zero at the first node to one at the second |
| $p,q,t$ | Study parameter, scalar observation and signed stiffness change in kN/mm for an axial bar |
| $H,w$ | Unit-force flexibility in mm/kN and displacement response per kN |
| $B,A_i,C_i,D_i$ | Boundary stiffness, interior stiffness and coupling blocks |
| $U,V,C,W$ | Correction directions, observation directions, coefficient matrix and base responses |
| $b,k_i,d,r_c$ | Interface width, interior dimensions, stored strict factor positions and correction rank |

Symbols local to an equation are defined there. Use $E>0$, $\rho\ge0$,
$-1<\nu<1/2$, $G=E/[2(1+\nu)]$ and positive required section properties.
Preserve the original material and section records even when their
products give identical stiffness. Use right-handed global coordinates,
positive translation along each axis and right-hand rotations. A planar
problem uses $x,y,\theta_z$. A spatial frame uses $x,y,z,\theta_x,\theta_y,\theta_z$.
A truss has translations only. Allocate rotations at frame joints.
Reject moments or constraints on coordinates absent from the model.

## ST-M02 · Geometry and element work

Set $c=(x_2-x_1)/L$ with $L^2=(x_2-x_1)^\top(x_2-x_1)$.
In 2D use the perpendicular $(-c_y,c_x)$. For a spatial frame project the supplied
reference vector off $c$, normalize to form the local y-axis and take
the cross product for z. Reject a parallel reference for a spatial
frame. A truss in either dimension needs just its chord. Ignore the
unused zero reference on a bar. Orthogonal rotation
preserves inner products. Apply the same rotation to translations and
rotations. Dual forces scatter by the transpose, since
$v^\top T_e^\top p=(T_ev)^\top p$ for every virtual displacement $v$.

**Axial motion.** With $b_e$ equal to $-c,+c$ scattered at the two
endpoints and zero elsewhere, extension is $\delta=b_e^\top u$,
strain $\delta/L$, stress $E\delta/L$, axial force $N=EA\delta/L$
and stiffness contribution $K_e=(EA/L)b_e b_e^\top$. Positive force
is tension. Twice the elastic energy is $(EA/L)\delta^2$. For torsion
replace axial translation by twist, $EA$ by $GJ$ and force by torque.

**Bending.** For one plane write endpoint data $(a,b,c,d)$ for
transverse deflections and slopes scaled by length, ordered
$(v_1,L\theta_1,v_2,L\theta_2)$. The polynomial is

$$
v(s)=a+bs+u_2s^2+u_3s^3,\qquad
u_2=3(c-a)-2b-d,\qquad u_3=2(a-c)+b+d.
$$

The slope is $v'(s)/L$ and curvature $v''(s)/L^2$. Integrating the
product of the two normalized curvature polynomials with coefficients
$(u_2,u_3)$ and $(p_2,p_3)$ gives
$4u_2p_2+6(u_2p_3+p_2u_3)+12u_3p_3$. The resulting matrix on these
scaled coordinates is

$$
\frac{EI}{L^3}
\begin{bmatrix}
12&6&-12&6\\6&4&-6&2\\-12&-6&12&-6\\6&2&-6&4
\end{bmatrix}.
$$

Apply the slope scaling on **both** sides when using rotations as DOFs.
For local y deflection use $\theta_z,I_z$. For local z deflection
use $-\theta_y,I_y$ throughout, including force recovery. Superpose
the two planes, axial and torsion contributions for a spatial frame.
A planar frame uses axial and one plane. Beam examples restrain unneeded
axial motion or solve the frame with zero axial force. No shear deflection
term enters this element.

## ST-M03 · Loads, assembly and supports

Scatter point nodal forces and couples once. Integrate the cubic basis
against uniform transverse load $q$ in kN/mm to obtain
$qL(1/2,L/12,1/2,-L/12)$ in unscaled deflection/rotation coordinates.
Apply the second-plane signs above. Uniform axial force per length
has equal end shares. For gravity use $\rho A a_g/10^6$ kN/mm with
acceleration $a_g$ in mm/s². Rotate into member coordinates. A truss
lumps the entire vector load equally at its ends. Recompute after any
area, density, length, membership or orientation change. The load
convention is fixed for both implementations.

Assemble $K=\sum_e T_e^\top k_e T_e$ and
$f=f_{\rm nodal}+\sum_e T_e^\top f_e$. Each term is owned once.
Changing summation order preserves the finite sums. Sparse rows omit
only exact zeros. A symbolic fill pattern must contain every required
update. Solve

$$
u=g+Px,\qquad A x=F,\qquad A=P^\top KP,\quad F=P^\top(f-Kg).
$$

The direct reference assembles every member and solves the constrained
equations independently. A symmetric positive definite $A$ ensures
uniqueness. For trusses positive axial stiffness and the absence of an
unrestrained zero-extension mode suffice by the sum of member energies.
For frames additionally check bending and torsion. Positive pivots in a
verified permutation $R A R^\top=L D L^\top$ certify definiteness. Use
forward substitution on $R F$, diagonal scaling, back substitution and
the inverse permutation. A loss of rank is a mechanism even when a
particular load happens to be compatible. Check inertia or an equivalent
certificate before reporting stability. Never regularize a singular model.

Superpose solutions only for fixed $A$ and matching constraint data.
Combine physical loads first and use the prescribed lift once. For moving
loads solve the stated nodal positions in order, with gravity included
once per case. Envelope values retain the governing position and all ties.

**Rank diagnostic.** F07 reports the algebraic rank of the symmetric
free stiffness A, its dimension and nullity. Report the number of
update columns and boundary dimension separately. A certified positive
factor gives rank $n$. When a factor fails, distinguish arithmetic
refusal and an unresolved pivot from a demonstrated mechanism. For the
latter run independent host elimination on A with simultaneous row and
column swaps, selecting the largest certified positive diagonal, first
in order for ties. For pivot $a$ and lower column $a r$, write

$$
A(x,y) = (z, Dy-a r(r^\top y)+r z), \quad
z=a(x+r^\top y).
$$

The input and output shears are invertible. Recurse on the trailing
matrix $D-a r r^\top$. Every positive pivot adds one independent
coordinate. The kernel has $x=-r^\top y$ at that step. At a certified
zero block, each remaining coordinate is free. Lift a unit direction
back and check it against A before reporting a null mode. For a positive
semidefinite form a zero diagonal has a zero row, since an off-diagonal
term would give opposite signs for small signed perturbations about
that basis vector. A certified negative diagonal or a nonzero block
with all diagonals zero fails this physical model. Uncertain signs
require M10 refinement or unresolved status. A budget failure returns no
rank. Never derive rank solely from a failed specialist call.

## ST-M04 · Independent interiors

Order free coordinates as shared $y$ then private $x_i$. Check that no
coupling crosses interiors, every contribution is owned and every
$A_i$ is invertible. With boundary equation $B y+\sum_iD_i x_i=g_b$
and interiors $A_i x_i+C_i y=f_i$, solve
$A_i W_i=C_i,\ A_i z_i=f_i$. Then

$$
S=B-\sum_iD_iW_i,\qquad h=g_b-\sum_iD_i z_i,\qquad
S y=h,\qquad x_i=z_i-W_i y.
$$

Substitution proves equivalence in both directions. The same argument
applies recursively using each reduced system as a child. Compose the
recovery maps in reverse elimination order. Store an uncondensed model
for edits. Recompute every affected ancestor, and reevaluate all requested
interiors using the new $y$, even on cache hits for $W_i,z_i$. Check
the assembled off-diagonal blocks between distinct interiors **before**
local lookup. Scan all such entries in the new operator, treating
omitted exact zeros as zero. An uncertified zero cannot justify a hit.
A nonzero cross-link invalidates separation. Merge the affected regions or build
a new legal partition, including the complete sparse solve as a possible
explicit route. A failed local inversion alone does not prove global
singularity.

## ST-M05 · One edited member

With fixed axial direction, set $b=P^\top b_e$ and
$t=(EA/L)_{\rm new}-(EA/L)_{\rm old}$. Removal uses the negative
original stiffness. Let $x$ solve the base **with the revised right-hand
side** from M03, $Aw=b$, $H=b^\top w$ and $\eta=b^\top x$.
For $D=1+tH$,

$$
(A+tbb^\top)x'=F,\qquad x'=x-\frac{t\eta}{D}w .
$$

Multiplication by the new operator cancels the correction exactly.
For nonzero $b$, $H>0$. Write any $v=y+\alpha w$ with
$\alpha=b^\top v/H$. The new quadratic form becomes
$y^\top A y + \alpha^2H D$. Hence $D>0$ is necessary and sufficient
for positive definiteness. At zero, $w$ is a null mode. A negative pivot
fails the positive-definiteness requirement. For zero free direction
there is no free correction, but reactions can still change.

For fixed $F$ and a linear observation $q=\ell^\top x$ the changed
value is

$$
q'=q-\frac{\eta\,\ell^\top w}{H}
 +\frac{\eta\,\ell^\top w/H}{1+tH}.
$$

Retain the prescribed offset separately. Apply this formula to a fixed
readout only. For a changing member force update its constitutive
coefficient and equivalent nodal loads too.

## ST-M06 · Multiple changes

Write the actual free-coordinate difference as $UCV^\top$.
Assemble all rank-one directions of changed trusses. For frames use
the local DOF injection with the complete new-minus-old element matrix
as the middle block. For a change of orientation include both old
and new terms. In a shared coordinate space the difference is exact,
even with dependent columns. New nodes or changed restraints require
a new free-coordinate analysis. Solve

$$
AW=U,\quad Ax=F,\quad (I+CV^\top W)z=CV^\top x,\qquad x'=x-Wz .
$$

The small equation gives $CV^\top x'=z$ and substitution proves
equilibrium. No inverse of $C$ is needed. Check updated stability
independently. A failed correction with an invertible base requires
inspection of the actual changed system. Compare against fresh assembly
including the altered right-hand side. Do not add separately estimated
single-member responses to approximate coupled changes.

## ST-M07 · Recovery

Return translations, rotations, signed reactions $r=Ku-f$ on prescribed
coordinates, $P^\top r=0$ on free coordinates, and the force and moment
balance about the origin. Sum exterior loads and reactions with their
position cross products and applied couples. Return
$\mathcal U=u^\top Ku/2$, with $2\mathcal U=u^\top(f+r)$, and external
load compliance $f^\top u$. Report support work separately.

For each member recover the local endpoint actions
$p=k_e T_e u-f_e$ with the **current** element data. Report both these
end actions and the displacement-derived fields. For M02 bending report
moment $EI v''/L^2$ and shear $EI v'''/L^3$ in the signed deflection
coordinate. At the left end the elastic nodal pair is shear and negative
moment, at the right negative shear and moment. Uniform loads are removed
from the endpoint actions. Keep interpolated shear and moment explicitly
labelled as finite element fields, since under distributed loads they can
differ from an equilibrated section diagram. Test whole-structure equilibrium before imposing restraint rows. For
every rigid translation or infinitesimal rotation $z$ the unconstrained
$Kz=0$ and symmetry give $z^\top(f+r)=0$. A unit translation reads
the corresponding force sum. For rotation about axis $a$ the virtual
nodal motion is $(a\times x,a)$ at position $x$. Its work against
force and couple $(F,M)$ is $a^\top(x\times F+M)$. Omit the rotational
entries at a truss joint. Use linear interpolation for axial displacement and twist. For a fibre $(y,z)$ the longitudinal
strain is axial strain minus $y$ times local y-deflection curvature
minus $z$ times local z-deflection curvature. Multiply by $E$ for normal
stress. Report torque and twist rate, without inferring a torsional
stress field from $J$ alone. Show actual values alongside any exaggerated
display. The default stations are 0, 1/2 and 1. A reported discrete peak
is over the specified station and fibre set, with deterministic ties.

## ST-M08 · Sensitivity and selection

With geometry and Poisson ratio fixed, the four constitutive factors
are $EA/L$, $EI_y/L^3$, $EI_z/L^3$ and $EJ/[2(1+\nu)L]$. In each
factor $cES$ the first variation is $c(S\,dE+E\,dS)$. Multiply the
same element template by that scalar and scatter as in M03. A density
edit changes no stiffness. The gravity term varies as
$(A\,d\rho+\rho\,dA)a_g/10^6$ before the unchanged load projection.
For load scale $\lambda$, multiply the whole applied load including
gravity by $\lambda$, keeping prescribed motion fixed. Its derivative
is the unscaled load. Apply
$A_p=P^\top K_p P,\ F_p=P^\top(f_p-K_p g)$ for each parameter.
Explicit terms of a changing observation enter by the same product
rule. In particular $(\ell^\top x)_p=\ell^\top x_p+\ell_p^\top x$.
A single parameter change by $h$ in this family is affine in the
operator and applied loads. Hence
$(A+h A_p)(x_{\rm new}-x)=h(F_p-A_p x)$, an independent check on a
finite alternative. Use fresh coefficients for simultaneous changes.

For fixed connectivity, differentiable coefficients and stable $A$,
form $A_p,F_p$ by the product rule including loads and the lift.
The first-order coefficient of $(A+t A_p)(x+t x_p)$ is
$A x_p+A_p x$ and the remainder is $t^2 A_p x_p$. Thus solve
$A x_p=F_p-A_p x$. For a fixed linear probe $\ell$ the adjoint
$A^\top v=\ell$ gives the same response derivative by
$v^\top A x_p=v^\top(F_p-A_p x)$. Include any explicit probe derivative.
For fixed load and zero lift, compliance sensitivity to axial stiffness
is $-(b^\top x)^2$. S27's switch-weight derivative of $p+q/D$ is
$-z_j H q/D^2$ for sign $z_j$. Never label it a finite replacement.

For a candidate compare actual fresh objective values with the base.
Use compliance, absolute specified displacement, or maximum absolute
stress across the declared observations. A bar contributes its signed
axial stress once even when its section has no fibres. A frame contributes
normal stress at every requested station and recovery fibre. Compare
magnitudes and retain all tied locations in declaration order. With
no applicable observation the stress objective is unavailable. Exclude
the row for this metric and retain its diagnostic. Improvements are base minus candidate. Mass is
$\sum_e \rho_e A_e L_e$. Rank descending improvement or improvement
divided by positive added mass or cost. Positive denominators permit
cross multiplication. Reject nonpositive denominators for that metric
only. Require both budgets when supplied. Use ascending ASCII candidate
ID for exact ties. Display all ties. Overlapping uncertified intervals
do not establish a winner. Require a positive improvement before
automatic acceptance. A named choice may have any gain. Select the
unique matching ID in the screened list, even within a tie. Reject an
absent match. Never rank a failed solution. Apply the [A03](architecture.md)
study check before ranking and its full order check before either choice.

## ST-M09 · Preservation over time

At each action boundary retain canonical model, IDs, units, user order,
load definitions, input history, named revisions, requested observations
and decision criteria. Each physical job must pass M01–03. Each stored
answer must recover the unique full solution, with exact keys for its
current model. Empty caches are always valid. Every request and report
is a deterministic observation of the state, including repeated reads.
A fresh valid job is an entry witness. For every accepted change:

1. Determine all affected element, load, constraint and partition keys.
   For the T08 split let $c$ indicate any nonzero cross entry and $K_i$
   be the full local input. Store no private key when $c$ holds. Mark
   block $i$ dirty if $c_{new}$ or $c_{old}$ holds or $K_i$ changes.
   Thus a clean slot belongs to two legal splits with equal keys.
   Insertion retires every private response and removal starts cold.
   In a hierarchy include child keys and layout at each ancestor.
   Preserve a factor only
   with unchanged operator and ordering. Reuse load-dependent quantities
   only for matching right-hand sides.
2. A kept local value is an evaluation of the same function of the same
   inputs. Rebuilt values are fresh by construction. M04–06 prove that
   prepared solutions decode to the M03 solution. M07–08 then give
   the same observations. An independent alternative never mutates the base.
3. A rejected change reports its status and preserves the committed
   physical model. Failed alternatives are visible. A restore reloads
   validated physical records and rebuilds transient data. Induction
   over actions preserves every prefix, including a saved prefix followed
   by a resumed suffix.

The [session proofs](../formal/Structures/Session.lean) derive dirty
coverage for this split. General replay requires coverage at every
level, validated jobs, complete input records and equal classification
of errors. [M14](decisions.md) treats ranking dependencies separately
from the physical revision. A02–04 and T12–20 test those links.

## ST-M10 · Accuracy and uncertainty

Use exact rational identities whenever geometry, properties and loads
permit. Canonical decimals denote rationals. General directions and roots
need certified bounds. Enclose square roots by nonnegative rational
endpoints whose squares bracket the radicand. Refine by bisection.
For a positive irrational root the certificate is the pair of squared
inequalities. Every nonnegative rational below the lower endpoint
has square below the radicand, and every rational above the upper
endpoint has square above it. This brackets the root by its order cut,
without positing a rational root. For example $1414213562/10^9$ and
$1414213563/10^9$ bracket $\sqrt{2}$. T09 uses the same construction
for $h=1/\sqrt{2}$ with bounds $707106781/10^9$ and $707106782/10^9$.
Start with integer ticks 0 and $10^9$. Test the lower middle tick $m$
by comparing $2m^2$ with $10^{18}$. The bracket shrinks to at most
half its old width rounded up in ticks. A two-step budget cannot decide
$h>7/10$, while a one-tick bracket decides it. Keep an exact endpoint
if attained. Use a finer lattice if required.
At each rational endpoint $t$, the diagonal discrepancy satisfies
$2t^3-t=(2t^2-1)t$. Use the bracket throughout the scatter. Both bars have
$E=A=1$. The diagonal is $2h^3=h$ and the mixed terms cancel.
For displacement $(x,y)$ the stresses $(x+y)/2,(-x+y)/2$ give total
force $(hx,hy)$.

For irrational data interpret each root by the nested rational cuts.
Enclose the polynomial expressions at each refinement using rational
intervals. Each finite interval operation contains every admissible
rational approximation, hence also the limiting value in the closed
outer box by continuity. Only divide once the denominator box excludes
zero. Retain exact signs and outward conversion across the public API.
The kernel proves the rational containment steps. Passage to real limits
is the interpretation of those cuts, outside the machine model.

Propagate intervals with directed outward bounds for addition, subtraction,
products (minimum and maximum of four corners) and division only when
zero is excluded. For positive denominator interval $[r,v]$ and
numerator $[l,u]$ verify a quotient bound $[p,q]$ by checking
$p d\le l$ and $u\le q d$ for $d=r,v$. For a negative denominator swap
$p$ and $q$ in these checks. Recompute a disputed sign, pivot, endpoint or ranking
with tighter bounds. Return unresolved if the cap is reached. Report
actual widths. Never redefine the physical geometry by rounding it.

For a trial $\tilde x$, independently enclose $r=F-A\tilde x$. One
permitted test uses a checked approximate left inverse $M$ with
$q=\|I-MA\|_\infty<1$. For error $e=x-\tilde x$,

$$
e=Mr+(I-MA)e,\qquad
\|e\|_\infty\le \|Mr\|_\infty/(1-q).
$$

Use absolute row sums and consistent unit scaling. Include construction
uncertainty in all products. Alternatively use verified interval elimination
with positive pivot bounds. Push solution boxes through every recovery
expression. If a member load or a probe changes, recalculate its error too.
Each edit recertifies against the actual full matrix, avoiding unchecked
accumulation. [T13](verification.md) defines the numeric test. These
calculations concern the specified discrete equations. They do not
establish continuum discretization error or physical safety.

## ST-M11 · Worked examples and bridge

### Four guided bars

Use two parallel load paths in a planar guide. In declaration order
`end`, `upper`, `lower`, `leftU`, `leftL` have x coordinates
4,000, 2,000, 3,000, 0, 1,000 mm respectively. All y coordinates
are zero and restrained. Fix x at both left nodes. Upper and lower
are path names. The bars overlap in this projection, with connectivity
only at named endpoints. Separate their labels in drawings. Connect
`leftU–upper`, `upper–end`, `leftL–lower` and `lower–end`, in that
order with IDs `u0`, `u1`, `l0`, `l1`. Give each its own material and
section with $E=200$, $\nu=3/10$, $\rho=1/40000$, areas 20, 20, 20,
10 mm². Each stiffness is 2 kN/mm. The optional `link` joins upper
to lower with area 10 and the same material. Prescribed motion in
T08 is +1 mm at leftU only.

Use +4 kN along x at `end`, `upper` and `lower` as three independent
cases in that order. Use the end case by default. A campaign varies
one stiffness at a time by removal, $3E/2$ or $3E$. Only the dedicated
T08 gravity case uses body forces. Give `u0` the stated density and
the others zero. Use acceleration $2\cdot10^6$ mm/s² along x plus
the end case. The initial mass of `u0` is 1 kg. Doubling its area
changes each end share from 1 to 2 kN. Order the three free x entries
as declared above. The unedited free matrix is

$$
\begin{bmatrix}4&-2&-2\\-2&4&0\\-2&0&4\end{bmatrix}.
$$

The load $(4,0,0)$ gives $(2,1,1)$ mm. The two left bar directions
have responses $(2,3,1)/8$ and $(2,1,3)/8$. Increase the upper left
stiffness to 6. The condensed stiffness is $5/2$ and the field is
$(8/5,2/5,4/5)$. Remove that bar instead to obtain $(4,4,2)$. Remove
both left bars to lose restraint. Reinforcing both gives
$(4/3,1/3,1/3)$. A cross-link of stiffness 2 between the two midpoints
of the upper-only reinforced case destroys private separation.

Write $(y,x,z)$ for end and two midpoint displacements, $(p,q)$ for
the two left stiffnesses and $k$ for the link stiffness. The right
bars retain stiffness 2. Scatter each spring between two free nodes
by adding its stiffness to both diagonals and subtracting it from
both cross entries. A fixed left end contributes only to its free
diagonal. For $(p,q)=(6,2)$ the edit $k=0\to2$ leaves both local keys
unchanged but creates private entries $-2,-2$. The old field has
residual $Ku-f=(0,-4/5,4/5)$ kN. For an independent check sum the
fixed-end forces and subtract the two midpoint balance equations.
Then $p x+q z=4$, $(p+2+2k)x=(q+2+2k)z$ and $2y=2+x+z$. With
$a=p+2+2k$, $b=q+2+2k$ this gives $(x,z)=4(b,a)/(pb+qa)$ when
the denominator is positive. The new field is $(14/9,4/9,2/3)$ mm.
Removing the link gives the original reinforced field again.

### Bridge512

For panel count $p$ a positive multiple of 16 use stations $j=0,\dots,p$.
Nodes `bottomJ` and `topJ` (replace J with unsigned station number) are
at $(4000j,0)$ and $(4000j,3000)$ mm. Vertical `vJ` joins bottom to top.
In panel $j<p$ connect like levels to the next station by `bottomRailJ`
and `topRailJ` and opposite levels by `diagUpJ` and `diagDownJ`, oriented
in increasing x. No joint at a crossing. Use $E=200$, $\nu=3/10$,
$\rho=785/10^8$ and areas 320, 270 and 625 mm² for chords, verticals
and diagonals respectively. Stiffnesses are 16, 18 and 25 kN/mm.
Pin bottom0 and restrain vertical translation on the bottom every eight
panels thereafter. DOF order at each station is bottom x,y then top x,y
omitting prescribed entries. The generator accepts other sizes for T17.

A zero-extension motion has constant bottom and top horizontal
translations $x,y$ by the chords and equal vertical motion $v_j$
at both levels of each station. One diagonal forces
$3(v_{j+1}-v_j)=4(x-y)$. The pin and first roller force $x=y=0$ and
all ordinates zero. This proves positive definiteness for every positive
set of stiffnesses. C also checks the base pivots in exact arithmetic.

Use the `port` case, one downward kN at `top256` for $p=512$ with gravity
off. Its adjacent vertical at station 256 has its bottom y fixed.
The signed extension direction is opposite to the load vector $b$, so
the update outer product remains $bb^\top$. For $Aw=b$ let
$H=b^\top w$ and $a=1/H$. The exact preparation checks $a>9$.
For index $i$ from 0 to 4095, least significant bit first, use

$$
t_i=\sum_{j=0}^{11} (2\,\mathrm{bit}_j(i)-1)\,2^j/512
=(2i-4095)/512 .
$$

All new stiffnesses $18+t_i$ remain positive. The one-coordinate
response of a unit force against stiffness $a+t_i$ is
$y_i=1/(a+t_i)=H/(1+t_iH)$. Recover $x_i=(y_i/H)w$.
Substitution yields $(A+t_i bb^\top)x_i=(y_i/H+t_i y_i)b=b$.
Thus every ordered displacement is available from one unchanged shape
in this particular load case. For a general load the two independent
base solutions in M05 are necessary. For geometries or loads outside
the family use the complete revised system.

## ST-M12 · Arithmetic and capacity

Count a scalar add, subtract, multiply or divide as one. Count two for
a multiply followed by subtraction regardless of instruction fusion.
Indexing, comparisons, validity checks, memory and integer limb work
are separate. The baseline uses a complete sparse LDLᵀ substitution
for each revised stiffness, as specified in T02. It visits every
strict factor position twice and divides once per free coordinate.
Charge **zero** to baseline refactorization in this comparison. No
inverse is formed. For a structural pattern with $d$ strict positions
the count is $n+4d$. Generic symbolic factor storage includes input
positions. The proof assumes this specified method and no pruning of
visits. This bound does not apply to all possible algorithms.

With 512 panels there are 1,026 nodes, 2,561 members and
$2052-66=1986$ free coordinates. Each of 64 spans has six panels
whose ends avoid supports. Both diagonal members in each of these panels
give four distinct nonzero cross-node entries per diagonal in a strict
triangle. No other member couples that pair. Thus $d\ge3072$ regardless
of elimination order with symbolic fill retained. C counts **5,311**
nonzero strict positions before fill on the actual job. The banded
oracle also counts visits to explicit zeros.

S27 builds and observes the one-coordinate family once. A call evaluates
the denominator using 12 signed accumulations and a linear probe with
one division and one addition. No full vector is requested in this count.

| Boundary | Repeated scalar work |
| --- | ---: |
| Analytic sparse substitution floor | $4096(1986+4\cdot3072)=58,466,304$ |
| Assembled sparse substitution floor | $4096(1986+4\cdot5311)=95,150,080$ |
| Executed conventional band substitutions | $4096(57482)=235,446,272$ |
| Prepared S27 probe | $4096(12+2)=57,344$ |

Require the analytic inequality $601 C_{\rm probe}<C_{\rm sparse}$
and require the measured structure to satisfy its premises. The
conservative ratio exceeds 1,019. The assembled lower bound exceeds
1,659. The C counter for the band solver is a separate diagnostic.
Exclude both preparations and verification here. Include them at
their appropriate boundaries in T18–19. The 601× threshold cannot be
substituted by capacity, setup savings or a different output.

**Cost ledger.** Assembly visits the squared local DOF count per element.
Store both triangles and labels, row pointers and an ordering. For
later counts $c_i$ budget $O(n+\sum c_i^2)$ arithmetic for numerical
factorization, $O(n+\sum c_i)$ for a solve and corresponding factor
storage. Include symbolic fill and planning. A level of M04 stores
$b^2+\sum_i(k_i^2+2k_i b)$ coefficients before loads, workspaces and
retained recovery. Dense local elimination costs order
$\sum_i(k_i^3+k_i^2 b+k_i b^2)$ plus $b^3$ at the boundary. Sum over
levels rebuilt. A widening interface can eliminate the advantage.

For M06 charge all $r_c$ direction solves, load solves and, for explicit
dense directions, order $n r_c^2+r_c^3$ correction arithmetic and
$O(nr_c+r_c^2)$ additional entries. Count the base separately, including
the dense copy and cubic checks if using R08. For M05 full recovery
touches all requested coordinates. A full study storing every field
requires output proportional to cases times field size. Charge every
case and all scans for maxima. No constant-cost claim applies there.

Charge the complete job on both routes.

$$
C_{\rm cold}=C_{\rm input}+C_{\rm setup}+\sum_i
(C_{\rm edit}+C_{\rm solve}+C_{\rm recover}+C_{\rm output})_i+C_{\rm close}.
$$

For fractions track denominator clearing, pivot and
temporary widths. After clearing row denominators, a minor of order $k$
with integer magnitudes below $2^B$ is bounded by $k!2^{kB}$ by expansion.
Include augmented columns, unnormalized products and GCD scratch. Count
each distinct live allocation at every allocation boundary including
simultaneous old and new states, host copies, library handles, workspaces
and export buffers. Peak is the maximum of these sums. Record process
peak, context peak, retained disk bytes and charged work independently.

## ST-M13 · Connected calculation checks

The [operation index](operations.md) connects the product to the
corresponding constructions and cost boundaries. [T21](verification.md)
tests the following steps with exact rational arithmetic.

**Axes and certified solves.** From the endpoint difference $(1,2,2)$
and reference $(3,3,0)$, project off the first axis, normalize the
remainder and form the right-handed cross product. The three rows
are $(1,2,2),(2,1,-2),(-2,2,-1)$ divided by three. Check all nine
inner products, the zero difference and the parallel reference. T07
uses these rows to check actual force and moment transfer.

For $R A R^\top=L D L^\top$ let $U=L^\top R$. Verify $A=U^\top D U$,
the dual action of the transpose and a left inverse of $U$ from unit
triangular substitution and inverse permutation. A nonzero free motion
has a nonzero transformed component. If all pivots are positive then
$\sum_i D_i(Ux)_i^2>0$. Forward, diagonal and backward substitution
therefore recover the unique field. With a first pivot $a>0$, coupling
$b$, last diagonal $c$ and load $(f,g)$, take $l=b/a$, $d=c-lb$,
$y=(g-lf)/d$ and $x=(f-by)/a$. This is one scalar Schur step of M04.
Use interval arithmetic from M10 with a strictly positive lower endpoint
on each pivot. With $a=4,b=-1,3\le c\le31/10$ and $(f,g)=(1,2)$
obtain $17/38\le x\le5/11$ and $15/19\le y\le9/11$. The extrema
agree with Cramer's rule at opposite ends of the interval.

For the exact $c=3$ endpoint use trial $(45/100,82/100)$ and
$M=\operatorname{diag}(1/4,1/3)$. The row sums of $I-MA$ are $1/4$
and $1/3$, the largest absolute component of $Mr$ is $1/200$ and
the radius is $3/400$. For a general finite system take a coordinate
attaining the absolute error maximum, with zero for the empty system.
Apply the row estimate in M10 to both signs. The resulting inequality
$d\le r_*+q d$ certifies every component using any outward bound
$B\ge0$ with $r_*\le(1-q)B$. The certificate uses no known solution.
Compare to the exact solve separately. Identity preconditioning fails
here, a zero trailing pivot fails the positive-pivot check and a threshold
inside a box leaves a decision unresolved.

**Port from a solved direction.** Assemble M11's guided bars in
$(\mathrm{end},\mathrm{upper},\mathrm{lower})$ order. Under a unit
upper load the solution is $w=(1/4,3/8,1/8)$ and $H=w_2=3/8$ using
one-based indexing here. Obtain these values from R05. Change the
first member by $t=(2i-4095)/4096$ for $0\le i<4096$. Its stiffness
remains positive. Supply $1/H$ and signed weights $2^j/4096$ to R07.
Read $y$ from R11 and recover $(y/H)w$. Check the three free equations
by direct element forces. This is the same port construction as T02,
at a scale where the complete pipeline is visible in C. T02 retains
its larger grid, independent host solve and original arithmetic target.

**A coupled change under load.** Use two unit bending spans, with
unit base $EI$, clamp data $(1,0)$ and tip force 6. Double first-span
$EI$ and double its uniform weight load from 12 to 24. The other span
has no distributed load. In free order $(v_1,\theta_1,v_2,\theta_2)$
the first two unit vectors form both $U$ and $V$. The new element
contributes the free increment and the effective load changes as follows.

$$
C=\begin{bmatrix}12&-6\\-6&4\end{bmatrix},\qquad
F=(18,-7,6,0)^\top,\qquad F'=(36,-14,6,0)^\top.
$$

Use R05 on the old factor with $F'$ and each column of $U$. Form
$W=A^{-1}U$ and $x=A^{-1}F'$. Pass those actual values to R08.
Independently form $I+CV^\top W$ and $CV^\top x$ for R09 and lift
$x-Wz$. Fresh assembly must give zero residual. The joint carries
generalized force $6+24/2=18$ and moment $6-24/12=4$. The first
span gives $1+(18/3+4/2)/2=5$ and $(18/2+4)/2=13/2$. The second
adds tip increments 2 and 3 after rigid transport, giving
$(5,13/2,27/2,19/2)$. Omitting the new line load or the changed
support lift cannot reproduce these four values.

## ST-M14 · Connected decisions

The [material, load, ranking and replay derivation](decisions.md) is
part of this specification. It covers a weighted load with one prescribed
lift, mass and cost decisions, complete tie order and reconstruction
from a saved physical state.
