# G2 engineering contract

[Workflow](product.md) · [Operations](operations.md) · [Public Mesh routes](specialists.md) · [Tests](verification.md)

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
| `src/analysis/` | Physical energy, windowed spectra, response and display bounds. |
| `src/experiments/` | Barrier generator, edit transactions, replay and paired physical comparisons. |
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

### Coding and comments

Use four spaces without tabs in C, lower-case snake case for functions
and variables, `Ac` for public types, `AC_` for public constants and
`ac_` for public functions. Keep file-local helpers `static`. Prefix
cross-file private names with `ac_internal_` and declare them only in
`include/internal/`. Public headers must compile independently and
document arguments, units, indexing, valid ranges, invalid inputs,
ownership, result lifetime, statuses and error-state guarantees.
Comment face signs, coefficient normalization, proof-dependent
integer bounds, split-step invariants, exceptional branches and cleanup
at the code that relies on them. Link the relevant O and M IDs.

Require warning-free C11 under GCC and Clang with
`-Wall -Wextra -Wpedantic -Werror` and MSVC with `/W4 /WX`.
Keep small module tests, independent numerical oracles, installed
consumer tests and end-to-end workflows separate under `tests/`.
Name tests by acceptance ID and case. Preserve the independent
`reference/` binaries and keep large runs explicitly selectable.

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
   location and unit. AC2 carries signed magnitude, binary exponent and
   unit scale. ACP carries reduced rational pairs or exact M11 components.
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

## AC-A03 · AC2 calibration records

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

## AC-A05 · Physical jobs and results

ACP uses A03's lexical rules. A rational is one `num/den` token in
lowest terms with positive denominator and canonical zero `0/1`.
Record counts control the immediately following group. The grammar
is for the **future** public driver, readers and writers.

```text
ACP 1
grid <2|3> <Nx> <Ny> <Nz> <Px> <Py> <Pz> <full|tile>
units <h> <dt>
steps <T>
sources <S>
source <pulse|repeat> <phase> <H> <sample0> ... <sampleH-1>
runs <C>
run <length> <rho> <c> <d> <west> <east> <south> <north> <below> <above> <mask0> ... <maskS-1>
probes <R>
probe <x> <y> <z>
frames <J>
box <step> <x> <y> <z> <width> <height> <depth>
energy <0|1>
spectra <Q>
bin <probe> <source> <first> <length> <k>
movie <0|1> <fps> <Pa-per-level> <count> <frame0> ... <frameCount-1>
end
```

- Use rational SI spacing, step, material, damping, table samples, mask
  multipliers and positive preview scale. Other numeric fields are
  unsigned integers. Mask times sample gives $s$ in M07. Repeat `source`,
  `run`, `probe`, `box` and `bin` by their counts. Omit variable tails of
  length zero. Index all lists from zero. Pulse phase is zero, repeat
  phase is below $H$. Apply the table clock from M07.
- Linear runs expand to exactly $B$ sites for a tile or $L$ for full
  input, in M07 order. Positive lengths, no adjacent identical runs.
  A run may cross rows. Store every directed face as `link`, `rigid`,
  `zero` or `imp:<Z>` with positive rational impedance. A link requires
  the opposite link at the adjacent logical coordinate modulo the grid.
  A non-link requires a non-link opposite, whose exposed boundary may
  differ. A barrier replaces both sides of a link. For 2D use
  $N_z=P_z=1$, $z=0$, depth one and two inactive `rigid` faces.
  Validate original records before resolving any derived coefficients.
  Full data may carry a failed hint as in A03.
- Apply A03 dimension, cell, time, unit, file and count ceilings.
  Allow 1–64 sources, 1–4096 samples each, 1–4096 probes and 0–4096
  boxes or bins each. Bound input rational components by $10^{12}$
  in magnitude, except for the tighter A03 unit bound on $h,\Delta t$.
  A window must fit steps 1 through $T$ and satisfy M11. Boxes must
  lie inside the logical grid, in nondecreasing step order. Emit
  probes, boxes, energy if enabled, then completed bins in input order
  within each kind at each step. No subsampling of a requested box.
- An enabled movie selects 2–4096 frames with identical plane, origin
  and extent, strictly increasing steps and constant stride. One
  extent is one. List the other axes in increasing axis order, taking
  the highest singleton as normal in a tie. Use the first remaining
  axis horizontally. Use 1–120 fps. Disabled form is `movie 0 0 1/1 0`.
- Bound each internal exact integer, including scales and temporary
  products, to $2^{20}$ bits. Preflight known growth and check live
  growth and file limits before extension. Check memory separately.
  These ceilings permit a diagnosed range or resource refusal.
  Never reduce precision to obtain admission.

Write `case.acp`, `state.acp`, `results.jsonl` and `samples.csv` with
`step,kind,ordinal,x,y,z,pressure_Pa`. Probes and exact box samples use
reduced rational pressure. `energy.csv` contains
`step,stored_J,input_J,bulk_J,boundary_J,residual_J,total_input_J,total_loss_J`
when requested. Use interval ending at this step and zero increments
initially. `spectra.jsonl` contains each bin's ordinal, window, probe,
source, exact Hz, reduced polynomial arrays for $X,Y$, paired arrays
for $H$ and any $R$ and squared magnitude, display enclosures and
undefined reasons. Use ascending powers and explicit zero coefficients.
Use string rational tokens for all exact values. Include each job and
source identity in paired results. Preserve both raw runs.

