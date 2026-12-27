# mesh/formats/tensor.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshTtInput

function.tt@1: ranks has axis_count+1 entries,
boundary ranks are one, all ranks/arities positive. Coefficients are
concatenated by core, then previous rank, coordinate, next rank. A zero-axis
TT has ranks[0] = 1 and one coefficient representing its scalar value.
distribution.normalize(weight) and distribution.expectation(weight,
observable) require nonnegative weight core coefficients and positive total
mass. Z/N/Q inputs yield Q; interval weights and observables yield
enclosures. Integer/natural observables are promoted exactly when weights are
exact. distribution.expectation_unit_mass accepts certified Q weights or
interval weights returned by distribution.normalize.

```c
typedef struct {
  MeshDomain domain;
  const uint64_t *axis_ids, *arities, *ranks;
  size_t axis_count;
  const MeshNumberInput *coefficients;
  size_t coefficient_count;
} MeshTtInput;
```

## MeshTtI64Input

Signed integer tensor train with the same core order and boundary ranks as MeshTtInput.

```c
typedef struct {
  const uint64_t *axis_ids, *arities, *ranks;
  size_t axis_count;
  const int64_t *coefficients;
  size_t coefficient_count;
} MeshTtI64Input;
```

## MeshKroneckerInput

linear.kronecker_sum@1: finite sum of tensor products. Matrices are
concatenated term, axis, output coordinate, input coordinate.

```c
typedef struct {
  MeshDomain domain;
  const uint64_t *output_axis_ids, *input_axis_ids, *output_arities,
      *input_arities;
  size_t axis_count, term_count;
  const MeshNumberInput *coefficients;
  size_t coefficient_count;
} MeshKroneckerInput;
```

## MeshKroneckerI64Input

Signed integer matrices in MeshKroneckerInput order, with input coordinate varying fastest.

```c
typedef struct {
  const uint64_t *output_axis_ids, *input_axis_ids, *output_arities,
      *input_arities;
  size_t axis_count, term_count;
  const int64_t *coefficients;
  size_t coefficient_count;
} MeshKroneckerI64Input;
```

## MeshMpoInput

linear.mpo@1 cores: previous bond, output coordinate, input coordinate,
next bond; ranks has axis_count+1 positive entries with endpoints one.

```c
typedef struct {
  MeshDomain domain;
  const uint64_t *output_axis_ids, *input_axis_ids, *output_arities,
      *input_arities, *ranks;
  size_t axis_count;
  const MeshNumberInput *coefficients;
  size_t coefficient_count;
} MeshMpoInput;
```

## MeshMpoI64Input

Signed integer operator cores in MeshMpoInput order, with next bond varying fastest.

```c
typedef struct {
  const uint64_t *output_axis_ids, *input_axis_ids, *output_arities,
      *input_arities, *ranks;
  size_t axis_count;
  const int64_t *coefficients;
  size_t coefficient_count;
} MeshMpoI64Input;
```
