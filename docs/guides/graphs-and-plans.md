# Compile, inspect and reuse a plan

For one operation, `mesh_call` selects a compatible route. `mesh_call_specialist` pins a specialist or implementation ID. Pass the route's input formats in order and call any needed conversions explicitly when pinning. For a reusable computation create a graph, add input slots and operations, set outputs, compile with representative inputs, and run the plan on compatible inputs. Plan execution rechecks input compatibility and guards. Recompile when a plan is stale. [Route and bridge reference](../reference/conversions.md)

## Build the graph

1. Call `mesh_graph_create`, then `mesh_graph_input` once per input slot in
   order, starting at zero. Save each returned node ID. The slot number
   indexes the array passed to compile and run. The node ID identifies an
   operand inside the graph.
2. Call `mesh_graph_add` in dependency order. Supply earlier node IDs in
   the order specified by the [operation](../reference/operations/index.md).
   The graph copies the request and its attribute data.
3. Use `mesh_graph_set_outputs` to select the nodes the host will read.
   Their order determines the order of returned handles. Exposing an
   intermediate can prevent a fusion that would eliminate it.
4. Call `mesh_plan_compile` with the input handles and policy. The plan
   owns its copy of the graph. The original graph can be released.
5. Supply `mesh_plan_output_count(plan)` slots to `mesh_plan_run`.
   Insufficient space returns `MESH_BUFFER_SMALL`. Success gives one
   reference per slot, including duplicate output nodes. Release each
   reference separately. A failed run leaves all output slots untouched.

Graph construction stores dependencies and copied requests. The node array
doubles when full, so the total node copying work grows linearly with the
number of appends. During growth the old and new arrays both count against
the live-byte limit. A failed append leaves earlier IDs valid and the output
slot unchanged. Work already charged remains spent.

Compilation allocates route, conversion and bound information separately.
Under v1 the initial compilation charge includes a cubic term in the node
count. Under v2 the compiler charges for planning steps as it proceeds.
With either [work model](work-accounting.md), building a graph can leave
too little work for compilation.

## Reuse a graph when values change

```sh
make -j1 build/make/examples/execution/reusable_graph
./build/make/examples/execution/reusable_graph
```

The [example](../../examples/execution/reusable_graph.c) adds one input slot and a
`function.sum` node. It compiles with factors `[2, 3]`, releases the graph,
then runs the plan on the original input and a new value `[3, 3]`.
The expected output is `sums = 5, 6`.

A plan records an input signature. Matching the number of entries alone is
insufficient. Formats, domains, axis labels, shapes and coefficient bounds can
affect compatibility. Keep values in the same context. If a changed input or
registration returns `MESH_STALE_PLAN`, compile again with representative
values. Retain the graph if recompilation is likely.

For `inference.input@1`, `inference.tree@1`, `inference.messages@1` and `linear.schur@1`,
keep the original input handle for each run. The plan retains a reference
to that exact value. A fresh import with identical dimensions or even
identical data is a different handle and requires recompilation.

## Inspect a plan

After compilation, the following fragment writes the explanation to a
stream. It assumes `<stdio.h>`, a live context and a compiled plan.

```c
MeshBlob blob = {0};
MeshApiStatus status = mesh_plan_explain(ctx, plan, &blob);
if (status == MESH_OK) {
    fwrite(blob.data, 1, blob.size, stdout);
    mesh_blob_release(ctx, &blob);
}
```

The first line reports the work model, work and peak upper estimates, candidates considered, conversion and fusion choices, and fallback. Operation lines identify the selected specialist, implementation, output, guarantee and bounds. Conversion lines identify selected steps.

The planner examines combinations of operand conversions within `max_conversion_depth` and the shared `max_plan_candidates` probe cap. For graphs with multiple operations, it retains up to `max_plan_states` distinct states at each node and can choose fused and unfused branches in the same plan. If compilation fails, immediately inspect `mesh_context_diagnostic(ctx)` for the node and reason, such as a search limit, precision or a guard.

### Diagnose a search refusal

A limit on exploration can leave a usable route in hand. The planner can keep
that route even if it cannot compare every alternative. A successful plan
therefore need not be globally optimal. If the cap leaves no eligible route,
look for `MESH_NO_ROUTE` with `search_limit`. A completed search that rejects
the viable candidates on resource grounds can instead report `MESH_BUDGET`.

| Goal | Setting or call |
| --- | --- |
| Keep one state between operations | Set `max_plan_states = 1` and leave enough candidates for the whole graph. |
| Allow direct matches only | Set `max_conversion_depth = 0`. Explicit conversion requests remain possible. |
| Test a known implementation | Use `mesh_call_specialist` with direct operands. A pin bypasses candidate and state caps. |
| Diagnose immediate refusal | Either zero candidates or zero states blocks unpinned route selection, even for one operation. |

The candidate allowance is shared across nodes. A retry without fusion uses
the remaining allowance. Increasing the state limit alone cannot replenish it.

### Read a fusion decision

Selected fusions appear as `fusion=F01` through `fusion=F06` on operation lines. A `fusion_candidate` line identifies a surviving producer and consumer that match a fusion pattern and gives the reason the plan kept them separate. The reason can identify policy or IEEE ordering, an observed or shared intermediate, an input guard, an unfused retry or an alternative the planner did not select. The explanation charges work for these diagnostic checks.

### Reading a projected-tile plan

The field benchmark compiles `field.project` followed by `field.materialize_tile`. These excerpts retain the identifying fields from the four-axis, rank-two, seed-one cases in `benchmarks/results-linux-x86_64.txt`.

```text
TT input, fusion enabled
node=2 operation=field.materialize_projected_tile ... implementation=S49.field.component.projected_tile.v1 ... fusion=F06

CP input, fusion enabled
node=1 operation=field.project ... implementation=S49.field.component.project.cp.v1 ...
node=2 operation=field.materialize_tile ... implementation=S49.field.tt.tile.v1 ...
node=2 fusion_candidate=F06 producer=1 reason=alternative_not_selected
node=2 operand=0 step=0 conversion=B05.cp_to_tt.v1
```

A selected F06 calculates the tile while reducing the projected axes. An alternative can leave the two operations separate. Treat the explanation as diagnostic text. Plan choices depend on input metadata, policy and available resources.

[Graph API](../reference/api/mesh.md#mesh_graph_create) · [Plan limits](../reference/types/configuration.md)

Runnable example — [Recompile when the input shape changes](../../examples/execution/recompile.c).
