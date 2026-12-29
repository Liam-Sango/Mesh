# Qualify prepared-call performance

Use the guarded Linux campaign to compare two optimized builds of the same
registration harness linked to their respective libraries. A full campaign
covers 394 pins with 2,737 Mesh observations and 1,182 conventional reference
points per accounting mode. The three modes are v1, v2 guaranteed and v2
incremental. A decision applies to median prepared-call throughput on the
selected fixtures. Measure application setup, reuse and tail latency
separately.

## Choose the stage

| Stage | Evidence |
| --- | --- |
| Reliability checks | Exercise the inference, collection, controls and recovery code before collecting campaign data. |
| Controls only | Check synthetic inference, planned power and paired physical controls on the selected host. `controls_passed` supplies host-control evidence. |
| Diagnostic | Collect one quick pair with a focused pin or perform an A/A check. It cannot establish preservation. |
| Standard | Use 24 accepted pairs at the standard look, then 32 fresh precise pairs for unresolved pins. The default plan. |
| Release | Use the standard and precise looks, then 48 fresh release pairs for unresolved pins. |

The standard and release plans require all three control gates to pass.
A completed control failure can still permit a diagnostic collection and
leaves the build comparison unresolved. The native controls compare five
workload classes. The source checkout's
`benchmarks/registrations/physical-controls.md` defines the power target,
acceptance criteria and host evidence.

## Set up and run

Keep the harness, fixtures, toolchain, options, linkage and floating-point
settings matched. Build the baseline first with its family benchmark, pin
executables and `mesh_pin_link.txt` together. For Make, run
`make -j1 benchmark benchmark-pin-build` with the baseline's build settings
and a dedicated `BUILD_DIR`. Keep the source revisions or patches and
build logs. Run campaign collection separately from builds on the same
quiet Linux host.

The following assumes the baseline binaries are already in
`build/base/benchmarks/` and both Make builds use the shown optimization
flags. Each new campaign needs a fresh, ignored or external evidence path.

```sh
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-reliability-test
make -j1 BUILD_DIR=build/candidate CFLAGS='-O2 -std=c11' benchmark-qualify \
  BASELINE=build/base/benchmarks/mesh_benchmark EVIDENCE=build/qualify-01 PLAN=standard
```

Add `CONTROLS_ONLY=1` to the qualification command for a host check in
its own evidence directory. The command still requires both builds.
For a focused campaign set `OPERATION` to an exact implementation ID.
Use the direct Python procedure in `benchmarks/registrations/regression.md`
for CMake builds, explicit revision declarations, CPU selection or a model
subset. Save the same binary paths and build settings for the entire campaign.

## Resume and interpret the evidence

Set the group size before collecting data. The default maximum group size
is 32 pins. A group is a collection and retry unit. The statistical family
still covers all selected observations. Use `SECONDS_LIMIT` (Python
`--seconds`) to limit new scheduling for a slice. A started pair may
finish after that limit.

After a scheduling stop, inspect `report.json` and repeat the original
campaign with `RESUME=1` (Python `--resume`). An unfinished slice can
produce a nonzero exit. Keep the full evidence directory and the original Linux
boot, selected CPU, sources, paths, binaries and plan options. The checkpoint
verifies and replays accepted and rejected attempts. Captures themselves
are restarted if interrupted. An interrupted attempt can use retry allowance.
A completed verdict stays fixed.

Keep the runner checkout's Git HEAD and dirty state stable from the first
capture through the last. The collector compares both fields across reports.
Untracked evidence, a rebuilt artifact in a tracked path, committing or
stashing between slices can change the recorded state. Put generated
files in ignored paths such as `build/` or outside the checkout and retain
the source identity and any patches separately. Checkpoint hashing covers
the runner inputs and binaries selected by the plan. The recorded dirty
flag alone cannot identify the contents of a local patch.

Read the control receipts and host rejection logs before using intervals.
The campaign alternates build order and checks sampled host and sibling
load around measured windows. Sampled telemetry can miss shorter spikes.
Each accepted pair contributes one ratio of per-call medians. The seven
timing batches inside an arm are repetitions within that pair. The
campaign uses simultaneous intervals for the median ratio. An upper
endpoint below 1 indicates improvement. An upper endpoint strictly below
1.15 qualifies preservation within the margin. A lower endpoint strictly
above 1.15 indicates regression. An interval touching or crossing 1.15,
missing pairs or clock-limited observations leave the result inconclusive.

Read `plan.json`, `report.json` and the raw attempts together. Verify
typed input and result identity, policy coverage and deterministic
resource changes. A review binds an exact change digest to its rationale.
To approve a verified change, supply `REVIEWS=reviews.json` (Python
`--reviews reviews.json`) when starting a new campaign. The JSON object
maps each approved digest from `deterministic_changes` to a nonempty
rationale. A resumed campaign must retain the original review contents.
The report can distinguish `controls_passed`, a qualified pass, regression,
incomplete evidence and required resource review. Keep the reports,
rejection logs, native controls and review file together.

[Benchmark index](index.md)
