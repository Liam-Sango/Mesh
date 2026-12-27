# Structured fields and geometry

## S44 · Transforms and repeated instances

`geometry.affine3@1` stores a 3×3 row-major matrix and a three-entry
translation. Column vectors use axis labels 0, 1, 2. The caller’s adapter is responsible for units.
`map.evaluate(A,x)` computes `A.matrix*x+A.bias`, and `map.compose(A,B)`
applies B first. `geometry.aabb_transform` uses the S43 row-wise box hull.
Q gives the exact coordinate hull, while interval calculations enclose it.
`geometry.affine3_instances@1` holds explicit groups of transforms and boxes.
Positive repeat counts share the same transform and box.
`geometry.instance_bounds` computes one hull per group and returns their
axis-aligned bounding box in linear work with respect to the group count.

## S42 · Breakpoints and derivatives

`field.piecewise_polynomial@1` uses global polynomial coordinates, strictly
increasing breakpoints, half-open cells and a closed final endpoint. Q and
interval domains are supported. Interval breakpoints and query bounds must
be singletons. Evaluation uses binary search, then evaluates one cell.
Integration locates its first cell by binary search and stops when it reaches
the upper endpoint. Equal endpoints within the domain give exactly zero.
`calculus.partial` differentiates each cell and can be applied to its result.
Evaluating the derivative of order `m` at an interior break requires equal
one-sided values for orders zero through `m`. An inconclusive comparison
returns a guarantee error. Each derived field retains one reference to the
original field. A join check can reconstruct the lower derivatives with
temporary polynomials from just the two neighboring original cells. For an
interval field at a zero breakpoint, the derivative of order `k` equals
`k!` times the coefficient of degree `k`. Matching singleton coefficients
through degree `m` certify the join before rounding the requested result.
The derivative probe reserves cell transforms and the source reference.
The evaluation probe reserves binary lookup and the worst-case join checks.
Integration admission reserves the worst case of an interval covering the
full domain.

## S49 · Labelled components

`field.cp_or_tt@1` holds one or more uniquely labelled components in a shared
context, with matching ordered axis IDs, arities, arithmetic domain (Z, Q
or interval), and CP
or TT format. Import retains the supplied components. Pass
`MeshStructuredFieldInput` to `field.cp_or_tt@1` or
`MeshStructuredVectorFieldInput` to `field.cp_or_tt@1/vector-input`. Both
produce the canonical `field.cp_or_tt@1` format. The explicit vector selector
works on both 32-bit and 64-bit ABIs. `convert.field` wraps a
CP or TT component under a `component` U64 label. `convert.function` selects
that label and returns a retained alias. The caller’s adapter is responsible for units. Direct field
operations accept a U64 `component` attribute to select the
label and delegate to the matching CP or TT kernel. Projection and slicing
return the selected compact CP/TT function. Samples and tiles return vectors.

## Projection, slicing and explicit output

For CP values, `field.project` sums each local factor selected by the
`axes` list of IDs and returns a CP result. For `[1,2] ⊗ [3,4]`, projecting
the second axis gives `[7,14]`. Slicing it at index 1 gives `[4,8]`. TT projection contracts the
selected axes and records the surviving bond ranks. An empty projection
retains the input. `field.slice` takes `axes`
and `indices` lists and returns a compact
conditioned CP or TT. `field.sample_points` accepts `points` in point-major
order and a U64 `count`. `field.materialize_tile` accepts `starts` and `sizes`
lists in axis order and returns a row-major numeric vector. The internal
`field.materialize_projected_tile` additionally takes `axes` and first sums
projected factors, then evaluates only requested output entries. Both explicit
sample and tile outputs are bounded by the output budget, checked before
computing. Emitted bytes are charged on successful publication. Resource
bounds include factor sizes, rank, arithmetic widths, and output size.
