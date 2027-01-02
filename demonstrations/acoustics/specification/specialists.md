# G2 execution through Mesh

[Derivation](mathematics.md) · [Operations](operations.md) · [C check](../reference/check.c) · [Evidence](record.md)

## AC2 calibration path

Use Mesh 1.0.0 with built-ins and a serial context. Both profiles use
stable 1.x calls and the default v1 accounting model. No experimental
accounting API is required. The reduction is a
host-verified change of coordinates. For AC2, S21 performs the coupled propagation,
history update and change of forcing in every simulated step. A single
sparse block operator supports loss, spatially varying faces, cut edges
and signed sources. No separate-domain solves or library changes are
required.

| Route | Owner and operands in order | Operation, output and next use |
| --- | --- | --- |
| AC-R01 | Host, AC-M01–02. Original job, candidate periods, both pressure layers and complete drive. | Check the model and period. Construct tile rows, state and a receiver index map. Full inputs remain available to the dense oracle. |
| AC-R02 | Host → Mesh, AC-M03. `MeshCsrInput` from `mesh/formats/matrix.h`. | `mesh_value_import` with `linear.csr@1`, `MESH_DOMAIN_Z`, $D$ rows and columns, $Z$ nonzeros, $D+1$ row offsets, $Z$ zero-based columns and $Z$ values. Operand 0 of R04. |
| AC-R03 | Host → Mesh, AC-M03. `MeshNumericVectorInput` from `mesh/formats/vector.h`. | Import `vector.number@1` in Z of length $D$, null auxiliary pointer and $D$ numeric entries. Initial or restored state is operand 1 of R04 and input to R05. |
| AC-R04 | Mesh specialist S21. R02 then R03 or previous R04. | `mesh_call_specialist` pinned to `S21.csr.apply.v1` with `linear.apply`, no attributes. Exact `vector.number@1` in Z, length $D$, input to the next step and R05. |
| AC-R05 | Mesh core. R03 or R04 only. | `mesh.vector.entry.v1` with `vector.entry` and one `index` of type `MESH_ATTR_U64`, zero-based. Exact `scalar.bigint@1` in Z. |
| AC-R06 | Host, AC-M04. One R05 value, time and logical selection. | Read via `mesh_value_get_i64` where proven in range or export `text/canonical` with no attributes for general exact integers. Interpret with denominator $8^n$. Restore order, repeat and stream logical observations. |
| AC-R07 | Full-grid C baseline, independent of R02–06. | Apply the physical flux differences in AC-M01 at every logical site. Compare exact scaled numerators. A separate native tile implementation is planned as a diagnostic of the same reduction. |

CSR row offsets begin at zero and end at $Z$. Accumulate coincident
indices, remove zeros and sort each row by increasing column. The final
empty tape row is intentional. Use `MeshNumberInput.numerator` with
sign and canonical little-endian base-$2^{32}$ magnitude limbs. Zero
has no limbs. Retain descriptor storage until import returns. For a
tile of width $p_x$ and index $j=y p_x+x$, the vector indices are $j$
for pressure, $B+j$ for history and $2B+k$ for tape sample $k$.
The old pressure becomes scaled history. Shifting without multiplying
by eight changes the next physical step.

## Contract and observations

Start with `mesh_policy_default`, request `MESH_PRECISION_EXACT` and
set `allow_dense=true` and `compact_only=false`. The dense object is
the **tile vector**. No full pressure array is required by the Mesh
backend for a compact job. R01 may scan an explicitly supplied full
array. The reference deliberately allocates the full oracle too.
Direct pinned calls use no explicit plan, converter, reshaping, graph
fusion, alternate registration or backend fallback. Plan compatibility
and `MESH_STALE_PLAN` tests are inapplicable here. Do not credit a
compiled-plan speedup.

