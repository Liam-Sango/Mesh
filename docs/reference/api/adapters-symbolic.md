# mesh/adapters/symbolic.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_symbolic_polynomial

```c
MeshApiStatus mesh_symbolic_polynomial(MeshContext *, const MeshUnivariateInput *, MeshValue **);
```

Import `MeshUnivariateInput` as `polynomial.univariate@1`.

## mesh_symbolic_derivative

```c
MeshApiStatus mesh_symbolic_derivative(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request the univariate `calculus.partial` operation without an axis attribute.

## mesh_symbolic_evaluate

```c
MeshApiStatus mesh_symbolic_evaluate(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `polynomial.evaluate` with polynomial first and point second. Use the scalar domain admitted by the polynomial route.

## mesh_symbolic_boolean_polynomial

```c
MeshApiStatus mesh_symbolic_boolean_polynomial(MeshContext *ctx, const MeshSymbolicInput *input,
                                               MeshValue **out);
```

Import a sparse Boolean-coordinate polynomial with canonical packed monomial supports.

## mesh_symbolic_walsh

```c
MeshApiStatus mesh_symbolic_walsh(MeshContext *ctx, const MeshSymbolicInput *input, MeshValue **out);
```

Import a sparse Walsh spectrum with canonical packed character supports.

## mesh_symbolic_evaluate_bits

```c
MeshApiStatus mesh_symbolic_evaluate_bits(MeshContext *ctx, const MeshValue *function,
                                          const uint64_t *indices, size_t count, const MeshPolicy *policy,
                                          MeshValue **out);
```

Evaluate a Boolean-coordinate polynomial or Walsh spectrum at a bit string in axis order.

## mesh_symbolic_to_walsh

```c
MeshApiStatus mesh_symbolic_to_walsh(MeshContext *ctx, const MeshValue *polynomial,
                                     const MeshPolicy *policy, MeshValue **out);
```

Convert a Z or Q Boolean-coordinate polynomial to an exact Q Walsh spectrum under the subset expansion caps.

## mesh_symbolic_partial

```c
MeshApiStatus mesh_symbolic_partial(MeshContext *ctx, const MeshValue *function, uint64_t axis,
                                    const MeshPolicy *policy, MeshValue **out);
```

Differentiate the canonical polynomial at the supplied axis ID. The selected route determines supported coefficient domains.

## mesh_symbolic_definite_integral

```c
MeshApiStatus mesh_symbolic_definite_integral(MeshContext *ctx, const MeshValue *polynomial,
                                              const MeshValue *lower, const MeshValue *upper,
                                              const MeshPolicy *policy, MeshValue **out);
```

Integrate a univariate polynomial between two scalar endpoints. Use Q endpoints for exact integration or compatible interval endpoints under an enclosed policy.
