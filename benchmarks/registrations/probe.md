# Native registration probe

The registration benchmark compiles separate executables from the existing oracle sources. Only those executables include `probe.h` before compiling the fixture translation unit. The wrapper calls the native API first and returns the original status and result to the oracle, which still runs its normal checks. The production library and normal tests require no probe support.

`MESH_BENCH_PINS` selects comma-separated implementation IDs. The probe collects successful calls with distinct fingerprints derived from operand and result metadata (including axis descriptors), operation IDs, the effective policy, and attribute keys, kinds and values. A null policy and an explicit default policy produce the same fingerprint. It keeps at most sixteen shapes per pin and process. The final four slots are reserved for new domain signatures. Unlabelled fixtures can contribute up to four shapes per domain signature. Additional fixtures can call `mesh_bench_variant()` with a label that stays valid until replaced or cleared with `mesh_bench_variant(NULL)`, or set `MESH_BENCH_VARIANT` for the process. A label participates in the shape fingerprint and appears in every corresponding observation. Fingerprints omit pointer addresses, storage byte counts and operand payloads. They identify fixture shapes within a build. Storage sizes can differ across architectures. Selection and labels are process-local and intended for single-threaded fixtures.

The probe saves the input handles before the original call publishes its result, then borrows those immutable operands on their existing context. Contexts with registered extensions are skipped. Setup and oracle verification run outside the timed batches. Each iteration resets work, emission and peak accounting, makes the exact pinned public call, then releases the returned reference. Timing includes that reset and result cleanup along with the call's normal graph construction, planning, kernel and disposal. Each observation contains seven raw batch durations and iteration counts chosen by the standard timing harness. The runner records the clock source and calibration in a sidecar. The harness uses a monotonic clock where available and falls back to process CPU time. The throughput measurements run batches of one, four and sixteen independent calls when the singleton takes under one millisecond. Longer calls report only the singleton.

The probe restores the context configuration, accounting, diagnostic buffers, floating-point environment and errno from the original call before returning to the oracle. The retained original result is part of the constant resident baseline, along with operands and any other fixture handles. Replays use system allocation callbacks so that fixture-specific failure injection and accounting remain isolated. Only untimed trials count allocations and reallocations. The probe checks live bytes and reference counts after each trial and timed batch, and verifies that refusals preserve the output slot. A successful trial reports live bytes with the replay result still retained and peak bytes at its high-water mark. Subtract `baseline_live_bytes` to obtain operation-local live and peak increments. `output_bytes` counts bytes charged against Mesh's emission budget. `result.stored_bytes` reports the native representation's stored size.

Each successful untimed trial checks public result metadata and internal layout, bounds and axis fields. A separate untimed replay compares values with the original output. The observation counts comparisons of canonical exports, exact integer array exports, native numeric and unsigned vectors, immutable aliases, and native payload fingerprints. Tuple children are checked individually. Numeric vectors compare coordinate IDs, canonical number limbs or interval endpoints. Canonical and integer-array exports use independent capped validation budgets. Both policies require payload checks for otherwise opaque results. Historical v1 reports may contain metadata-only checks.

Prepared v2 observations and phase sweeps identify the operand encoding as
`mesh.bench.operand.v1`. The historical `operand_exports` array holds one
fingerprint per operand. The probe follows native payloads and child handles
and encodes scalar values, interval endpoints, bigint limbs and structural
fields without hashing native pointers or padding. Legacy codes use their
encoded bytes. The probe recomputes the operand fingerprints after replay to
check that operand payloads remain stable. A missing traversal fails the
probe. Fingerprints are deterministic comparison evidence. The oracle
executable still performs its original independent mathematical checks.

When invoked directly without environment overrides, the probe defaults to 50,000 work units, 65,536 live bytes above the resident baseline, and 65,536 emitted bytes. The report runner supplies its own limits, recorded in the report. Set the direct probe limits with `MESH_BENCH_WORK_CAP`, `MESH_BENCH_BYTE_CAP`, and `MESH_BENCH_OUTPUT_CAP`. The work and live-byte probes vary one ceiling at a time. They execute native calls at adjacent integer limits and record a successful admission and the lower refusal. Every trial records status, accounting, allocation calls and the limits supplied to the library. Observations are single JSON objects following `mesh_pin ` on stdout. Treat the observations as valid only after the oracle executable exits successfully.

A complete current capture includes reservation and inner debit counters
on each trial, a work-only replay and two total-budget profiles. The
[resource audit](README.md#audit-resource-admission) describes their
scope, including when starting residency prevents a profile replay.
The validator accepts older captures without this block and rejects
partial diagnostics within a capture.

With a grid label the probe also exports the observed interval endpoints
of enclosed scalar, tuple and numeric vector results. This inspection runs
after timing. Each `memory_trial` executes independently with only the live
byte ceiling applied. Its duration covers the public call through return,
excluding disposal. Compare with the corresponding conventional trial
using the [capacity interpretation](README.md#compare-budgets).