Reuse the immutable R02 handle only within its live context and the
same matrix definition. In the application retain it for repetitions of
the same job, resetting R03 each time. Rebuild on any changed job. Hold
the old state until R04 succeeds and metadata checks pass. On failure
release partial outputs and preserve only a complete step for restart.
Read an R05 scalar while the state is live, release exported blobs with
`mesh_blob_release` in the same context, then release the scalar.
Release both matrix and state before destroying the context. Never
persist Mesh handles. Return stage, API status and copied diagnostic
on failure. Distinguish domain or precision errors, admission refusals,
range failures and unsupported versions. Do no numerical work on an
invalidated state.

The [capture](evidence/check.txt) records successful **pinned** operations
and cumulative counters. The program verifies format ID, domain and
exact guarantee via `mesh_value_describe` on every import, application
and extraction. The descriptor sizes and exhaustive component comparisons
test the required shape and ordering. Work and peak are reported by
`mesh_context_usage` with default v1 accounting. These counters do not
measure host allocations or physical arithmetic. For each AC2 reference job
charge at most 32 MiB context live bytes, $10^{12}$ work units and
1 MiB emitted bytes. The application budgets and rerun requirements
are in [verification](verification.md).

## ACP physical path

The 1.0.0 library has no need to store the logical mesh topology or
interpret a wall as a new physical primitive. The host proves which
sites repeat, gathers the correct physical neighbors and keeps the
time levels. **S21 computes every next pressure**. Use the same pinned
operation and exact policy as R04 with a rectangular matrix. This
avoids a whole-tile augmented matrix and a scalar API read for every
pressure in the fixed-width case.

| Route | Owner and ordered inputs | Output and checks |
| --- | --- | --- |
| AC-R08 | Host, job records, geometry edits, prior state if any. M07–09. | Validate materials, sources, boundary pairs, stability and period. Derive exact multipliers. T27 builds the rows and takes the LCM over each reduced mask times rational table sample divided by mass plus loss. T17–19 and T28 use fixed evaluated rows. |
| AC-R09 | Host → Mesh, one immutable strip pattern. [strip_matrix](../reference/strip.c) uses the R02 descriptor with $W$ rows, $9W$ columns, $W+1$ offsets and at most $9W$ nonzeros. | `linear.csr@1` in Z. Column $9x+j$ denotes lane $j$ in the [declared order](../reference/strip.h). Separate equal physical neighbors occupy distinct columns. Skip zero weights. |
| AC-R10 | Host → Mesh, M09 scale, previous levels and current injection difference. [gather](../reference/array.c) reads periodic neighbors and both layers. Import as R03 of length $9W$. | Exact `vector.number@1` in Z. Zero-weight lanes may contain ignored values. T17–19 and T27 use up to two limbs. T28 [gather](../reference/wide.c) borrows up to seven magnitude limbs from the live banks and drive. |
| AC-R11 | Mesh specialist, R09 then R10. `S21.csr.apply.v1` with `linear.apply`, no attributes. | Exact `vector.number@1` in Z of length $W$. This is the only producer of candidate new pressures. |
| AC-R12 | Host, R11 result. `mesh_value_export` with `array/row-major-i64` and no attributes for proven in-range results. | Verify $8W$ bytes, copy native integers with `memcpy`, release blob. For wider rows use R05 and canonical integer export as in R06 with M09's new scale. T28 executes this path throughout. Release the row after readout. After the last strip rescale history and rotate. |
| AC-R13 | Host, resulting pressures, materials, phase, velocities, observation list. | Return ordered samples by logical coordinate, apply M10 and M11 and write the A05 outputs. T27 checks exact pressure-derived energy and analysis. The supplemental T17 energy measurement is diagnostic. |
| AC-R14 | Independent conventional path, original inputs and both time levels. | M07 at each full-grid site without reading any CSR. The small witness checks the equivalent flux differences on every representative after each S21 row before promotion. Test the complete full grid independently at feasible application sizes. |

