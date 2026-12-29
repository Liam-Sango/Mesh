# mesh/mesh.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

A successful handle producer transfers ownership to the caller. Failed output writes leave the caller’s destination unchanged. Invalid required arguments or context mismatches return `MESH_INVALID` unless a stronger documented status applies. Resource admissions can return `MESH_BUDGET` or `MESH_NOMEM`. A context is used serially.

[Configuration](../types/configuration.md) · [Ownership](../../guides/memory-management.md) · [Plans](../../guides/graphs-and-plans.md) · [Result access](../../guides/extracting-results.md)

## mesh_config_default

```c
MeshConfig mesh_config_default(void);
```

Return the current API version and finite default budgets by value. A context created with this configuration uses the library allocator unless supplied with all three custom callbacks.

## mesh_policy_default

```c
MeshPolicy mesh_policy_default(void);
```

Return a policy requesting exact results and compact routes. Dense fallback, explicit tolerances, and the requested result format are opt-in.

## mesh_context_create

```c
MeshApiStatus mesh_context_create(const MeshConfig *config, MeshContext **out);
```

Create one owned context. A null config uses defaults. Supply either all three allocator callbacks or none. Keep the allocator user data valid until destruction. An incompatible API version or incomplete allocator returns `MESH_INVALID`. Initial storage can return `MESH_BUDGET` or `MESH_NOMEM`.

Selects `mesh.work.v1`. Release this context only after releasing its values, graphs, plans, and blobs.

## mesh_context_create_v2

```c
MeshApiStatus mesh_context_create_v2(const MeshContextConfigV2 *config,
                                               MeshContext **out);
```

Create a context with the explicitly selected development accounting model and policy. Unknown versions, models and policies return MESH_INVALID. The output is unchanged on failure. Only routes enrolled in the development model are eligible. Enrollment does not imply independent verification of every bound.

Use `MESH_CONTEXT_CONFIG_V2_VERSION`, `MESH_WORK_MODEL_V2`, and an explicit `work_limit` in units of the selected tariff. The limit replaces `config.budget.work_units`. Successful creation uses some work. Creation can return `MESH_INVALID`, `MESH_BUDGET`, or `MESH_NOMEM`. See [work accounting](../../guides/work-accounting.md).

## mesh_context_destroy

```c
MeshApiStatus mesh_context_destroy(MeshContext *ctx);
```

Release the context and its registry. A null context or live value, graph, plan, or blob returns `MESH_INVALID`. Release owned handles before retrying.

## mesh_context_usage

```c
MeshAccounting mesh_context_usage(const MeshContext *ctx);
```

Return cumulative charged work, current and peak tracked bytes, emitted bytes, and the borrowed work model name. A null context yields zero counters.

## mesh_context_diagnostic

```c
MeshDiagnostic mesh_context_diagnostic(const MeshContext *ctx);
```

Copy the current diagnostic by value. Strings are borrowed until the next call that replaces the diagnostic. A null context yields a diagnostic with `MESH_INVALID`.

## mesh_context_work_diagnostic_v2

```c
MeshWorkDiagnosticV2 mesh_context_work_diagnostic_v2(const MeshContext *ctx);
```

Read the work ledger and refusal information. A null or v1 context returns MESH_INVALID.

