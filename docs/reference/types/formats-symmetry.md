# mesh/formats/symmetry.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshHistogramInput

histogram@1 represents a rational function of the occurrence counts of d
symbols in a word of length n. Require d > 0 and count = C(n+d-1,d-1).
Supply values in ascending lexicographic order of (h[0],...,h[d-1]).
For n=2,d=2 this is (0,2), (1,1), (2,0). histogram.sum sums over labelled
words. histogram.min and histogram.max return values. histogram.argmin
and histogram.argmax return sorted zero-based symbol vectors, preferring
the earliest histogram on ties. None of the operations take attributes.

```c
typedef struct {
    size_t n, d, count;
    const MeshNumberInput *values;
} MeshHistogramInput;
```

## MeshActionKind

Select the action on individual positions or on all words over a finite alphabet.

```c
typedef enum {
    MESH_ACTION_POINTS,
    MESH_ACTION_COLORINGS
} MeshActionKind;
```

## MeshActionInput

group.action@1 takes every element of a permutation group once, in any
order. permutations[g * degree + i] gives the zero-based image of i.
POINTS acts directly on the positions and requires colors = 0.
COLORINGS permutes the positions of words over colors > 0 symbols.
group.orbits returns a natural number and takes no attributes.

```c
typedef struct {
    MeshActionKind kind;
    size_t degree, order;
    const size_t *permutations;
    size_t colors;
} MeshActionInput;
```
