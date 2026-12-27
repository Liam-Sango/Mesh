# mesh/formats/discrete.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshUnaryInput

bool.unary_product@1. Table bit 0 is f(0), bit 1 is f(1).
Axes are ordered, unique IDs. All arrays are copied at import.
map.evaluate accepts a U64_LIST attribute named input;
map.preimage_count accepts target. Each list has n entries, all 0 or 1.
map.compose takes outer, then inner. map.image_count and
map.preimage_count return exact symbolic counts. convert.affine is B03.

```c
typedef struct {
    size_t n;
    const uint64_t *axis_ids;
    const uint8_t *tables;
} MeshUnaryInput;
```

## MeshAffineGF2Input

bool.affine@1. A is row-major, with ceil(cols/64) words per row;
bit j is input column j. Bias uses ceil(rows/64) words. Unused bits
in the last word of every row and in bias must be zero.

```c
typedef struct {
    size_t rows, cols;
    const uint64_t *input_ids, *output_ids;
    const uint64_t *matrix, *bias;
} MeshAffineGF2Input;
```

## MeshConstraintsInput

bool.constraints@1: Ax=b with the same packed layout as affine maps.
input_ids name variables; output_ids are distinct equation IDs. Projection
accepts a U64_LIST `retain` of variable IDs in desired output order. A
witness and map evaluations are returned as vectors of 0/1 U64 values.

```c
typedef MeshAffineGF2Input MeshConstraintsInput;
```

## MeshProductSetInput

set.product@1: each axis i has domain [0, arities[i]); values are
sorted and distinct in values[offsets[i]..offsets[i+1]). offsets has
n+1 entries and begins at zero. set.contains uses U64_LIST `point`.
set.map_coordinatewise uses U64_LIST `images`, one per stored value;
images remain in each axis domain and are deduplicated locally. For a
result with reserved unused capacity, pad images to the stored capacity;
entries beyond the final offset are ignored.

```c
typedef struct {
    size_t n;
    const uint64_t *axis_ids, *arities;
    const size_t *offsets;
    const uint64_t *values;
} MeshProductSetInput;
```

## MeshControlXorInput

bool.control_xor@1. control is k packed rows of n bits, masks are
(1<<k) packed rows; unused high bits zero, control has full row rank.
map.evaluate uses U64_LIST `input` (n bits). B02 is `convert.control_xor`
from a legacy nonlinear value with U64 `bits` >= 4 and IDs 0..bits-1.
map.count_constraints takes control map, input and output constraints.
map.compare returns agreement, disagreement and optional witness;
map.compare_composed takes outer, inner, reference. Composition requires equal
ordered IDs and identical control matrices, and takes outer then inner.

```c
typedef struct {
    size_t n, k;
    const uint64_t *axis_ids, *control, *masks;
} MeshControlXorInput;
```

## MeshRelationInput

relation.chain@1 imports one rectangular semiring matrix. Labels on the
inner dimension must match for composition. Supported domains are BOOL,
NAT, Q (nonnegative only), and MINPLUS. relation.power takes U64 `power`;
relation.endpoint takes U64 `row` and `col` indices; with no attributes
it returns the complete endpoint matrix as a retained immutable value.

```c
typedef struct {
    MeshDomain domain;
    size_t rows, cols;
    const uint64_t *row_ids, *col_ids;
    const MeshNumberInput *entries;
} MeshRelationInput;
```
