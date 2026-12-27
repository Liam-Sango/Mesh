# mesh/formats/separated.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshCpInput

Use function.cp@1 with unique axis IDs. Store coefficients by term, axis and
coordinate, with one scalar per term for zero axes. For signed integer factors,
use MeshCpI64Input with function.cp@1/i64-input.

```c
typedef struct {
    MeshDomain domain;
    const uint64_t *axis_ids, *arities;
    size_t axis_count, term_count;
    const MeshNumberInput *coefficients;
    size_t coefficient_count;
} MeshCpInput;
```

## MeshGroupedProductI64Input

Each group represents count consecutive axes with IDs beginning at id_base.
Factors have sum(arity) entries in group order.

```c
typedef struct {
    const MeshAxisGroup *groups;
    size_t group_count;
    const int64_t *coefficients;
    size_t coefficient_count;
} MeshGroupedProductI64Input;
```

## MeshGroupedProductInput

Domain-specific grouped product. Each group shares one factor across its axes.
Supply one coefficient per coordinate of that factor.

```c
typedef struct {
    MeshDomain domain;
    const MeshAxisGroup *groups;
    size_t group_count;
    const MeshNumberInput *coefficients;
    size_t coefficient_count;
} MeshGroupedProductInput;
```

## MeshCertifiedConstantI64Input

Certified dense-to-CP conversion scans all dense entries and succeeds only
when they are equal. Row-major, last axis fastest.

```c
typedef struct {
    const uint64_t *axis_ids, *arities;
    size_t axis_count;
    const int64_t *values;
    size_t value_count;
} MeshCertifiedConstantI64Input;
```

## MeshCertifiedProductI64Input

function.dense_product_certified@1 verifies every entry of the explicit
row-major table, last axis fastest, against the supplied rank-one CP.
A mismatch is invalid. An exact product outside int64_t is a range error.
The returned function.cp@1 copies the factors and axes.

```c
typedef struct {
    MeshCpI64Input factors;
    const int64_t *values;
    size_t value_count;
} MeshCertifiedProductI64Input;
```

## MeshTropicalI64Input

Tropical values use a separate infinity flag for each coefficient; their
finite values are signed integers. A NULL infinity array means all finite.
The layout is otherwise the same as MeshCpI64Input.

```c
typedef struct {
    MeshCpI64Input cp;
    const bool *infinity;
    size_t infinity_count;
} MeshTropicalI64Input;
```
