# Verified linear solves and network observations

Use [S68](../specialists/S68.md) for a rectangular least-squares problem.
For square systems, [S69](../specialists/S69.md) and [S70](../specialists/S70.md)
return bounded-iteration proposals. [S74](../specialists/S74.md) also accepts
a proposal from your own solver. [S75](../specialists/S75.md) answers queries
on a network without forming the full inverse.

Supply exact rational coefficients in row-sorted CSR and use
`vector.number@1` over Q with labels 0 through length − 1. The network instead
takes an edge list. All arithmetic below is rational. Counts of scalar operations
exclude integer widths, storage for limbs, setup, planning and output decoding.

## Reading a solver report

For dimension n, read entries with `vector.entry`. The solver reports have
n + 3 entries. An exact guarantee means that the iterate, residual and bound
are computed exactly. **Compare entry n + 2 with the application's absolute
error tolerance before accepting the iterate.** A successful call can return
a large error bound. A zero bound certifies the solution.

| Entry | S69 | S70 and S74 |
| --- | --- | --- |
| 0 through n − 1 | Proposed coordinates x | Proposed coordinates x |
| n | ‖b − Ax‖∞ | ‖b − Ax‖∞ |
| n + 1 | Positive dominance margin μ | Contraction factor q below one |
| n + 2 | ‖b − Ax‖∞ / μ | ‖M(b − Ax)‖∞ / (1 − q) |

The vector infinity norm is the largest absolute coordinate. The induced
matrix norm is the largest absolute row sum. A small residual can accompany
a large solution error when the inverse amplifies that residual.

Both iterative methods start from zero. Set the optional positive U64
`bits` attribute to limit the rational widths used by the iteration. It
defaults to 64. This is a size limit, not a floating-point precision setting.
A wider limit can substantially increase the work and storage reserved even
for short runs. S74 has its own verification budget. `MESH_BUDGET` means a
resource limit prevented completion. `MESH_GUARANTEE` means the requested
mathematical guarantee could not be established. Neither gives a usable report.

## S68 · Sparse least squares

Call `linear.qr_factor` with a rational m by n CSR design A and a
`linear.qr_schedule@1` handle. Require 0 < n ≤ m. The schedule specifies a
permutation of the columns and a sparse assembly front for each step.
Each front lists the physical row positions it can occupy and earlier steps
whose orthogonal columns it can use. Include every earlier front touching
the original column and all rows of every listed predecessor. Overestimates
increase work and storage. Missing structural contributions are rejected.

In step order the factor stores A[:,order] = U R with R unit upper triangular
and UᵀU = D positive diagonal. For each earlier column uᵢ, subtract its
projection from the current column, recording the projection coefficient in
R. The remaining column uⱼ has squared norm Dⱼ. A zero value prevents a
full-rank solve. Exact positive values can be arbitrarily small within the
coefficient budget. This check gives no floating-point conditioning guarantee.

| Request | Result |
| --- | --- |
| `linear.qr_apply` | Ux in physical row order |
| `linear.qr_transpose` | Uᵀb in step order |
| `linear.qr_norms` | Diagonal of D in step order |
| `linear.qr_solve` | Solution of Rz = D⁻¹Uᵀb restored to original column order |

The normalized thin factors are U D⁻¹ᐟ² and D¹ᐟ² R. Keeping the squared
norms avoids irrational square roots. Orthogonality makes Uᵀ(b − A x) zero
at the least-squares solution. Reuse the same factor for additional loads.

For rows (1,1), (1,0), (0,1), the two fronts can use rows (0,1) and
(0,1,2) respectively, with step 0 a predecessor of step 1. The squared
norms are 2 and 3/2. The load (3,1,2) gives (1,2). Adding (1,−1,−1)
to that load leaves the fit unchanged because the addition is orthogonal
to both columns.

With aⱼ listed rows and pⱼ predecessors, allow O(Σ aⱼ(1 + pⱼ))
projection arithmetic, plus schedule and structural checks. A dense panel
of a rows and b columns therefore takes O(ab²) scalar work. The stored
factor includes the schedule, listed rows, triangular coefficients and norms.
A sparse input alone gives no fill bound.

## S69 · Preconditioned conjugate gradients

