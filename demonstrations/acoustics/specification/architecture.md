# G2 engineering contract

[Workflow](product.md) · [Public Mesh routes](specialists.md) · [Tests](verification.md)

Everything below describes the eventual application. Only `formal/`
and `reference/` have executable content at specification handoff.

## AC-A01 · Components

| Path | Ownership |
| --- | --- |
| `include/acoustics/` | Versioned public C11 types, units, statuses, lifetime and thread guarantees. |
| `include/internal/` | Private interfaces and checked size, integer and storage helpers. |
| `src/core/` | Job validation, units, period certificate, observation schedule, budgets and session transitions. |
| `src/conventional/` | Independent full-grid flux and optimized native periodic stencil. No dependency on Mesh rows. |
| `src/mesh/` | CSR builder, exact integer import, pinned updates, readback and accounting. |
| `src/io/` | Versioned job, checkpoint, result, preview and report readers and writers. |
| `src/application/` | Thin driver, isolated comparison workers, clocks and platform peak measurements. |
| `configurations/`, `datasets/` | Small reproducible cases, expected observations and provenance. Generate large inputs locally. |
| `tests/`, `benchmarks/`, `examples/`, `docs/` | Regression suite, reproducible comparisons, independent consumer, tutorial, model and limitations. |

Share parsing, job validation, output order and file writers. Keep
the full oracle's time update, physical neighbors, source lookup and
full-domain output indexing independent of quotient construction. The
native tile path may use the same validated period and index map as
Mesh. Do not force the native code to assemble a matrix. It must support
optimized two-layer updates, precomputed neighbors and native fixed-width
arithmetic where safe. Both native paths need exact widening for long
runs. Use signed magnitude base-$2^{32}$ limbs and checked carry for
small integer operations. No third-party arithmetic dependency is needed.

## AC-A02 · Library and lifecycle

Provide `AcJob`, `AcSession` and `AcCheckpoint` opaque handles, immutable
`AcJobView` and `AcSample` spans, `AcLimits`, `AcReport` and `AcStatus`.
Use the `ac_` prefix and document the fields and sizes. The following
behaviors are mandatory, with handles returned by output pointer.

1. `ac_job_create` copies a validated view. `ac_job_read` accepts a
   bounded reader. Expose checked dimensions and a job writer. Reject
   malformed records and unsupported versions before execution.
2. `ac_open` takes the job, explicit backend `full`, `tile` or `mesh`
   and limits. Retain the job until close. Verify the proposed period
   for every backend to select a common checkpoint encoding. The full
   path accepts a valid full job even if
   its candidate period fails. Build backend storage and enter step zero.
3. `ac_advance` advances to an absolute target up to the horizon. Deliver
   each due observation exactly once to a synchronous sink, starting with
   step zero on the first call. Samples include step, kind, ordinal,
   location, integer sign and magnitude, binary exponent and unit scale.
   Borrowed data expires on return. Do not reenter the same session.
   `ac_report` copies status, progress, backend, diagnostics and counters.
4. `ac_snapshot` copies a completed boundary for saving. `ac_restore`
   verifies compatibility and resumes **after** the saved observation
   cursor. `ac_reset` reinitializes the same job and reuses its static
   matrix. A new job always gets a new session. No hidden caches.
5. `ac_close`, `ac_job_release` and `ac_checkpoint_release` accept null,
   release owned resources once and never transfer Mesh handles to users.
   Independent sessions can use distinct contexts. Use a session serially.
   No implicit terminal access, fixed file paths or process termination.

Return distinct statuses for success, invalid input, unsupported version,
incompatible checkpoint, invalid period, range, memory, work, time,
output, cancellation, I/O, backend error and comparison mismatch. Keep
handle outputs null on failure. Check addition, multiplication, conversion
and offset bounds before allocation or access. Never wrap charged counters.
A cancellation flag or time limit is checked before each step and output
row. Commit only a complete step with acknowledged output. On partial
sink failure report the delivered prefix, mark the session failed and
require reset or restore from a previously committed checkpoint. Stream
consumers can discard a failed transaction. The driver stages output in
a fresh directory and promotes it only after all required files close
successfully. Refuse overwrite. Exit codes are 0 success, 2 input, 3
unsupported or refused, 4 mismatch and 5 other execution errors.

## AC-A03 · Portable records

The interchange format is ASCII, one line per record, tokens separated
by a single space, LF endings, decimal integers without redundant signs
or leading zeros. A reader may normalize CRLF. Reject trailing records,
missing values and noncanonical negative zero. The job grammar below
uses names in angle brackets for individual fields. Expand repeated
records in place. Literal tokens are case sensitive.

