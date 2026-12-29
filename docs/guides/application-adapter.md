# Calling Mesh from application code

A useful first integration is a function that accepts types from the host
application and returns one ordinary C result. Keep conversion and ownership
inside that function. The host still decides when to call it, how to handle
refusals and where to store the result.

## A factored vector adapter

Read [the application](../../examples/integration/application.c), [its data type](../../examples/integration/vector_adapter.h)
and [the adapter](../../examples/integration/vector_adapter.c) together. This caller supplies
two products of one-dimensional vectors. Each product is one rank-one term.
The adapter also accepts sums by using the caller’s rank.
The adapter fills a `MeshCpI64Input` for each argument.

| Application field | Mesh field | Meaning |
| --- | --- | --- |
| `axis_ids` | `axis_ids` | Labels identifying coordinates, in storage order |
| `arities` | `arities` | Number of values along each axis |
| `axes` | `axis_count` | Number of labels and arities |
| `rank` | `term_count` | Number of product terms to add |
| `factors` | `coefficients` | For each term, concatenate the factors in axis order |
| `factor_count` | `coefficient_count` | Total scalar entries across all terms |

For axes of lengths 2 and 3, one term uses five coefficients. With factors
`[2, 4]` and `[1, 3, 5]`, the value at coordinates `(1, 2)` is `4 × 5 = 20`.
A second term appends another five coefficients and contributes its own
product at the same coordinates. When computing buffer lengths in C, check
each addition and multiplication for overflow before allocating.

The adapter calls `mesh_vector_factors` twice and passes both resulting
handles to `mesh_vector_dot`. The null policy requests an exact compact
calculation. The call to `mesh_value_get_i64` is a separate conversion.
An exact mathematical result can exceed the host's integer range. Decide
whether the host should report that error or accept another result format.

## Pick an interface

| Interface | Use it when | Working example |
| --- | --- | --- |
| Typed adapters | Your application already stores factors, groups or a supported matrix layout | [Vector dot product](../../examples/getting_started/vector_quickstart.c) |
| `mesh_value_import` and `mesh_call` | You need a specific format or attributes beyond the adapter | [Grouped moments](../../examples/getting_started/probability_request.c) |
| `mesh_graph_add` and `mesh_plan_compile` | Several operations share an intermediate or the same structure recurs | [Reusable sum](../../examples/execution/reusable_graph.c) |
| `mesh_call_specialist` | You are testing a particular registered implementation with matching inputs | [Specialist reference cases](../reference/operations/index.md) |

For grouped moments, import `MeshGroupedBernoulliInput` under
`legacy.fp_groups@1`. The operation `distribution.moments12` accepts the
model as its only argument. Set the policy precision to
`MESH_PRECISION_ENCLOSED`. The result is a tuple. Index 0 contains the
mean and index 1 the variance. Both tuple lookups acquire a reference.
Copy the two intervals into application storage before releasing the handles.

## Make failure paths safe

1. Initialize every handle to null and every export blob to `{0}`.
2. Check each status before reading the corresponding output. A rejected
   operation leaves the caller's output unchanged. Never treat an old value
   in that slot as the new result.
3. On failure, read `mesh_context_diagnostic` while the context is live.
   Copy any text the host must retain before the next mutating call.
4. Release every acquired handle, including each tuple element and repeated
   result position. Free export blobs with `mesh_blob_release`. Keep the
   originating context alive throughout cleanup.
5. Destroy the context when its work is finished. If destruction fails,
   check for outstanding handles. Use an independent context per worker.

For repeated use, import unchanged operands once. The convenience adapter
above deliberately releases its operands on every call. A longer-lived
object can instead retain them alongside a plan and context, then release
them together when the host retires that object.

[Integration options](../getting-started/integration.md) · [Workflows](../tutorials/fields.md) · [Status reference](../reference/errors.md)
