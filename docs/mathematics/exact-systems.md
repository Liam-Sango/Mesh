# Exact linear systems

Use a prepared operator when the matrix stays fixed across loads. For
`linear.solve`, pass the prepared handle first and a `vector.number@1`
right-hand side second. Use domain Q and labels 0 through n − 1 in order.
Read the returned vector with `vector.entry`. A vector label names a coordinate
in the original system, even when the factorization permutes the coordinates.

All arithmetic below is exact. Operation counts exclude integer widths,
validation, indexing, planning, allocation and decoding. A budget refusal
does not establish singularity. In particular, planning may reserve space for
larger intermediate coefficients or more fill than the actual calculation uses.

## S71 · Fraction-free elimination

Import [a square matrix](../specialists/S71.md) with `linear.bareiss@1`.
Preparation multiplies each row by the product of its input denominators.
Write R for this diagonal scaling. On the integer matrix RA, choose a nonzero
pivot in the current column, exchanging rows as needed. For the trailing
matrix, with p the pivot and q the previous pivot (initially one), update

    a[i,j] ← (p a[i,j] − a[i,k] a[k,j]) / q.

The determinant identity for bordered minors makes this division exact.
Mesh checks integrality. The last pivot divided by the product of row scales
and corrected for the parity of exchanges gives det(A). If no pivot exists,
`linear.determinant` returns zero and `linear.solve` refuses the inverse query.
For example, the rows (0, 1/2) and (3, 1) require a swap. The determinant
is −3/2, and the load (1, 8) gives (2, 2).

A solve clears the load denominators, applies the row scales, replays the
pivot exchanges and eliminates the load. Back substitution recovers scaled
integer numerators before rational division. The handle retains the factors
for later calls. Allow O(n³) arithmetic at import, O(n²) per solve and O(n²)
stored coefficients. If cleared entries use B bits, the product of row norms
bounds minor widths by O(n(B + log n)). Include the augmented column, row
scales and temporary products. Coprime denominators can make B large.

## S64 · Verified changes of basis

Supply A, U, V and a partition of the transformed coordinates to
[`linear.blocks@1`](../specialists/S64.md). Import checks VU = I and computes
D = VAU. Every entry outside the indicated diagonal blocks must be zero.
Since the matrices are square, A = UDV. Mesh retains the transforms,
blocks and their factors. It does not search for a basis.

| Operation | Calculation |
| --- | --- |
| `linear.block_apply` | U D (V x) |
| `linear.solve` | U D⁻¹ (V b) |
| `linear.block_trace` | Sum of block traces |
| `linear.determinant` | Product of block determinants |

For A with rows (2, 1) and (0, 3), take U with rows (1, 1) and (0, 1).
Negating the upper off-diagonal entry gives V. The resulting singleton blocks
are 2 and 3. The load (3, 3) gives (1, 1). If any block is singular, only
the solve requires refusal. Dense verification costs O(n³) arithmetic and
factor preparation adds O(Σ bᵢ³) for block widths bᵢ. Allow O(n² + Σ bᵢ²)
per vector, including both dense transforms.

## S66 · A symbolic elimination order

Start with [S21 CSR](../specialists/S21.md) and call
[`linear.elimination_pattern`](../specialists/S66.md). Give `order` as
a permutation of the vertex IDs, first eliminated first. Structure must
be symmetric. The optional `width` is an upper limit on later neighbours
per vertex, at most n − 1 for n positive. Without a tight limit the planner may reserve a dense triangle.

Eliminating a vertex connects its later neighbours into a clique.
Mesh finds the same columns by following ancestor paths from earlier
neighbours of each row. The first later position reached in a column
is its parent. Counts cᵢ exclude the diagonal. The pattern stores
O(n + Σ cᵢ) positions. The squared counts bound the work of later updates.
Different orders can produce very different patterns. Eliminating the
centre of a three-leaf star first gives counts (3, 2, 1, 0), while eliminating
the leaves first gives (1, 1, 1, 0).

`linear.describe_pattern` returns a Z vector in this order.

1. Dimension, strict lower positions after fill, added positions, maximum
   later count and Σ cᵢ².
2. One triple per elimination position containing original vertex ID,
   parent position (n for a root) and cᵢ.
3. Each column's cᵢ sorted later positions, concatenated in column order.

## S67 · Reusable sparse factors

Call [`linear.ldlt`](../specialists/S67.md) with a rational CSR matrix
and an S66 pattern. Every required position must fit the pattern. The two
triangles must agree numerically. With P the supplied ordering, Mesh forms
P A Pᵀ = L D Lᵀ, where L has unit diagonal and D has positive pivots.
A zero or negative pivot fails the guarantee. There is no numerical pivoting
or tolerance. Keep the returned `linear.ldlt@1` handle.

For every load, solve Lz = Pb, Dw = z and Lᵀu = w, then return Pᵀu.
For rows (2, 1) and (1, 2), eliminating vertex 1 first yields pivots 2 and
3/2. The load (4, 5) gives (1, 2) in original order. Check with S21
`linear.apply`. Arithmetic for factorization scales with n + Σ cᵢ² and
a solve with n + Σ cᵢ. Storage includes the symbolic positions even when
a numerical entry cancels. For a tridiagonal matrix and a single load,
also consider [S22](../specialists/S22.md).

## S72 · Condense a block arrow system

Supply [`linear.schur@1`](../specialists/S72.md) with the boundary first.
For boundary y and interiors xᵢ, the equations are

    B y + Σ Dᵢ xᵢ = g
    Aᵢ xᵢ + Cᵢ y = fᵢ.

Pack row-major B followed by each triple Aᵢ, Cᵢ, Dᵢ. Cross-interior
couplings cannot be encoded. Order the load as g followed by each fᵢ.
For each interior, factor Aᵢ once and solve for Wᵢ = Aᵢ⁻¹Cᵢ and
zᵢ = Aᵢ⁻¹fᵢ. Substitution gives

    S = B − Σ Dᵢ Wᵢ
    h = g − Σ Dᵢ zᵢ
    S y = h,     xᵢ = zᵢ − Wᵢ y.

`linear.condense` returns the augmented matrix [S | h] flattened in row
order, with b + 1 entries per row. A singular S can still be inspected.
`linear.schur_solve` returns y by default. Set `block` to a zero-based
interior index to return only that xᵢ. Each call recomputes condensation.
Supply at least one positive-size interior. A selected interior uses local
labels starting at zero.
A singular Aᵢ prevents condensation, even if the full system is invertible.

For B = 5, two scalar interiors 2 and 3, all couplings one and load
(14, 6, 8), S = 25/6 and h = 25/3. The boundary and both interiors equal 2.
At boundary width b and local sizes kᵢ, allow O(Σ(kᵢ³ + kᵢ²b + kᵢb²))
arithmetic and another O(b³) for a solve. Storage includes the supplied
blocks, a dense boundary system, local workspace and responses for the
selected interior. Reassess b and coefficient growth at each level of
any nested reduction.
