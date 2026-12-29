# Import typed data

Use an [adapter](../reference/api/index.md#standard-adapters) if its signature already matches the calculation. Otherwise choose a specialist and look up the typed import selector, public header and descriptor. A stored format may have multiple import selectors. Check the [selector and descriptor table](../reference/formats/imports.md) for alternative input layouts.

## Example with grouped observations

This excerpt from [probability_request.c](../../examples/getting_started/probability_request.c) assumes a live `MeshContext *context` and includes `<mesh/formats/legacy.h>`.

```c
const MeshGroupedBernoulli group = { .count = 3, .weight = 2, .probability = 0.25 };
const MeshGroupedBernoulliInput input = { .bias = 1, .groups = &group, .group_count = 1 };
MeshValue *model = NULL;
MeshApiStatus status = mesh_value_import(context, "legacy.fp_groups@1",
                                         &input, sizeof input, &model);
```

Pass `sizeof input` for the descriptor itself. The separate arrays do not contribute to this argument. Keep its arrays valid for the call. On success the host owns one handle and can reuse the descriptor storage. A wrapper can retain a referenced Mesh value. Keep every handle in the context that created it.

## Choose an unambiguous selector

For signed integer factors in `MeshCpI64Input`, the explicit selector
`function.cp@1/i64-input` produces a stored `function.cp@1` value.
For a vector of field components use `field.cp_or_tt@1/vector-input`.
The explicit selector removes ambiguity on platforms where scalar and
vector descriptors have the same byte size. Check the
[public field declarations](../reference/types/formats-structured_fields.md)
when moving between 32-bit and 64-bit targets.

## Group consecutive axes

For `function.grouped_product@1`, a nonempty group covers IDs from
`id_base` through `id_base + (count - 1)`, inclusive. Its last ID can be
`UINT64_MAX`. Adjacent ranges are allowed. Overlapping nonempty ranges
and IDs outside the unsigned 64-bit range are invalid. A zero-count group
occupies no IDs but still requires its local table of `arity` entries.

## Validate before planning

- Confirm domain, axis identity and order. A shape match alone is insufficient.
- Check array lengths in elements versus bytes, packed padding, offsets and index ordering against the [format declarations](../reference/types/index.md).
- For a successful import, inspect `mesh_value_describe`. A reported bound can be conservative. Use `logical_axis_count_known` before reading the count. The axis count differs from the number of grid entries.
- For axis groups, pass the relevant space to `mesh_value_axis_group`. Domain, input and output spaces have independent group indices.
- Never pass a private payload or a serialized pointer as a public typed input.

[Submit the request](calling-operations.md) · [Grouped moments tutorial](../tutorials/probability.md)
