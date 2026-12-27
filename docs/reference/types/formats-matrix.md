# mesh/formats/matrix.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshLowRankInput

linear.low_rank@1: M = U V^T. Factors are row-major, with rank
varying fastest. Row and column coordinates use IDs 0,1,... .

```c
typedef struct {
    MeshDomain domain;
    size_t rows, columns, rank;
    const MeshNumberInput *u, *v;
    size_t u_count, v_count;
} MeshLowRankInput;
```

## MeshCsrInput

linear.csr@1: row pointers have rows+1 entries and columns in each
row are strictly increasing. Explicit zeros are rejected.

```c
typedef struct {
    MeshDomain domain;
    size_t rows, columns, nnz;
    const size_t *row_offsets, *column_indices;
    size_t row_offset_count, column_index_count;
    const MeshNumberInput *values;
    size_t value_count;
} MeshCsrInput;
```

## MeshCscInput

linear.csc@1 imports a canonical column-compressed matrix into CSR.
Column offsets have columns+1 entries and rows are strictly increasing.

```c
typedef struct {
    MeshDomain domain;
    size_t rows, columns, nnz;
    const size_t *column_offsets, *row_indices;
    size_t column_offset_count, row_index_count;
    const MeshNumberInput *values;
    size_t value_count;
} MeshCscInput;
```

## MeshBandedInput

linear.banded@1: row-major [row][diagonal], diagonal index d
corresponds to column row+d-lower. Out-of-range slots must be zero.

```c
typedef struct {
    MeshDomain domain;
    size_t dimension, lower, upper;
    const MeshNumberInput *values;
    size_t value_count;
} MeshBandedInput;
```

## MeshCertifiedDiagonalI64Input

linear.dense_diagonal_certified@1 scans a square row-major table of
dimension * dimension signed entries. All off-diagonal entries must be zero.
The returned linear.banded@1 copies the diagonal, with both bandwidths zero.

```c
typedef struct {
    size_t dimension;
    const int64_t *values;
    size_t value_count;
} MeshCertifiedDiagonalI64Input;
```
