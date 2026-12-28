# Compact matrix kernels

## S20 · Low-rank factors

`linear.low_rank@1` stores row-major factors U and V for A = U Vᵀ.
Apply evaluates `U(Vᵀx)`. Transpose exchanges factors and addition concatenates
columns. To compose with `B = PQᵀ`, compute `AB = U(VᵀP)Qᵀ`. For square
matrices, the trace is `Σᵢ Σⱼ Uᵢⱼ Vᵢⱼ`. Composition materializes only the r×s cross-factor and performs
O((N+M)rs) arithmetic. These identities follow by distributivity. Rank and
coefficient bounds are checked before execution. No dense matrix is built.
Each output of apply or composition is a sum of at most `M × r` triple
products. Its integer width includes both factors' widths and the logarithm
of the number of terms. For rational inputs the common denominator uses one
row of U, the relevant block of V and one column of the other operand.
The 1,024-by-1,024 learning example exercises the integer width bound on a
32-bit build while keeping all factors and outputs inside the 4 MiB cap.

## S21 · Compressed rows and columns

`linear.csr@1` stores sorted unique row entries and rejects explicit zeros.
Apply checks the vector's column labels and scans stored entries. Transpose
counts and scatters by column. Addition
merges rows and removes zero sums. Composition accumulates each row in a
bounded sparse list, checks an upper bound on fill, and sorts the result.
Its conservative search bound can reject products whose actual fill is small.
`linear.csc@1` accepts sorted column-compressed data and converts it by the
same bounded transpose into canonical CSR.

For an `N × K` matrix with `a` entries and a `K × M` matrix with `b` entries,
at most `r = min(N, a)` rows and `c = min(M, b)` columns can contribute.
Composition reserves up to `r c` positions and visits at most
`min(a c, b r)` compatible products. The work bound includes linear
searches within a row, zero removal and insertion sorting.

Strictly increasing column indices limit each dot product to
`t = min(K, a, b)` contributions. For positive `t` and input magnitude
widths `p` and `q`, the integer sum needs at most
`p + q + ceil(log₂ t)` bits. For rational inputs the corresponding bound
is `t (p + q) + ceil(log₂ t)` because each contribution can supply a
distinct denominator. A zero contribution count needs no products.
Application to a vector uses the same width calculation with at most
`min(K, a)` contributions per row.

CSR and CSC admission charges row boundaries, index validation and index
copies. Transpose reserves the row offsets, index and coefficient payload
initialization, its two counting and scatter passes, the temporary column
cursors, and exact coefficient copies. Apply reserves the ordered column
label scan even for an empty matrix row or a matrix with no stored entries.

## S22 · Banded operators and tridiagonal solves

`linear.banded@1` stores clipped row diagonals including zero boundary slots.
The explicit `linear.dense_diagonal_certified@1` import reads a square
row-major signed i64 table. It verifies each off-diagonal entry is zero and
copies the main diagonal into `linear.banded@1` with zero bandwidths. The
checked dense scan costs `O(N²)` work for dimension `N`, with `O(N)` retained
coefficients. The resulting operator acts by independent diagonal products.
Import charges each stored slot for location, zero-padding validation and
numeric bookkeeping before importing its coefficient. Transpose swaps lower
and upper bandwidths and reserves initialization of all destination slots
and exact coefficient copies. Apply admits the full ordered input-axis
scan before comparing labels. Composition visits band pairs and clips the
resulting sum of bandwidths to the dimension. Tridiagonal solve
uses Thomas elimination with Q or enclosing interval coefficients. Each pivot
must be nonzero or exclude zero. For example, `[[0,1],[1,0]]` is invertible
but the first pivot is zero, so this solver declines it. For Q,
a conservative determinant-based coefficient bound and charged work can
require a larger budget even for small problems. No pivoting is claimed.

## Vector labels and arithmetic

Matrix routes use numeric vectors with coordinate IDs 0 through dimension-1.
An explicitly imported dense vector also supports sum and dot with a policy
that enables `allow_dense` and clears `compact_only`. Dot requires matching
ordered labels and arithmetic domains. Both operations scan the stored
entries once and check scalar width and scratch before execution. The
default policy preserves the compact routing requirement.
Low-rank and banded formats support Z, Q and interval. CSR additionally uses
GF(2). Integer/rational arithmetic is exact and interval arithmetic encloses
the result. No automatic factorization or approximate rank truncation occurs.
Bounds include retained data and temporary coefficient widths. Capacity checks
can reject mathematically valid jobs. `tests/specialists/matrix_test.c` exercises small
independent dense oracles, malformed storage, GF(2), interval enclosure,
pinned routing and zero-pivot refusal. These identities and tests do not by
themselves constitute a machine-checked proof of the C code.
