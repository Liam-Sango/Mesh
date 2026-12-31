# G2 execution through Mesh

[Derivation](mathematics.md) · [C check](../reference/check.c) · [Evidence](record.md)

## Execution map

Use Mesh 1.0.0 with built-ins and a serial context. The reduction is a
host-verified change of coordinates. S21 performs the coupled propagation,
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
measure host allocations or physical arithmetic. For each reference job
charge at most 32 MiB context live bytes, $10^{12}$ work units and
1 MiB emitted bytes. The application budgets and rerun requirements
are in [verification](verification.md).
