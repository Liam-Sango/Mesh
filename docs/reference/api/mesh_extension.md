# mesh/mesh_extension.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Format and operation registrations are local to a context. Metadata views, probe writers, and kernel scopes are callback-local borrows. Use the registration functions for the context’s work model. A failed output write leaves the caller’s destination unchanged.

[Registration and callbacks](../../guides/extensions.md) · [Tolerance checks](../../guides/precision.md)

## mesh_register_format_v2

```c
MeshApiStatus mesh_register_format_v2(MeshContext *ctx, const MeshFormatRegistration *registration,
                                                  const MeshCallbackContractV2 *contract);
```

Register v2 import, execution and validation callbacks. The registration supplies the callback signatures and metadata. Set its v1 probe_work_upper to zero. Mesh copies the separate contract and borrows the usual user data.

Requires a v2 context. Set the contract’s `version` to 2, choose its probe pricing, and supply a positive `probe_limit`. A wrong context model, missing or invalid contract, or nonzero `probe_work_upper` returns `MESH_INVALID`. Successful registration invalidates existing plans.

## mesh_register_operation_v2

```c
MeshApiStatus mesh_register_operation_v2(MeshContext *ctx, const MeshOperationRegistration *registration,
                                                     const MeshCallbackContractV2 *contract);
```

Register a v2 primitive or conversion. Requires a v2 context and a separate pricing declaration. Set the registration's probe_work_upper to zero. Successful registration invalidates existing plans.

Set the contract’s `version` to 2, choose its probe pricing, and supply a positive `probe_limit`. A wrong context model, missing or invalid contract, or nonzero `probe_work_upper` returns `MESH_INVALID`. Unregistered extension formats return `MESH_UNSUPPORTED`.

## mesh_meta_charge_v2

```c
MeshApiStatus mesh_meta_charge_v2(MeshMetaWriter *writer, size_t units);
```

Charge a metered v2 probe before work. Failure is sticky and prevents publication even if the callback subsequently reports a match.

Call only from a metered v2 probe. A null or unmetered writer returns `MESH_INVALID`. A debit beyond the declared probe limit returns `MESH_INTERNAL`. If the probe is outside an admitted scope and the context lacks work for a debit within that limit, the debit returns `MESH_BUDGET`.

## mesh_register_format

```c
MeshApiStatus mesh_register_format(MeshContext *ctx, const MeshFormatRegistration *registration);
```

Register a format on one context. Identifiers are copied. Borrowed user data and documentation remain live until context destruction. Missing callbacks, conflicting IDs, or a wrong API version return `MESH_INVALID`. Registry capacity can return `MESH_BUDGET`. Success invalidates existing plans in this context.

On a v2 context this entry point returns `MESH_UNSUPPORTED`. Use `mesh_register_format_v2` with an explicit callback contract.

## mesh_register_operation

```c
MeshApiStatus mesh_register_operation(MeshContext *ctx, const MeshOperationRegistration *registration);
```

Register a context-local primitive or conversion. The route IDs are copied and the context borrows user data, signature, and documentation. Unregistered extension formats return `MESH_UNSUPPORTED`. Duplicate or conflicting IDs and invalid registrations return `MESH_INVALID`. Success invalidates existing plans in the context. Automatic fusion patterns are built in. Request custom fused operations explicitly.

On a v2 context this entry point returns `MESH_UNSUPPORTED`. Use `mesh_register_operation_v2` with an explicit callback contract.

## mesh_meta_describe

```c
MeshApiStatus mesh_meta_describe(const MeshMeta *meta, MeshValueInfo *out);
```

Copy metadata from a callback’s borrowed input view. Metadata strings are borrowed. A null view or destination returns `MESH_INVALID`.

## mesh_meta_axis_group

```c
MeshApiStatus mesh_meta_axis_group(const MeshMeta *meta, const char *axis_space, size_t index,
                                   MeshAxisGroup *out);
```

Copy the extension input’s optional group at index zero in the `domain` axis space. An absent group, other index, or unsupported space returns `MESH_INVALID`.

## mesh_meta_get_u64

```c
MeshApiStatus mesh_meta_get_u64(const MeshMeta *meta, const char *key, uint64_t *out);
```

Read the metadata value stored under `tag0` through `tag3`. A different key or invalid argument returns `MESH_INVALID`.

## mesh_meta_set_info

```c
MeshApiStatus mesh_meta_set_info(MeshMetaWriter *writer, const MeshValueInfo *info);
```

Copy the supplied metadata into the probe’s writer, preserving the registered format ID and semantic kind. Set `bounds_known` and pair the interval domain with enclosed precision, IEEE64 with IEEE64 precision, and all other domains with exact precision. Inconsistent metadata returns `MESH_INVALID`. Mesh derives `stored_bytes` from the envelope.

## mesh_meta_add_axis_group

```c
MeshApiStatus mesh_meta_add_axis_group(MeshMetaWriter *writer, const char *axis_space, MeshAxisGroup group);
```

Copy one contiguous `domain` axis group into the writer. Zero count or arity, an overflowing ID range, or a second group returns `MESH_INVALID`. Before returning a match, set a known logical axis count equal to the group count.

## mesh_meta_set_u64

```c
MeshApiStatus mesh_meta_set_u64(MeshMetaWriter *writer, const char *key, uint64_t value);
```

Write one metadata tag in `tag0` through `tag3`. Unknown keys return `MESH_INVALID`, and values exceeding size_t return `MESH_RANGE`.

## mesh_scope_charge

```c
MeshApiStatus mesh_scope_charge(MeshKernelScope *scope, size_t work_units);
```

Charge work inside the callback’s admitted allowance. An overrun records `MESH_BUDGET` under v1 or a broken proof (`MESH_INTERNAL`) under v2. Later charges return the first failure.

## mesh_scope_alloc

```c
MeshApiStatus mesh_scope_alloc(MeshKernelScope *scope, size_t bytes, void **out);
```

Allocate positive-sized scratch tied to the callback scope. The scratch charge includes bookkeeping. V1 charges one unit per allocated byte including overhead. V2 charges one allocation attempt and two visits for linking and reclamation. A scratch limit refusal returns `MESH_BUDGET`. Work overruns follow mesh_scope_charge. Allocation failure returns `MESH_NOMEM`. A null output or zero size records `MESH_INVALID` on a live scope. Failed requests leave the output unchanged. The first recorded scope failure prevents publication, even if a callback ignores it. Use `mesh_scope_free` to release scratch before validation.

## mesh_scope_free

```c
void mesh_scope_free(MeshKernelScope *scope, void *ptr);
```

Release scratch allocated on this scope. Null arguments are accepted. An unrecognized pointer records `MESH_INVALID`. An exhausted scan follows mesh_scope_charge. The search costs one work unit per allocation visited, starting with the newest.
