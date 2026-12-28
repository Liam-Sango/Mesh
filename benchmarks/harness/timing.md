# Specialist timing

The specialist sweep uses seven samples per reported metric. Set
`MESH_BENCH_PRECISE=1` to enable calibration. For each successful workload and
method, the harness runs an unreported calibration round, starting with one
trial and doubling until the batch reaches the target duration or 4,096 trials.
The target is at least 50 µs and at least 100 times the larger of the clock's
reported resolution and the median interval between consecutive reads. The seven
sample rounds rotate the method order and use the calibrated counts. The default
sweep uses one trial per sample. Adjacent budget probes also use one trial per
sample and keep their original status and resource checks.

For complete jobs, one clock interval covers the batch of checked trials. Every
trial still has its original caps and owns its context, output and cleanup.
Results pass through a compiler barrier during the batch. Prepared jobs and
other phased measurements accumulate intervals measured inside independently
checked trials. Calibration for those phases also stops when the full trial
batch reaches 1 ms. A short phase may still be sensitive to the clock's read
cost. The harness reports that cost separately and keeps the elapsed samples
as measured.

Set `MESH_BENCH_SAMPLES` to a writable file path to capture the sidecar. The
first JSON line is a `clock` record containing clock name, resolution, median
back-to-back read interval, batch target and batch limit. Each `metric` record
identifies the specialist `id`, zero-based successful case `row` and exact
stdout field `name`, including `_us`. `elapsed_ns` and `iterations` are parallel
arrays in acquisition order. `mode` is `batched` for one contiguous interval or
`phase` for the sum of several phase intervals. For each sample, divide elapsed
time by its trial count. Stdout prints the median, minimum and maximum of those
seven per-trial times in microseconds.

For example, this captures both checked-job and prepared-query samples for S52.

```sh
MESH_BENCH_PRECISE=1 MESH_BENCH_SAMPLES=/tmp/mesh-s52.jsonl \
  build/make/benchmarks/mesh_benchmark --quick S52
```

The sidecar covers repeated metrics in successful specialist sweep rows. Single
observations of fixture construction and measurements in the extended developer
sweep use the legacy reporting path. Timing evidence is most useful when runs
use the same machine, build settings and sweep cases.
