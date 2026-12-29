# Call an operation

Start with the [operation index](../reference/operations/index.md). Select a request whose ordered inputs match the formats you hold. The operation name, a specialist ID such as `S02`, and an implementation ID such as `S02.moments.v1` serve different purposes.

## Make a request

Continue the [import example](importing-data.md) with the same context and model. Include the releases even if the request fails.

```c
MeshValue *moments = NULL;
MeshPolicy policy = mesh_policy_default();
policy.precision = MESH_PRECISION_ENCLOSED;
const MeshRequest request = { .operation_id = "distribution.moments12" };
if (status == MESH_OK) {
    const MeshValue *args[] = { model };
    status = mesh_call(context, &request, args, 1, &policy, &moments);
}
/* Read the tuple here on success. */
mesh_value_release(moments);
mesh_value_release(model);
```

The [complete program](../../examples/getting_started/probability_request.c) also decodes the result and destroys the context. A successful call transfers a result reference. A failed handle-producing call leaves the destination untouched. Use a fresh output slot so an earlier live reference cannot be lost.

## Supply attributes

`MeshRequest` stores the operation ID, an array of `MeshAttr` and its count. Pass each key once, select the stated `MESH_ATTR_*` kind and fill its matching union member. For example, a U64 width uses `.kind = MESH_ATTR_U64` and `.as.u64 = bits`. A U64 list needs both a data pointer and length. An empty list of attributes can be represented by `NULL` and zero. Keep borrowed storage valid through the call.

To isolate the grouped-moments route, replace the `mesh_call` line in
the example with the following line inside the same block.

```c
status = mesh_call_specialist(context, "S02.moments.v1", &request,
                              args, 1, &policy, &moments);
```

Passing `"S02"` pins the family. Passing `"S02.moments.v1"` pins the
implementation. Both calls still check the numerical policy and budget.

## Choose how much to constrain routing

| Interface | Use when |
| --- | --- |
| Typed adapter | You want the host-facing C signature for a known task. |
| `mesh_call` | You want the planner to select among compatible implementations and conversions. |
| `mesh_call_specialist` | You are isolating a family or implementation. Pinning requires direct input formats. |
| Graph and plan | Several requests share data, or the same computation runs repeatedly. |

A registry entry lists a nominal output and guarantee. Check actual result metadata before selecting an accessor. See [composition](combining-specialists.md) and [troubleshooting](../troubleshooting.md).