Write selected frames to `pressure.apng`, grayscale 8-bit, full canvas
each frame, no blending, no disposal, infinite loop, delay `1/fps`.
Use pixel $\mathrm{clamp}_{0,255}(\lfloor128+p/\text{scale}\rfloor)$
with scale in Pa per level, least vertical coordinate first.
Write `movie.csv` with frame ordinal, box ordinal, step, exact seconds,
axes, scale, delay and low/high clipping counts. Require valid PNG
checksums and animation sequencing. A streaming writer using stored
DEFLATE blocks suffices. No viewer or external encoder dependency.
Charge every byte. Export is a separate lossy observation of the same
full-resolution samples. Do not validate physics from pixels.

### Resume and ownership

Expose rational input spans, source, face, frame and analysis descriptors
via a versioned ACP view in A02. Support immutable job inspection and
analysis sinks. Borrowed integer limbs expire on callback return.
A failed restore never changes a live session. Keep an absolute clock,
all source phases and prior samples (recomputable from job and clock),
both layers, the scale and any energy velocities. Compute preview
velocities without changing stored half-step state.

Use `ACPSTATE 1`, canonical ACP job through `end` and
`step <n> <tile|full> <cursor> <K> <D>`. Apply the A03 common encoding
rule. Write `pressure <current> <history>` in site order as M09 integers.
For energy include `velocity <west> ... <above>` per site, outward
rational velocities at $n-1/2$, zero inactive entries, opposite signs
on paired faces. Follow with `ledger <stored> <total-input> <total-bulk>
<total-boundary>` when enabled. Retain `sample <step> <probe> <pressure>`
for each probe in any unfinished window, once per needed step and probe
in time then probe order. Include `pixel <byte>` for every prior movie
pixel in movie order with `clip <low> <high>` after each frame, then
`end`. A resumed movie combines these frames with the suffix. Scalar
outputs already delivered stay in the prefix. The cursor counts probe
values, box values, ledger rows and completed bin records through $n$.
Derive record counts, frame times and phases from the job and $n$.
Validate counts, tags, bounds, exact job, scales, ordering and opposite
velocities before restoring. Checkpoints are trusted run artifacts as in
A03. Enforce the worker file cap on checkpoint read and total writes.
Never serialize handles, paths or processor-specific numbers.

## AC-A06 · Barrier experiments

Offer an opaque `AcExperiment` and `ac_experiment_create`, `_edit`,
`_preview`, `_run` and `_release` operations under that prefix. Copy
parameters, return immutable new jobs, keep prior jobs valid, and pass
the chosen backend and limits explicitly. The driver's line protocol
and a noninteractive replay file call this same interface. No UI code
in the solver. Ship the initial recipe next to each generated ACP job,
including generator version, dimensions, material, original face map,
source, receiver and analysis settings. Validate regeneration against
the job before permitting geometry edits. An arbitrary ACP file can
still be run without a recipe.

- In each repeat block cut the links from $y=j$ to $j+1$ in both
  directions except at apertures. Number pitch cells from zero.
  For pitch $p$ and width $w$ admit residues in
  $[\lfloor(p-w)/2\rfloor,\lfloor(p-w)/2\rfloor+w)$.
  Intersect the $x$ and $z$ openings in 3D. Require pitches dividing
  their block axes, $0\le w\le p$, and $0<j<P_y-1$. Use pitch and
  width one in inactive $z$. An open control restores the original
  links. Reject attempted edits on incompatible original cuts.
- `show` displays geometry, source, active bins, receivers and certified
  repeats. `set aperture X Z`, `set pitch X Z`, `set barrier J`,
  `set density R`, `set speed C` replace the specified parameters
  (material edits apply uniformly). `set period H` selects a repeating
  square drive, positive for the first half, negative for the second,
  scaled by the existing mask. Require even $H$ dividing the selected
  window lengths, reset phase to zero and include the fundamental
  $k=W/H$ in each window. `set drive pulse` restores a single unit
  impulse. `set pattern sheet` or `set pattern point X Y Z` chooses
  the repeated sheet or one logical emitter. The point may require
  full input and a new period. Preserve the chosen physical job.
- Each successful edit records normalized parameters and recomputes
  admissibility. Reject invalid edits atomically with the offending
  field and keep the previous job. `run`, `compare-open` and `save PATH`
  write new numbered outputs or the named file and recipe. Record
  commands, status and file references in `session.txt`. Compare
  current and prior receiver responses only with aligned bins, clock
  and coordinates. Identify changed inputs. `quit` closes resources.
  `experiment --replay FILE` replays commands into a fresh root with
  relative save paths. Preserve all physical outputs and report any
  changed status. Diagnostic messages and timing may vary.
