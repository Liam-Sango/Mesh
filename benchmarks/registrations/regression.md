# Comparing pinned registration timings

Capture at least two independent reports for each build. Use the same registration selection, fixed budgets, host and CPU affinity. Pair captures by their position on the command line.

```sh
python3 benchmarks/registrations/compare_pins.py \
  --baseline baseline-1.json baseline-2.json \
  --candidate candidate-1.json candidate-2.json \
  --json registration-comparison.json
```

The comparator validates each registration report and checks pin, source, fixture, reference, environment and clock identities. Each cohort must contain the same runner and benchmark binaries. Across cohorts, benchmark binary identities may differ. Both cohorts must use the same runner fingerprint. Reused capture timestamps and repeated sets of raw timing vectors are rejected.

By default every full shape must match. When reviewing a change to
coefficient bounds, use `--compare-widths` with captures made by a probe
that records `width_independent_shape`. The alternate fingerprint omits
only coefficient width bounds on results and operands. An upstream result
can become a downstream operand. Compare only fixtures with unchanged
generators, policies, requests and values. Neither fingerprint hashes
coefficient payloads.

When several observations share the alternate fingerprint in one source
and pin, the comparator retains the input widths to distinguish them.
Any remaining duplicates must match by full shape. Both widths and full shapes
must be stable within each build. Changes appear under `resource_changes`
as `input_widths`, `result_width` and `full_shape`. Each metric carries
`baseline_shape` and `candidate_shape` for looking up the original rows.

The default slowdown threshold is 15 percent. Use `--min-slowdown-percent` to change it. Each paired observation uses the seven batch samples, their median and median absolute deviation, and the measured clock floor. A Mesh timing is a repeatable slowdown only if every pair independently supports a slowdown above the threshold after applying the uncertainty margin. Conventional reference timings are reported separately. The output also lists replay-counter changes, fixed-cap outcomes and changes in accounting or work and byte admission boundaries.

The command exits with 0 for a passing comparison, 1 for a repeatable Mesh slowdown, and 2 when the comparison is inconclusive or the inputs fail validation.

Keep generator definitions, verification methods and fixture inputs identical
between builds. Shape identifiers omit operand payloads. For v2 the comparator also matches
the operand fingerprint scheme and each recorded operand digest. Historical
null digests leave payload identity unresolved. Comparison version 2
captures require the checked three-level designs. The comparator rejects
reuse of either complete timing set independently. Storage and single-call
admission changes appear under `resource_changes`. A missed deadline does
not by itself qualify as a repeatable regression in calibrated batches.