```text
AC2 1
grid <Nx> <Ny> <px> <py> <full|tile>
units <h_num> <h_den> <dt_num> <dt_den> <P_num> <P_den>
time <T> <H>
drive <z0> ... <zH-1>
cells <count>
cell <loss> <wall> <west> <east> <south> <north> <gain> <now> <past>
receivers <R>
probe <x> <y>
frames <J>
frame <step> <x> <y> <width> <height>
end
```

Repeat `cell` exactly `count` times ($L$ or $B$ per storage declaration),
`probe` exactly $R$ times and `frame` exactly $J$ times. Cells are
row-major. Units are reduced positive fractions. Gains and drive share
one clock. Validate reciprocal faces across all interfaces. Require tile
dimensions to fit and divide the grid for tile input. For full input
retain a positive, in-range proposed period as a hint, verifying it
before compact execution. Coordinates are zero-based, frame extents
positive and in bounds, and frame steps nondecreasing. At each step
emit probes in input order then due frames in input order, row-major.
Require at least one probe. Use the ranges in [M01](mathematics.md).

Support 64-bit platforms. Cap each dimension at $2^{20}$, $L$ at
$2^{32}$, $T$ at 4096, drive length, probes and frame count each at
4096 and all unit components at $10^9$. Limit a job to 256 MiB and
an input integer to 20 digits. These are validation ceilings, separate
from admission. Check sizes for full logical output even for compact
execution. No dense allocation may depend on an unchecked product.

A checkpoint begins with `AC2STATE 1`, contains the complete canonical
job through `end` and a `step <n> <full|tile> <cursor>` line. The cursor
counts acknowledged numeric samples through step $n$. Write one
`value <integer>` line for each scaled component in M03 order using
the indicated storage, then `end`. Validate exact job equality, cursor,
count, exponent implicit in $n$, magnitude bound $32^n$, and tape
against the drive. Checkpoint encoding is a job property. When the
period holds, **every backend** writes `tile` with the same representatives
from the origin, both layers and the same tape. The full solver still
evolves every site. It can use the input certificate and M02 to select
the first tile for serialization. Expand that tile on full restore.
Only a full job with a disproved period writes `full` and requires full
execution. Reject other tags. The same valid file must restart on
every compatible backend. Bound decimal tokens by $2n+2$ digits for magnitudes and enforce output and input
budgets. Checkpoints are trusted simulation output. Schema checks
cannot establish the history of an externally changed pressure value.

Write `case.ac2`, `state.ac2`, `samples.csv`, `results.jsonl` and one
`frame-<ordinal>.pgm` per frame. CSV columns are `step,kind,ordinal,x,y,num,exp`,
where `kind` is `probe` or `frame` and ordinals start at zero within
kind. Values in Pa are $P\,\mathrm{num}/2^{\mathrm{exp}}$. Use binary
P5 graymaps with maxval 255, first row least $y$, pixel
$\min(255,\max(0,\lfloor128+16u\rfloor))$. Record clipping counts.
Do not use rendered pixels to validate exact pressures. Restore with a
new output directory for the suffix. A comparison retains each worker's
outputs separately with a common report.

## AC-A04 · Builds and delivery

Support 64-bit Linux GCC and Clang, macOS Apple Clang and Windows MSVC
C11. Use CMake 3.20+, C11 runtime, platform measurement APIs and public
Mesh 1.0.0 interfaces. Offer static and shared library builds, installed
headers and an exported `Acoustics::acoustics` target. Keep source and
binary directories separate. CMake uses a supplied `Mesh::mesh` target
for the opt-in checkout build or `find_package(Mesh 1 CONFIG REQUIRED)`.
GNU Make on POSIX consumes pkg-config module `mesh`. Ship the MIT notice,
fixture generators and all dependency notices. No network or proof
toolchain at application build or run time.

Future acceptance commands start in this project. Supply a checkout
option `-DACOUSTICS_USE_CHECKOUT=ON` that consumes the local public
target with Mesh tests and examples disabled. Default OFF for export.
Test `cmake -S . -B build/app`, `cmake --build build/app --config Release`
(configure `-DCMAKE_BUILD_TYPE=Release` on single-config generators),
`ctest --test-dir build/app -C Release` and `cmake --install build/app
--config Release --prefix <prefix>`. Also test `make check` and
`make install PREFIX=<prefix>` on POSIX. Configure separate consumers
with `CMAKE_PREFIX_PATH` or `PKG_CONFIG_PATH`. Run the quick comparison
in checkout and exported builds and exercise embedding independently.
Keep default Mesh builds unaffected.
