# Evaluating a workload

Mesh is most useful when an application can request a result without
expanding a much larger mathematical object. Decide what the host actually
needs, such as a statistic, a tile, a witness or a reusable operator. Keep
that output and its numerical guarantee identical in every comparison.

## Set a resource envelope

Start from the defaults so that fields unrelated to your experiment retain
valid values. This example gives the context 64 MiB of live storage and a
1 MiB output allowance. Include the host's resident data in the live limit
by setting `resident_bytes` when it belongs in the comparison.

```c
MeshConfig config = mesh_config_default();
config.budget.live_bytes = 64u * 1024u * 1024u;
config.budget.output_bytes = 1024u * 1024u;
MeshContext *ctx = NULL;
MeshApiStatus status = mesh_context_create(&config, &ctx);
```

Check `status` before using `ctx`. The budget applies over the context's
lifetime. Releasing the last reference to a temporary value returns live storage. It does not
refund work already charged or bytes already emitted.

| Default limit | Value | What can drive it up |
| --- | ---: | --- |
| Work | 100,000,000 units | Import checks, route search, arithmetic, extraction |
| Live storage | 256 MiB | Inputs, retained results, intermediate values and scratch space |
| Output | 16 MiB | Scalar reads, exports and explanations |
| Terms | 1,000,000 | Products and polynomial expansion |
| Rank | 256 | Combining independent factors |
| Coefficient width | 1,048,576 bits | Exact integer and rational growth |

## Separate setup from repeated execution

Take a `mesh_context_usage(ctx)` snapshot after each phase. Compare
`charged_work` and `emitted_bytes` by subtraction. Record `live_bytes`
at the point where the host would retain the result. The value of
`peak_bytes` is a high-water mark over the whole context. To compare two
peak measurements fairly, give each variant its own fresh context.

| Phase | Include in the measurement |
| --- | --- |
| Prepare | Host parsing, factor construction or decomposition |
| Import | Descriptor validation and storage of the initial Mesh values |
| Plan | Graph creation and compilation with representative input metadata |
| Execute | One run, then several runs with compatible new values |
| Read | Extract the requested outputs, including any conversion or export |
| Release | Dispose of temporaries, then check that live storage returns to the expected level |

Measure wall time independently with a monotonic clock. Charged work uses
conservative bounds. It cannot be converted to seconds. Use process-level
memory measurements for host allocations, stack space and allocator overhead.
Collect route explanations separately if diagnostics would affect the budget.

## Validate the comparison

- For small cases, compute an independent reference directly. Compare exact
  values or check that each interval contains the reference and meets the
  required width.
- Increase the logical size while recording the number of stored terms, ranks
  and coefficient widths. Vary those separately to see where the method stops
  fitting the envelope.
- Compare a conventional structured implementation as well as a dense one
  when both exist. If a dense run cannot fit, label the size estimate as
  an estimate. Never report a timing for a run that could not execute.
- Record refusals and their status codes. A budget refusal and an unsupported
  representation require different application decisions.

The [field walkthrough](../tutorials/fields.md) provides a hand-checkable reference.

[Run comparison benchmarks](benchmarking.md) · [All limits](../reference/types/configuration.md)
