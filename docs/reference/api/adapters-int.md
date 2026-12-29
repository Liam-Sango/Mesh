# mesh/adapters/int.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_int_constraints

```c
MeshApiStatus mesh_int_constraints(MeshContext *, const MeshConstraintsInput *, MeshValue **);
```

Import `MeshConstraintsInput` as `bool.constraints@1` with packed GF(2) rows and bias.

## mesh_int_count

```c
MeshApiStatus mesh_int_count(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `constraints.count` for the supplied constraints and receive an exact symbolic count.

## mesh_int_witness

```c
MeshApiStatus mesh_int_witness(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `constraints.witness`. The result gives an assignment in the variable axis order. An infeasible system can return `MESH_INVALID`.

## mesh_int_affine

```c
MeshApiStatus mesh_int_affine(MeshContext *ctx, const MeshIntegerAffine *input, MeshValue **out);
```

Import a checked signed 64-bit affine map.

## mesh_int_modular_affine

```c
MeshApiStatus mesh_int_modular_affine(MeshContext *ctx, const MeshModularAffineInput *input,
                                      MeshValue **out);
```

Import a checked affine pipeline at a fixed power-of-two modulus. Stages execute in their array order.

## mesh_int_compose

```c
MeshApiStatus mesh_int_compose(MeshContext *ctx, const MeshValue *outer, const MeshValue *inner,
                               const MeshPolicy *policy, MeshValue **out);
```

Compose the outer map after the inner map. Domains, ordered axes and modular widths must satisfy the selected route.

## mesh_int_compare_affine

```c
MeshApiStatus mesh_int_compare_affine(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                      uint64_t bits, const MeshPolicy *policy, MeshValue **out);
```

Compare legacy affine maps modulo 2^bits. The result contains exact agreement and disagreement counts and a witness when the maps differ.

## mesh_int_compare_modular

```c
MeshApiStatus mesh_int_compare_modular(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                       const MeshPolicy *policy, MeshValue **out);
```

Compare two width-bound modular affine maps of equal width. Returns symbolic counts and, on disagreement, a witness.

## mesh_int_dyadic_count

```c
MeshApiStatus mesh_int_dyadic_count(MeshContext *ctx, const MeshDyadicCountInput *input, MeshValue **out);
```

Import an exact sparse dyadic count with signed coefficients in increasing exponent order.

## mesh_int_compare_counts

```c
MeshApiStatus mesh_int_compare_counts(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                      const MeshPolicy *policy, MeshValue **out);
```

Compare symbolic counts exactly and return −1, zero or 1. The cost of certifying order is subject to the context budget.

## mesh_int_binary_affine

```c
MeshApiStatus mesh_int_binary_affine(MeshContext *ctx, const MeshAffineGF2Input *input, MeshValue **out);
```

Import a labelled packed GF(2) affine map.

## mesh_int_evaluate_bits

```c
MeshApiStatus mesh_int_evaluate_bits(MeshContext *ctx, const MeshValue *map, const uint64_t *input,
                                     size_t count, const MeshPolicy *policy, MeshValue **out);
```

Evaluate a Boolean map at one zero or one per input axis in order. The result contains bits in output-axis order.
