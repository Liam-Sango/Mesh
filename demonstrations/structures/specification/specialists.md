# Structural execution through Mesh 1.0.0

[Model](mathematics.md) · [C calls](../reference/public.c) · [Tests](verification.md)

Use the installed C API, built-ins and one serial v1 context per worker.
Each row below names ordered operands, request and full implementation
ID. Use `mesh_value_import` for input and `mesh_call_specialist` for
the pinned operation. Exact Q with default policy unless noted. No
implicit conversions. Require `MESH_OK` and check actual format, domain
and guarantee with `mesh_value_describe`. All vectors in the exact
linear path are `vector.number@1` in Q with canonical labels starting
at zero. Scalar Q results are `scalar.rational@1`.

## Correspondence

| ID | Owner, input and operation | Output, interpretation and evidence |
| --- | --- | --- |
| ST-R01 | Host. M01–04, M07–10, M13–14. Geometry, local basis, material and load construction, scatter, prescribed lift, ordering, partition, recovery, rankings and reports. | Canonical records, matrix and RHS, dependency keys and bounds. T03–09 and T21–22. No specialist decides whether a joint is supported. |
| ST-R02 | S21. `MeshCsrInput` as `linear.csr@1` then a displacement vector, `linear.apply`, `S21.csr.apply.v1`. | Nodal forces in original order. Compare each row of the base system with the load in T03. The same CSR feeds R03 and R04. |
| ST-R03 | S66. R02 CSR, `linear.elimination_pattern`, `S66.pattern.analyze.v1`. Attribute `order` U64_LIST of free positions, first eliminated first. | `linear.pattern@1`. Optional U64 `width` caps later neighbors. Reversed order in small checks. Compare against original-order answers. |
| ST-R04 | S67. R02 CSR then R03 pattern, `linear.ldlt`, `S67.ldlt.factor.v1`. | `linear.ldlt@1`. Require symmetry and positive pivots, including fill. R05 reuses the factor. |
| ST-R05 | S67. R04 then a free load or direction, `linear.solve`, `S67.ldlt.solve.v1`. | Solution in original free order. T03 retains one factor through four solves. R02 checks the products. R01 scatters, recovers and checks M07. |
| ST-R06 | S72. `MeshSchurInput`, `linear.schur@1` then the ordered load. `linear.condense`, `S72.schur.condense.v1`. `linear.schur_solve`, `S72.schur.solve.v1`. | M04. First operation returns row-major augmented boundary rows with the load last. Second returns the boundary or one private vector with U64 `block`. T04 checks all. Host maps local labels to global IDs. |
| ST-R07 | S27. `MeshRankOneFamilyInput` as `system.rank1_family@1`. `system.solve_family`, `S27.solve.v1`. | `system.rank1_response@1` for R10–12. M05 with a checked fixed direction, load and affine stiffness switches. T02, T05, T08–09. |
| ST-R08 | S28. `MeshWoodburyInput` as `system.woodbury@1`. `system.solve_updated`, `S28.solve.v1`. | M06 full revised vector. T06 checks the certified W and base load solution, simultaneous edits and singular correction. |
| ST-R09 | S71. `MeshBareissInput` as `linear.bareiss@1` then the small RHS, `linear.solve`, `S71.bareiss.solve.v1`. | M06 correction z. T06 compares a 2 × 2 system to R08 and R05. For a sparse base keep R05 responses, construct the small matrix in host code and recover with M06. |
| ST-R10 | S27. R07 then probe vector, `system.observe`, `S27.observe.v1`. | `function.rank1_observable@1`. Signed linear functional in the response basis. In T02 one coordinate and unit probe suffice. |
| ST-R11 | S27. `function.evaluate` with U64_LIST `configuration` in weight order. `S27.response.evaluate.v1` on R07 or R12, `S27.observation.evaluate.v1` on R10. | Vector or scalar respectively. Zero encodes −1, one encodes +1. Exact signed denominator fold then linear read for T02. No derivative or quadratic channel in C01. |
| ST-R12 | S27. R07, `calculus.sensitivity`, `S27.sensitivity.v1`, U64 `axis`. | Derivative response on the original switch domain. Evaluate directly through R11. T05 checks both signs. No further observation construction on a derivative. |
| ST-R13 | S20. `MeshLowRankInput` as `linear.low_rank@1` and vector, `linear.apply`, `S20.low_rank.apply.v1`. | Apply $UV^\top$ without forming the full correction. T06 applies the two left stiffness increments to the original solution. |
| ST-R14 | Host and core. `mesh.vector.entry.v1`, `vector.entry`, U64 `index`. Export the resulting scalar or R11 scalar with `text/canonical`. | No truncation. Read exactly `MeshBlob.size` bytes, release blob in context then release scalar. T02 checks each fraction before a separate numeric comparison. |
| ST-R15 | Host. Exact independent reference, conventional implementation and control measurements. | T02 direct banded factorization and exact certificate, T03–09 and T21–22 physical and analytical checks, T10–20 planned comparisons. |

## Layout and connections