The [physical reference](../reference/array.c) uses four matrices per
case, including repeated free patterns. In the room the layer determines
the pattern. In the screen case use source, two sides of the screen and
free rows. Hold matrices through all steps. Reuse the scratch arena only
after the synchronous import returns. The largest case has $W=1024$,
9,216 gathered entries, 1,024 output entries, 8,192 specialist calls
and one 8,192-byte export per call. Its 64 MiB of **cumulative** exports
are consumed row by row. The host scratch structure measured 892,936
bytes on the reference ABI. Check each call and metadata as in R02–06.
Keep a failed partial bank private and discard it. No backend fallback.

Use a fresh context with 64 MiB live, $10^{12}$ work and 128 MiB
emission limits for each physical witness. The verification flux
calculation reads old layers independently, never supplies an input
to S21 and is excluded from future production timing. R08 validation,
general-width R12, rational analysis and editing must handle arbitrary
accepted inputs in the application. Serialization and media delivery
remain application obligations. T06 checks the wide scalar route separately.
Pressure propagation is local and spatially varying. A translation
certificate plus sparse rows implements it directly. No convolution,
Fourier specialist, execution graph or separate periodic registration
is assumed or credited. The frequency measurement acts on recovered
microphone traces.

### Exact wide rows through the next gather

In T28 [strip_numbers](../reference/strip.c) imports a 288-entry
R10 vector, calls R11 and releases the RHS. Retain the 32-entry
result for 32 pinned `mesh.vector.entry.v1` calls, each with one
zero-based U64 `index`. Check the Z, exact `scalar.bigint@1` result.
`strip_entry` exports `text/canonical` without attributes, releases
the scalar and hands the counted blob to [decode](../reference/wide.c).
Accept only `0` or an optional minus sign followed by a nonzero digit
and further digits. Parse the entire blob and release it immediately.
Discard the partial bank on any failure. A range proof selects this
route before step one. No attempted narrow export is required.

After all rows succeed, multiply old current and scale by 16 using
checked carry. New current is the decoded bank. Both levels feed
the following R10, including wide negative values and periodic
neighbors. The host maintains no alternate compact pressure solver.
R14 [direct](../reference/wide.c) evolves its own 512² staggered
field using signed balanced digits and no Mesh calls. It reads
the candidate only to verify both layers and five probes per step.

### Physical construction and edited runs

T27 [experiment.c](../reference/experiment.c) uses R08 `certify` and
`derive`, then R09–12 through the same `strip_matrix` and `strip_apply`
on fresh matrices after every edit. At width four each matrix is
$4×36$ with at most 36 entries. At full width it is $8×72$ with at
most 72 entries. Four handles live until the final comparison. The
reference imports and exports exact integer vectors at each step.
R13 `account` and [spectrum.c](../reference/spectrum.c) consume those
outputs. R14 [first_order.c](../reference/first_order.c) uses the full
primitive input, sign-paired face impulses and direct pressure balance.
The two paths share only the input description and checked elementary
fraction routines in [exact.h](../reference/exact.h). The diagnostic
host runs both in one process, retaining both states. Fail on any
nonexact division, range violation, partial read or differing result.
The bounded fixtures use the R08–14 context limits above. No graph,
conversion or extra registration is used for the host analysis.

In R01 the host checks AC2 coefficient ranges, both initial layers,
drive samples and all positive-direction reciprocal pairs **before**
period equality. A repeated mismatch still fails at full period.
For T27 R08 accepts a repeat-table edit only for admissible periods,
resets phase and rebuilds the session. R10 and R13 share `channel`.
The checkpoint window preserves unweighted channel values alongside
decoded microphone values. R13 [spectrum.c](../reference/spectrum.c)
checks inverse certificates using an unreduced polynomial product.
[preview.c](../reference/preview.c) uses rational grid bounds for
complex Horner and division and can return unresolved. These are
host observations of the S21 trajectory, charged to both solvers.