Read this allocation-free snapshot immediately after the call of interest. It reports the diagnostic status in `code` and the schema version in `version`. `requested` and `remaining` are measured in units of `resource`. Consult [diagnostic fields](../types/configuration.md#meshworkdiagnosticv2).

## mesh_value_import

```c
MeshApiStatus mesh_value_import(MeshContext *ctx, const char *format_id,
    const void *typed_input, size_t typed_size, MeshValue **out);
```

Borrow a typed descriptor and its arrays for the call. Pass the byte size of the descriptor for the selected format. Mesh copies imported data or retains documented nested value handles. Success returns one owned value. An unrecognized format or unsupported domain returns `MESH_UNSUPPORTED`. Invalid descriptors can return `MESH_INVALID`, and checked extents can return `MESH_RANGE` or `MESH_BUDGET`.

## mesh_value_retain

```c
MeshApiStatus mesh_value_retain(MeshValue *v);
```

Acquire one more owned reference to the same immutable value. A null value returns `MESH_INVALID`, and reference count overflow returns `MESH_RANGE`.

## mesh_value_release

```c
void mesh_value_release(MeshValue *v);
```

Release one owned reference and free the value on its final release. A null value is accepted.

## mesh_value_describe

```c
MeshApiStatus mesh_value_describe(const MeshValue *v, MeshValueInfo *out);
```

Copy metadata from a borrowed value. Its format and semantic strings remain borrowed. A null value or destination returns `MESH_INVALID`.

## mesh_value_axis_group

```c
MeshApiStatus mesh_value_axis_group(const MeshValue *v, const char *axis_space,
    size_t group_index, MeshAxisGroup *out);
```

Copy the indexed axis group from the chosen `domain`, `input`, or `output` space. Supported spaces and groups depend on format. Unknown or unrepresentable axis layouts can return `MESH_UNSUPPORTED` or `MESH_RANGE`.

## mesh_value_get_i64

```c
MeshApiStatus mesh_value_get_i64(MeshContext *ctx, const MeshValue *v, int64_t *out);
```

Write one context-local exact integral result and charge `sizeof(int64_t)` emitted bytes. A fraction, infinity, or value outside int64_t can return `MESH_RANGE`. Unsupported scalar domains return `MESH_UNSUPPORTED`, and materialization or emission can return `MESH_BUDGET`.

## mesh_value_get_interval

```c
MeshApiStatus mesh_value_get_interval(MeshContext *ctx, const MeshValue *v, MeshInterval *out);
```

Copy the two endpoints of a context-local interval and charge their emitted bytes. Other value kinds return `MESH_UNSUPPORTED`. Use an explicit conversion to enclose an exact value.

## mesh_tuple_size

```c
MeshApiStatus mesh_tuple_size(const MeshValue *tuple, size_t *out);
```

Write the tuple element count. The handle remains borrowed. A null argument or a non-tuple returns `MESH_INVALID`.

## mesh_tuple_get

```c
MeshApiStatus mesh_tuple_get(MeshContext *ctx, const MeshValue *tuple, size_t index, MeshValue **out);
```

Acquire one owned reference to a zero-based tuple element. The caller releases that reference even if the tuple remains live. A wrong context, wrong value kind, or out-of-range index returns `MESH_INVALID`.

## mesh_value_export

```c
MeshApiStatus mesh_value_export(MeshContext *ctx, const MeshValue *v,
    const char *target, const MeshAttr *attrs, size_t attr_count, MeshBlob *out);
```

Return an owned blob. Targets depend on the format and include `text/canonical`, `array/row-major-i64`, and `array/row-major-f64`. For CP blocks supply U64 `offset` and `length`. Binary64 export requires the string attribute `rounding="nearest-even"`. Entries must fit in finite binary64 and intervals must be points. Export extension payloads with `application/octet-stream` and no attributes. All targets consume output budget. Release the blob with `mesh_blob_release`.

Provide an empty `MeshBlob` such as `{0}`. A successful export charges `blob.size` bytes. A trailing zero on a text export occupies storage outside that count.

## mesh_blob_release

```c
void mesh_blob_release(MeshContext *ctx, MeshBlob *blob);
```

Release the blob with its creating context and clear the caller’s blob structure. A null context or blob, an empty blob, or a different context leaves it untouched.

## mesh_call

```c
MeshApiStatus mesh_call(MeshContext *ctx, const MeshRequest *req,
    const MeshValue *const *inputs, size_t input_count, const MeshPolicy *policy,
    MeshValue **out);
```

Route one request using the supplied policy or defaults. Supply up to three borrowed inputs from the same context. Success publishes an owned value. Ineligible routes can return `MESH_NO_ROUTE`, and resource or guarantee failures retain their status. Direct calls build a temporary graph and use the same planner as mesh_plan_compile(). Release the result with mesh_value_release(). A null policy selects the defaults. Failure leaves the output slot unchanged. Work spent planning or executing can still be charged.

## mesh_call_specialist

```c
MeshApiStatus mesh_call_specialist(MeshContext *ctx, const char *specialist_or_impl_id,
    const MeshRequest *req, const MeshValue *const *inputs, size_t input_count,
    const MeshPolicy *policy, MeshValue **out);
```

Call one request with a nonempty specialist or implementation ID. Supply input handles in the selected registration’s format order. A pin uses direct matches and skips automatic input conversions and automatic candidate and state limits. A null policy selects the defaults. Failure leaves the output slot unchanged. Input guards, precision and bounds remain enforced. Success publishes one owned value, including a retained alias.

## mesh_graph_create

```c
MeshApiStatus mesh_graph_create(MeshContext *ctx, MeshGraph **out);
```

Create an owned empty graph tied to the context. Release it with `mesh_graph_release`. Allocation failure can return `MESH_NOMEM` or `MESH_BUDGET`.

## mesh_graph_input

```c
MeshApiStatus mesh_graph_input(MeshGraph *graph, size_t slot, MeshNodeId *out);
```

Append an input and write its node ID. Add slots consecutively starting at zero. A skipped or repeated slot returns `MESH_INVALID`.

## mesh_graph_add

```c
MeshApiStatus mesh_graph_add(MeshGraph *graph, const MeshRequest *req,
    const MeshNodeId *inputs, size_t input_count, MeshNodeId *out);
```

Append an operation with up to three earlier operand node IDs and write its node ID. The graph copies the request, including attribute strings and lists. Invalid node references or duplicate attribute keys return `MESH_INVALID`.

## mesh_graph_set_outputs

```c
MeshApiStatus mesh_graph_set_outputs(MeshGraph *graph, const MeshNodeId *outputs, size_t count);
```

Copy a nonempty list of valid node IDs in caller order and replace the previous outputs. Repeated IDs are legal. A failed replacement preserves the prior list.

## mesh_graph_release

```c
void mesh_graph_release(MeshGraph *graph);
```

Release the graph and its copied descriptors. Compiled plans can outlive the graph. A null graph is accepted.

## mesh_plan_compile

```c
MeshApiStatus mesh_plan_compile(MeshContext *ctx, const MeshGraph *graph,
    const MeshValue *const *inputs, size_t input_count, const MeshPolicy *policy,
    MeshPlan **out);
```

Compile a graph using representative borrowed values in input slot order and the supplied policy or defaults. The owned plan copies request and shape metadata, including the requested output format, and pins the registry generation. Inference and Schur matrix inputs are retained and must be supplied by identity on each run. The graph can be released after compilation. Planning can fail with route, guarantee, budget, or allocation errors.

Both v1 and guaranteed v2 check available work after planning. Incremental v2 can compile a plan that later runs out of work. Compilation holds no execution reservation across calls.

## mesh_plan_output_count

```c
size_t mesh_plan_output_count(const MeshPlan *plan);
```

Return the number of output positions in the plan. A null plan yields zero.

## mesh_plan_run

```c
MeshApiStatus mesh_plan_run(MeshContext *ctx, const MeshPlan *plan,
    const MeshValue *const *inputs, size_t input_count, MeshValue **outputs,
    size_t output_capacity);
```

Execute with borrowed inputs under the current context budgets. Publish one owned reference per output position only after success, including repeated outputs. Insufficient capacity returns `MESH_BUFFER_SMALL`. A changed registry generation or incompatible input can return `MESH_STALE_PLAN`. On failure the output slots and emitted byte counter are unchanged. Work already charged and the high-water memory mark persist. Release each successful output reference separately with mesh_value_release().

Provide a nonnull result array with at least `mesh_plan_output_count(plan)` slots. The existing contents of these slots are the caller’s responsibility. A null or foreign-context input handle found during signature validation returns `MESH_STALE_PLAN`. A failed incremental run releases its unused reservation capacity and keeps the work already spent.

## mesh_plan_explain

```c
MeshApiStatus mesh_plan_explain(MeshContext *ctx, const MeshPlan *plan, MeshBlob *out);
```

Return an owned text blob with route, fusion, conversion, and resource details. A wrong context returns `MESH_INVALID`. Release the blob with `mesh_blob_release`.

Use an empty `MeshBlob`. An explanation can consume work, live storage, and output allowance. Capture it before a deliberate work-exhaustion test or in a fresh representative context.

## mesh_plan_release

```c
void mesh_plan_release(MeshPlan *plan);
```

Release the plan and its copied data. A null plan is accepted.

## mesh_sampler_draw

```c
MeshApiStatus mesh_sampler_draw(MeshContext *ctx, const MeshValue *sampler,
    MeshRandomBit read_bit, void *user, size_t bit_limit, MeshValue **out);
```

Draw from a prepared circuit.sampler@1 using up to bit_limit callback reads. The limit contributes to work admission before any reads. The returned U64 vector contains the number of bits consumed, an upper bound on the expected number of bits for an unlimited stream, then one coordinate per axis. Rejection may need arbitrarily many reads. Exhaustion returns MESH_BUFFER_SMALL without an assignment. Failed draws leave the output slot untouched. Already consumed bits stay consumed. Record reads. On exhaustion replay the entire prefix from bit zero and append independent fair bits. Discarding exhausted draws can bias the distribution.

On success release the returned vector with `mesh_value_release`. The bit callback must write 0 or 1 on `MESH_OK`. Other callback statuses stop the draw and propagate. Before the first read, v1 prepays the draw bound and both v2 policies reserve it. The `circuit.sample` operation can also return `MESH_BUFFER_SMALL` when its finite `bits` list runs out.

## mesh_registry_specialist_count

```c
size_t mesh_registry_specialist_count(const MeshContext *ctx);
```

Count registered specialist IDs in the context. An extension implementation under an existing ID leaves the count unchanged. A null context yields zero.

## mesh_registry_specialist_id

```c
const char *mesh_registry_specialist_id(const MeshContext *ctx, size_t index);
```

Return a borrowed stable identifier by index. A null context or out-of-range index returns null. Keep the context live while using extension identifiers.

## mesh_registry_describe

```c
MeshApiStatus mesh_registry_describe(MeshContext *ctx, const char *id, MeshBlob *out);
```

Return an owned text blob of the matching routes, formats, guarantees, availability, and contracts. Accept either a specialist or implementation ID. Unknown IDs return `MESH_UNSUPPORTED`. Release the blob on the creating context.

Use an empty `MeshBlob`. The description can consume work, live storage, and output allowance. Listing routes does not invoke extension callbacks.

## mesh_status_string

```c
const char *mesh_status_string(MeshApiStatus status);
```

Return a static status description. Values outside the known enumeration return an unknown-status string. The caller has no release obligation.

## mesh_version

```c
const char *mesh_version(void);
```

Return the linked library’s version as a static string. The caller has no release obligation.
