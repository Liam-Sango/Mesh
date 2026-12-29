# mesh/adapters/vector.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_vector_dense

```c
MeshApiStatus mesh_vector_dense(MeshContext *, const MeshNumericVectorInput *, MeshValue **);
```

Import copied values and optional axis labels from `MeshNumericVectorInput` as `vector.number@1`.

## mesh_vector_factors

```c
MeshApiStatus mesh_vector_factors(MeshContext *, const MeshCpI64Input *, MeshValue **);
```

Import `MeshCpI64Input` through `function.cp@1/i64-input` to produce a canonical `function.cp@1` value in Z.

## mesh_vector_dot

```c
MeshApiStatus mesh_vector_dot(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `function.contract` on the two inputs. Numeric vectors require matching ordered labels and compatible domains. Use `allow_dense = true` and `compact_only = false` for the explicit numeric route.

## mesh_vector_sum

```c
MeshApiStatus mesh_vector_sum(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `function.sum`. Use `allow_dense = true` and `compact_only = false` to sum an explicitly stored numeric vector.

## mesh_vector_apply

```c
MeshApiStatus mesh_vector_apply(MeshContext *, const MeshValue *operator_value, const MeshValue *vector,
                                const MeshPolicy *, MeshValue **);
```

Request `linear.apply` with operator first and vector second. Operators and vectors must satisfy the selected route’s shape and domain guards.

## mesh_vector_condition

```c
MeshApiStatus mesh_vector_condition(MeshContext *, const MeshValue *, const uint64_t *axes,
                                    const uint64_t *indices, size_t count, const MeshPolicy *, MeshValue **);
```

Request `function.condition` on a CP or TT function. Provide `count` axis IDs and the corresponding zero-based coordinates. The remaining axes retain their order.
