# Register a custom format and operation

Read the [callback lifetime and concurrency rules](../security/trust-boundaries.md) before registering an extension.

Extensions are trusted C callbacks registered on a context. Include `<mesh/mesh_extension.h>`. The complete [extension test](../../tests/integration/extension_test.c) registers an exact scalar format and a bounded doubling operation, checks the result against `2 * input`, uses scratch storage, and tests plan invalidation and failure cleanup. Build and run it from the source tree.

```sh
make build/make/tests/integration/extension_test
build/make/tests/integration/extension_test
```

## Register in dependency order

1. Call `mesh_register_format` for each custom format. Set `api_version` to
   `MESH_API_VERSION`. Supply the native input size, a probe work bound,
   `import_probe`, `import_run` and a payload validator.
2. Call `mesh_register_operation` with the same API version, up to three
   registered input formats in operand order, the registered output
   format and a declared precision guarantee. Choose distinct specialist
   and implementation IDs.
3. Import a small known input and exercise the operation through `mesh_call`.
   For a byte-level check, export with `application/octet-stream`, read
   exactly `blob.size` bytes and call `mesh_blob_release`. This exposes the
   native layout, so the application must account for padding and byte order.

## What callbacks must supply

| Phase | Callback contract |
| --- | --- |
| Probe | Write the output information with `mesh_meta_set_info`. Return `MESH_PROBE_MATCH` with `bounded = true`, finite bounds and `extra_metadata_upper = 0`. Unknown and incompatible probes return no route. |
| Encode or run | Initialize exactly `payload_upper` bytes, including padding, and set `bytes_written` accordingly. Store self-contained data. Pointers into input or scratch memory would dangle. |
| Validate | Check the resulting payload before publication. Include validation in work and scratch estimates. |

Operation callbacks receive read-only input views. Use `mesh_scope_charge`
for charged work and `mesh_scope_alloc` for temporary memory. Include
allocation bookkeeping in both work and scratch estimates. Release scratch
early with `mesh_scope_free` or let the scope reclaim it after payload
validation. Execution and validation share the same scratch limit.

## Numerical policy

An operation registered with `MESH_PRECISION_ENCLOSED` cannot satisfy a
policy with `use_abs_tolerance` or `use_rel_tolerance` enabled. Mesh rejects
that route before invoking its probe, including inside a graph. The built-in
[width checks](precision.md#interval-tolerances) cannot interpret a custom
payload. Validate mathematical bounds as part of the extension contract.

## Registration lifetime

Choose a unique format ID. Built-in [import selectors](../reference/formats/imports.md) are reserved even when they produce a differently named stored value. For example, `linear.csc@1` imports into `linear.csr@1`. Both names are reserved.

Registration copies identifiers of 1 to 39 bytes. Use ASCII letters, digits, periods, underscores, hyphens and @ signs. Keep callback code callable until the context is destroyed. The context borrows callback `user`, signature and documentation pointers, so keep those objects valid until context destruction. A context supports up to 64 custom formats and 128 custom operations. Registration is local to that context, and a successful registration invalidates existing plans in that context. Recompile those plans before reuse.

The current extension metadata supports one optional contiguous domain axis group and `tag0` through `tag3` unsigned metadata values that fit `size_t`. Register a unary operation as `MESH_REG_CONVERSION` with an operation ID beginning with `convert.` to let the router insert it between compatible custom formats. Its probe must accept an empty attribute list for automatic insertion. Extension operations currently accept and return custom formats. The extension author is responsible for callback correctness, validation and the declared numerical guarantee.

[Registration API](../reference/api/mesh_extension.md) · [Callback types](../reference/types/mesh_extension.md)

## Experimental v2 callbacks

Use `mesh_register_format_v2` and `mesh_register_operation_v2` on a v2 context. Keep the registration's `probe_work_upper` at zero. Provide a `MeshCallbackContractV2` with version 2, a positive `probe_limit` and one of these pricing policies.

| Policy | Probe responsibility |
| --- | --- |
| `MESH_PROBE_FIXED_V2` | Provide a trusted price covering every callback path. Mesh charges the entire price before calling the probe, including a probe that declines the input. |
| `MESH_PROBE_METERED_V2` | Include one entry unit in the limit. Call `mesh_meta_charge_v2` on the writer before each additional event or unconditional batch. Propagate failures. |

The callback still returns a finite `MeshEnvelope`. Its work allowance covers both execution and validation, including one unit at each entry. Scratch allocation consumes one allocation attempt plus two visits for linking and eventual cleanup. An explicit free also pays for each inspected list entry. Include the scratch header in the byte ceiling. Outstanding scratch remains live during validation.

The first scope failure survives an ignored callback return. An overrun of a declared work allowance reports `MESH_INTERNAL`. A budget too small to start the callback can instead return `MESH_BUDGET`. Metering depends on the callback accurately declaring and charging its own work. Avoid external side effects until the operation has succeeded.

Runnable example — [Register and use a custom scalar operation](../../examples/integration/extension.c).