Pass A and b to `linear.cg`. Use U64 attributes `iterations` from 1 to n
and `jacobi` equal to 0 for identity or 1 for diagonal scaling. Mesh checks
symmetry and computes

    μ = minᵢ (Aᵢᵢ − Σⱼ≠ᵢ |Aᵢⱼ|).

A positive margin certifies positive definiteness and positive Jacobi entries.
For the error e choose an index where |eᵢ| = ‖e‖∞. The triangle inequality
gives |(Ae)ᵢ| ≥ μ ‖e‖∞. Applying this to the freshly computed residual
gives the reported bound. The test is sufficient and can reject a positive
definite matrix. In that case consider [S67](../specialists/S67.md).

For A with rows (4,1) and (1,3), b = (5,4) and two Jacobi-preconditioned
steps, the report is (1,1,0,2,0). Each step takes O(nnz(A) + n) arithmetic
and uses O(n) temporary coordinates. Charge the symmetry and margin check,
preconditioning and one final sparse residual calculation as well.

## S74 · Verify an approximate inverse and proposal

Import `linear.inverse@1` with matching nonempty square CSR matrices A and M.
Call `linear.certify_inverse` on the pair, b and the proposed x, in that order.
Import alone does not certify M. The verifier computes q = ‖I − MA‖∞.
For q < 1, MA and hence A are invertible. Writing r = b − Ax gives

    e = (I − MA)e + Mr
    (1 − q) ‖e‖∞ ≤ ‖Mr‖∞.

For A with rows (2,1) and (0,2), M = I/2 and b = (3,2), a proposal
(0,1) gives r = (2,0), q = 1/2 and error bound 2. The true solution
is (1,1). A perfect proposal still fails this certificate if q ≥ 1.

The verifier accumulates one product row at a time. Include both sparse
matrix-vector products, O(n) scratch cells and all pairs contributing to
MA. A product row can be dense. A contraction factor near one makes
the bound sensitive to the remaining preconditioned residual.

## S70 · Restarted GMRES

Call `linear.gmres` with the S74 pair and b. Set U64 `restart` from 1
to n, positive `cycles` and `reorthogonalize` to 0 or 1 for one or two
passes. M participates in the final certificate. The Krylov iteration uses A.

Each cycle begins from b − Ax. Orthogonalize the images of Krylov
directions and apply the same operations to their preimages. Projecting
the residual along each orthogonal image minimizes the Euclidean residual
on the current search space. A restart discards the bases. In exact
arithmetic a second pass should leave orthogonal directions unchanged.
The final error certificate uses infinity norms as described above.

For j cycles of length m, allow O(j(m nnz(A) + m²n)) arithmetic and
O(mn + m) stored coefficients for the paired bases and norms. Add the
S74 verification cost. Restarting can stagnate. For a quarter turn with
rows (0,−1), (1,0) and b = (1,0), one-step cycles produce zero updates.
Taking M = Aᵀ gives q = 0 and a verified error of one despite the unchanged
iterate.

## S75 · Anchored Laplacian observations

Import `linear.laplacian@1` with at least two vertices and a zero-based
anchor. List each undirected edge once with a positive conductance. Parallel
edges add. Self-loops are rejected. Every edge of weight w adds w to both
diagonals and −w to the two off-diagonal entries before grounding.

The anchor has potential zero. On the remaining vertices the quadratic
form is Σ wᵢⱼ(xᵢ − xⱼ)², counting each edge once. A connected graph
therefore gives a positive definite grounded matrix. A disconnected
component away from the anchor gives a null vector and prevents preparation.

Import groups contributions in O(V + E) structural work and uses
[S66 and S67](exact-systems.md) in natural vertex order. The grounded
bandwidth limits the symbolic fill reservation. Wide bands and exact
coefficient growth can still be expensive. Retain the network to reuse
its factor. Each observation performs a sparse solve and O(V) additional work.

| Request | Additional inputs and result |
| --- | --- |
| `network.potential` | Balanced load b and U64 `vertex`. Return that vertex's potential. |
| `network.energy` | Balanced load b. Return bᵀx, the dissipated power. |
| `network.resistance` | U64 `source` and `sink`. Return the voltage drop for one unit of current. Equal endpoints give zero. |

Supply every coordinate of b including the anchor. Balance requires Σ bᵢ = 0.
Two unit edges in parallel followed by a unit edge in series have effective
resistance 3/2. Injecting two units at one end and withdrawing two at the
other gives power 6, independent of the anchor.