Use `mesh/formats/{arithmetic,matrix,vector,simulation,schur,blocks,structured_numeric}.h`.
Supply signed little-endian base-$2^{32}$ numerator magnitudes with no
high zero limb, zero sign and no limbs for zero, positive denominator
or the documented implicit one. Numeric vectors use `MeshNumericVectorInput`
with null axis array for canonical labels. Check every count before
multiplication or allocation. Keep input buffers alive through import.

- R02 has $n+1$ nondecreasing offsets from 0 through nnz, strictly
  increasing in-range columns per row and no explicit zero. Supply both
  triangles. An independent conventional assembly owns its own positions.
- R06 stores boundary square first then row-major triples
  $A_i,C_i,D_i$ with shapes $k_i^2,k_i\times b,b\times k_i$.
  RHS order is boundary then each interior. A new boundary matrix
  needs a new descriptor. Each solve repeats condensation. The
  application can retain per-region reductions and load-independent
  response columns outside the handle. Count every call and retained copy.
- R07 stores a packed lower triangle, direction and force of length n,
  a weight list of length k and an offset. Check base positive pivots
  and the worst denominator over every sign. T05 uses offset 1 and
  weight 3. The four-bar campaign uses two weights of 3/2 with offset
  1. T02 uses the exact M11 **reduced** base $[1/H]$, direction and
  force $[1]$, offset zero and weights $2^j/512$. The host computes
  H from the original system. It never imports a 1,986-square dense
  S27 matrix or a table of answers. The verification file is read after
  each result is computed. S27 performs all 4,096 changed probe reads.
- R08 requires explicit $A,U,V,C,F,W,x$ in that order with row-major
  sizes $n^2,nr_c,nr_c,r_c^2,n,nr_c,n$. It verifies A nonsingular and
  both base equations. Include dense storage and cubic validation in
  setup. Use on bounded problems. R09 instead needs just the row-major
  correction square and RHS. R13 interleaves factor columns fastest,
  with left and right shapes rows × rank and columns × rank.
- When crossing an API boundary via R14, parse the complete canonical
  integer or rational and re-import in the next required layout. Include
  all materialization. T06 uses the R05 solutions exported from T03
  for W and x. It constructs both corrections and compares the lifted
  R09 answer with R08 and fresh equilibrium. T22 scores and applies
  actual R05 fields. No fused conversion timing is claimed.
- T09 also imports interval R07 and R10 operands with outward bounds and
  `MESH_PRECISION_ENCLOSED`. Require `scalar.interval@1` in the interval
  domain and `mesh_value_get_interval` for both endpoints. Use M10 for
  any host coefficient or recovery enclosure.

**T21 linked calculations.** Read the original-order R05 outputs
through R14. In the port case create R07 directly from the resulting
flexibility, and use R10, R11 and R14 to recover each field. In the
two-span case read the new load solution and both directions this way,
form R08 and separately form R09, read the R09 coefficients and lift.
Compare the R08 and lifted vectors and each component of fresh equilibrium.
The small host adapter parses canonical fractions in full. Each reduced
operand has magnitude of numerator and positive denominator below
$10^8$. Two signed cross-products and their sum fit in 64 bits. These
fixture limits are local. M12 governs arbitrary coefficient widths.

## Reuse and failure

The references retain actual factors, responses and observations.
They do not create a `MeshPlan`. The host session must retain
decomposition maps and validated keys for alternative loads, changes
and queries. Key by exact layout, content, domain, order, width limits,
precision, dependencies and context identity. Host checksums may
accelerate comparison but cannot replace content equality. Discard
a factor on any numeric operator change unless explicitly retaining
that factor as the unchanged base of a proven correction. Recalculate
a load-derived response if the effective load changes. Preserve the
original descriptor for every compatible R06 read. If future graph
execution is introduced, test compatible and stale signatures including
the identical-handle rule on Schur input and charge recompilation.
No compiled-plan performance is claimed here.

In T08 the host scatters link contributions and checks both private
cross entries before looking up the two local responses. A coupled
system drops the split and goes to fresh R03–05 on a nine-entry R02
CSR with order $[2,1,0]$ and RHS $[4,0,0]$. R14 exports all three
entries for comparison with R15 cuts. Removing the link starts a cold
host split. In T22 the host checks the full [A03](architecture.md)
study and ranking keys before reusing scores or applying an edit.
R01 checks the winner for positive gain or searches the screened order
for the named ID. Both successes pass the selected edit through fresh
R03–05 and R14. The independent R15 cuts check B, W and N as well as A.

Validate and log statuses before committing output. In particular
`MESH_GUARANTEE` needs a separate mathematical diagnosis and
`MESH_BUDGET` describes an admission failure. Do not translate either
directly into a physical claim. No implicit fallback. Release values
once, in reverse dependency order where retained, and compare live bytes
with the context entry value. The regression harness exits on unexpected
failure. The library specified by [A02](architecture.md) must unwind
partial calls and continue.

S22 banded systems and S74 inverse certificates are possible alternatives.
Neither is needed for these route claims. No change to Mesh is assumed.
