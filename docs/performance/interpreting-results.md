# Interpret benchmark results

A `mesh.benchmark.v1` report groups measurements under `specialists`. Read one case before comparing summary columns. The table ranges span different input sizes and seeds. The maximum peak in one column may come from a different row than the slowest time in another.

## Read an isolated registration capture

In a registration report, start with `analysis.profiles[pin]`. Its work
range and fixed success count cover the original oracle fixtures. The
three paired levels have separate results under `grid.samples`. Inspect
the matching entry under `registrations` for inputs, result format,
verification scope and raw batches. The timing includes result
disposal on prepared operands. The byte limit applies above baseline
residency. Result storage and bytes emitted through the API measure different
costs. Use a workflow capture to include preparation and reuse.

A complete registration capture covers all 394 implementation IDs with
three paired comparison levels per ID. The design identifies
whether mathematical inputs, workload length, context size or fixed-width
values change. Read the reference scope before interpreting the ratio of
reference time to Mesh time. Dense equivalents and cached operands can
change the cost of obtaining the same observation.

For each sample, compare the single-call `memory_fit` and `deadline_fit`
outcomes. Mesh applies a live byte limit. The conventional implementation
checks its declared active result and workspace payload. These scopes
exclude prepared inputs. Use a separate process measurement for RSS.
The completion deadline flags late results after the call. Inspect
`near_clock_floor` and the repeated timing samples before comparing ratios.
Use [guarded qualification](qualification.md) for preservation claims.

For the [isolated addition example](benchmarking.md#run-an-isolated-registration),
compare the fixed trial with the two single-call outcomes at each level.

```python
import json
from pathlib import Path

report = json.loads(Path("build/perf/add-left.json").read_text())
profile = report["analysis"]["profiles"]["S08.add.left.v1"]
for point in profile["grid"]["samples"]:
    print(point["variant"], point["fixed_status"], point["reference_scope"])
    for method in ("mesh", "reference"):
        trial = point[method]
        print(method, trial["memory_fit"], trial["deadline_fit"], trial["near_clock_floor"])
```

## Inspect one case

After [running S20](benchmarking.md), inspect the dimensions, rank and methods together.

```python
import json
from pathlib import Path

report = json.loads(Path("build/perf/s20.json").read_text())
group = report["specialists"]["S20"]
case = group["cases"][0]
print(case["n"], case["rank"], case["seed"])
print(case["references"], case["timing"])
print(case["work_cap"], case["byte_cap"])
print({k: v for k, v in case.items() if k.endswith("_us")})
print(len(group["boundaries"]))
```

| Field or suffix | Interpretation |
| --- | --- |
| `cases` | Common-budget comparisons, including mathematically expected infeasibility where applicable |
| `boundaries` | Tighter limits. Exclude these probes from speed estimates. |
| `*_us` | Microseconds. Repeated samples have minimum, median and maximum over seven runs. A single numeric setup field is one observation. |
| `checked_trial` | Timed trial includes the setup and checks performed inside the fixture. |
| `job` | Job timing collected as one interval. |
| `phases` | Separately measured phases. The summary adds medians. This estimate need not equal a median measured end to end. |
| `*_peak` or `*_peak_bytes` | Mesh peaks cover tracked context storage, including declared resident bytes. A reference peak can be calculated from its array sizes. |
| `*_upper_bytes` or `*_bytes_upper` | Memory bound, including a shared reference bound in some cases. |
| `work_cap` and `byte_cap` | Common case ceilings. Work is measured under `mesh.work.v1`. |

## Read the S20 comparison

The S20 fixture applies an `n × n` operator of the stated rank. Its
`factored` reference uses the supplied factors directly. Its `dense`
reference constructs a matrix first. Compare the routed time with both
references from the **same case**, keeping dimensions, rank and seed fixed.

For this fixture, `encode_upper_work` reserves caller-side preparation
before the context receives its budget. Add that reserve to
`routed_charged_work` to account for both parts. The corresponding
`routed_min_work` is the smallest tested allowance that admits the
whole job. It can exceed the amount ultimately charged because a phase
can require headroom before execution. The adjacent boundary uses one
unit below the shared cap. Only methods whose requirement reaches that cap
must refuse there.

## Make an adoption decision

Compare the best applicable conventional method against the application path you would ship. A workload can be attractive because it fits a larger logical input or a tighter memory envelope even if a small direct loop is faster. Report the largest verified size, the output obtained and the limiting resource. Label extrapolations and distinguish bounds from measured peaks.

[Optimization checklist](optimization.md) · [Resource measurement](resource-measurement.md) · [Limits](../concepts/limitations.md)

## Check comparability before using a ratio

Match the case, encoding, seed, output guarantee, reference scope, clock and
measurement boundary. In `contracts`, a fixture shortcut may exploit a
specific input pattern, while a weaker result may omit an enclosure or
witness. Neither establishes general performance for the full operation.

The `instrumentation.metrics` array links raw observations to a specialist,
zero-based case index and field name. Divide each elapsed nanosecond total
by its corresponding iteration count. A value near the clock floor can be
dominated by timer overhead even when the numerical answer is correct.
An interrupted sample can also bias the median. Repeat on a quiet host.

For fixed limits, compare the labelled outcomes per method. Mesh context
snapshots in `context_usage` are in destruction order and omit attempts
that refused before context creation. They are neither per-process memory
measurements nor a substitute for the conventional method's stated bound.
