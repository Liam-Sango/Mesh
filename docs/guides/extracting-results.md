# Read a result without expanding it

Inspect the stored format and domain with `mesh_value_describe`. Use a matching scalar accessor when possible. Acquire a tuple child with `mesh_tuple_get`, check its status, then release the child independently. For an exact value too wide for an integer accessor, consider a supported `text/canonical` export.

For portable reads of native numeric arrays, check the exported byte count
and use `memcpy` to copy each element into an object of the matching type.

## Read an operation table

Read domains left to right in request order. Names omit the `MESH_DOMAIN_`
prefix. For example, `Z, Q` means an integer first operand and a rational
second operand. The guarantee belongs to the returned value. A tuple's
domain describes its container. Inspect each child separately.

The **Evidence** column identifies successful observations in two corpora.

| Label | What was observed |
| --- | --- |
| Test | An [independent test replay](../development/testing.md#verify-the-result-tables) exercised this combination. |
| Benchmark | A [prepared-call fixture](../performance/benchmarking.md) exercised this combination under all three accounting policies. |
| Both | Each corpus observed the combination. The sizes, values and attributes may differ. |

A label describes the recorded samples. It says nothing about whether a
different input is supported, how fast a call is, or whether it fits a
particular budget. The shorter specialist tables merge rows with the same
format and guarantee. Open the individual operation for the operand domains.
Two examples illustrate why the distinction matters.

- [S30 advance](../reference/operations/sequence.advance.md) returns a numeric
  vector for GF(2) but a U64 vector for modular input. Use the U64 array
  exporter for the latter.
- [S31 word evaluation](../reference/operations/automata.evaluate_word.md)
  can start from BOOL and return a natural count for a deterministic machine
  or a Boolean for the Boolean weighted encoding.

Read `format_id`, `domain` and `guarantee` together before choosing the next
operation. The [compatibility matrix](../reference/formats/index.md) lists
possible direct connections, including observed output variants.

## Match the accessor to the result

| Result | Read it with | What to watch |
| --- | --- | --- |
| Small exact integer | `mesh_value_get_i64(ctx, value, &number)` | A large term can exceed the supported narrowing range even before cancellation. |
| Scalar enclosure | `mesh_value_get_interval(ctx, value, &bounds)` | This requires an interval value. To enclose a supported exact scalar, request [convert.interval](../reference/operations/convert.interval.md) under an enclosed policy. |
| Tuple | `mesh_tuple_size`, then `mesh_tuple_get` | Use a zero-based index. Release the acquired child even if its accessor fails. |
| Numeric vector | [vector.entry](../reference/operations/vector.entry.md) with a U64 `index` | The position is zero-based. The result is a new reference to release. |
| Separated function | [function.evaluate](../reference/operations/function.evaluate.md) with `indices` | Supply coordinates in axis order. For a rectangular region, use [field.materialize_tile](../reference/operations/field.materialize_tile.md). |

Scalar accessors charge emitted bytes on success. Reading the same scalar
twice consumes the output allowance twice.

## Export a buffer

Initialize `MeshBlob blob = {0}`. After a successful export, read exactly `blob.size` bytes, then call `mesh_blob_release(ctx, &blob)`. Canonical text, plan explanations and registry descriptions have a trailing zero outside that length. Binary arrays and extension payloads carry no such guarantee. Use the byte length for generic consumers and comparisons. An export consumes output budget even after its storage is released.

For native binary64 output, pass `array/row-major-f64` to `mesh_value_export` with the string attribute `rounding` set to `nearest-even`. Numeric vectors export in stored position order. CP exports also require `offset` and `length` as `u64` attributes and use row-major indexing. A nonempty CP slice must fit through its last included index, `offset + (length - 1)`. For both integer and floating exports, a one-element slice may start at `UINT64_MAX` when the shape contains that coordinate. Each exact value is rounded once. The export requires finite binary64 and the supported round-to-nearest environment. Non-point intervals return `MESH_GUARANTEE`, and values whose rounded result would overflow return `MESH_RANGE`.

## Symbolic counts

`constraints.count` can return `count.dyadic_sparse@1`, a sum of signed terms `coefficient * 2^exponent`. Export with `text/canonical` to display the expression or use `count.add`, `count.subtract`, and `count.compare` to keep working with compact values. The 128-bit search example verifies the compact text `1*2^127`. [Search example](../../examples/workflows/constraint_search.c) · [Count arithmetic and bounds](../mathematics/arithmetic.md)

For explicit integer arithmetic, call `count.materialize` with the count as its only operand and no attributes. Start with `mesh_policy_default()`, set `compact_only = false` and `allow_dense = true`, and release the returned `scalar.bigint@1` after use. For a native `int64_t`, `mesh_value_get_i64` can narrow a count or integer when it fits.

In the benchmark, `2^1000000000000` stays compact as one term. Its explicit magnitude needs 1,000,000,000,001 bits. With the default coefficient cap and a 100-byte output allowance, the materialization call returns `MESH_BUDGET` and emits zero bytes. See the symbolic count case in `benchmarks/references/factors.inc` and search for `symbolic value=` in `benchmarks/results-linux-x86_64.txt`.

[Export API](../reference/api/mesh.md#mesh_value_export) · [Ownership](memory-management.md)
