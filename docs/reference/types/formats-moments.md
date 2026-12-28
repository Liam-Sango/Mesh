# mesh/formats/moments.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshPopulationInput

population@1 describes a uniform sample without replacement. Supply
dimensions > 0 category sizes with a representable total. population.factorial
and population.ordinary take a U64_LIST orders of length dimensions.
population.moments takes U64 order and returns moments.raw@1. Total order
may not exceed population size. Empty categories are permitted.

```c
typedef struct {
    size_t dimensions;
    uint64_t sample;
    const uint64_t *sizes;
} MeshPopulationInput;
```

## MeshMomentsInput

moments.raw@1 records E[product X_i^alpha_i] in Q, including E[1] = 1.
Supply count = binomial(dimensions+order, order) entries by increasing
total degree then descending lexicographic exponent (1,x,y,x²,xy,y²,...).
With independent=true supply dimensions rows of order+1 local raw moments,
starting each row with one. Independence is asserted only at initialization.
The caller supplies consistent moments. No realizability test is performed.
moments.get takes a U64_LIST orders of length dimensions.

```c
typedef struct {
    size_t dimensions, order, count;
    const MeshNumberInput *values;
    bool independent;
} MeshMomentsInput;
```

## MeshMomentTransferInput

moments.transfer@1 expands X -> matrix X + offset in the raw basis.
Supply a row-major dimensions-square matrix and a dimensions-entry offset.
moments.apply takes (moments.raw@1, moments.transfer@1) of matching shape.
Chain calls to apply multiple updates, including correlated coordinates.

```c
typedef struct {
    size_t dimensions, order;
    const MeshNumberInput *matrix, *offset;
} MeshMomentTransferInput;
```
