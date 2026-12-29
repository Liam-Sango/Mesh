# mesh/adapters/tensor.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_tensor_cp

```c
MeshApiStatus mesh_tensor_cp(MeshContext *, const MeshCpInput *, MeshValue **);
```

Import `MeshCpInput` as a separated CP function in its declared arithmetic domain.

## mesh_tensor_tt

```c
MeshApiStatus mesh_tensor_tt(MeshContext *, const MeshTtInput *, MeshValue **);
```

Import `MeshTtInput` as a tensor train, with one supplied bond rank at each core boundary.

## mesh_tensor_mpo

```c
MeshApiStatus mesh_tensor_mpo(MeshContext *, const MeshMpoInput *, MeshValue **);
```

Import `MeshMpoInput` as a matrix product operator with labelled row and column axes.

## mesh_tensor_contract

```c
MeshApiStatus mesh_tensor_contract(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `function.contract` on compatible structured functions. Arithmetic and domain are checked by the selected route.

## mesh_tensor_sum

```c
MeshApiStatus mesh_tensor_sum(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `function.sum` across all axes in the function’s supported semiring.

## mesh_tensor_slice

```c
MeshApiStatus mesh_tensor_slice(MeshContext *, const MeshValue *, const uint64_t *axes,
                                const uint64_t *indices, size_t count, const MeshPolicy *, MeshValue **);
```

Fix the supplied CP or TT axis IDs at the corresponding zero-based coordinates using `mesh_vector_condition`. The remaining axes retain their order.
