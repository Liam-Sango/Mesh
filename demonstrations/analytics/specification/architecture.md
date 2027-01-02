# Application engineering contract

This is the handoff design. Only [reference programs](../reference/) and
[Lean files](../formal/) exist today. Preserve the complete workflows
in [product](product.md). Do not require an application inside Mesh.

## Module boundaries

| Location | Responsibility |
| --- | --- |
| `include/analytics/` | Public `an_` opaque handles, status, typed columns, immutable query nodes, budgets and result readers. Document units, nullability, lifetime, errors and thread policy at declarations. |
| `src/core/` | Schema and type checks, query construction, versioned store, directory, invalidation, admission and commit. Private headers stay with their owners. |
| `src/conventional/` | Row iterator, independent column kernels, conventional indexes and grouping. No dependency on Mesh backend helpers. |
| `src/mesh/` | Public Mesh adapters, expression and matrix generation, plan binding, route inspection and exact readout. One serial context per session. |
| `src/io/` | CSV, versioned snapshots, JSON exports and replay manifests. No mandatory terminal or file access for the library. |
| `src/application/` | Thin `mesh-analytics` entry point handling options, display and exit codes. |
| `tests/`, `benchmarks/`, `examples/` | Regression fixtures, application comparisons and independent C consumer. Isolate the external DuckDB comparison here. |
| `configurations/`, `datasets/`, `docs/` | Named manifests, licensed inputs, tutorials, troubleshooting, API reference and reproduction instructions. |

Use C11, four spaces, project-prefixed symbols and include guards, private
static helpers, warning-clean GCC and Clang with the reference flags.
Document why each non-obvious invariant, unit conversion, bound and stale
condition matters. Keep test aborts and mutable globals out of the library.

## Embedding protocol

1. `an_open` creates a session from a copied configuration with backend,
   per-phase limits, allocator and optional cancellation callback. One
   writer, serial calls, no reentrancy. Independent sessions share no state.
2. `an_load` or `an_restore` consumes caller-borrowed input spans or a
   reader callback. Copy accepted data. Return a new table or leave the
   destination unchanged. `an_read` returns a copied row and ID status.
3. `an_prepare` copies a typed tree with schema-bound column indices and
   parameter slots. Apply WHERE, optional equijoin, projected expressions,
   grouping and aggregate, HAVING, result projection, optional DISTINCT,
   complete ordering then LIMIT. Join inputs may themselves be typed
   results. Retain required fields through all dependent operators.
   Bind the named SC and retail reports to their specified ordered stages.
   Reject cyclic references and unknown columns or units before allocation
   of execution buffers. Share deterministic subexpressions by structural
   equality including unit, null policy, dependencies and snapshot.
4. `an_run` binds typed parameters and returns an owned immutable result
   plus diagnostics. `an_explain` shows the logical query, dependencies,
   selected plan and reasons for every rebuild. `an_result_row` borrows
   a typed row until result release. Stream large outputs to a caller
   sink using begin, write, commit and abort callbacks. A private sink
   buffer remains uncommitted until all checks succeed.
5. `an_edit` stages the new slot, dictionary delta, summary delta and
   invalidations. Publish atomically after range, ownership, allocation
   and budget checks. Apply one correction per transaction. On a
   non-additive dependency invalidate and recompute on demand. Old
   results stay immutable. New queries see the new generation only.
6. `an_save` and `an_export` write through a transactional sink. A file
   sink writes a sibling temporary and renames only after a successful
   flush and close. Support fresh destinations by default. Release data
   with matching `an_*_release` functions. Close refuses live children.
   On an error release every temporary, clear pending handles and allow
   retry. Never invalidate an unrelated borrowed result.

Return OK or a typed INVALID, RANGE, UNSUPPORTED, NOT_FOUND, DELETED,
STALE, BUDGET, NOMEM, IO, CANCELLED, BUSY or BACKEND status with phase,
row/field or node, native status where relevant and a bounded message.
Check cancellation between input blocks, edits, query groups and outputs.
Mesh calls are synchronous. On `MESH_STALE_PLAN` invalidate and retry with
one fresh plan if admitted. Report both attempts. Stop on a second error.
No silent backend substitution. Protect multiplication, addition, offset
and alignment of all sizes. Preflight aggregate and join fanout bounds
including transient copies before a call. The C checks in this package
use fixed admitted inputs. Production must reject invalid lengths,
embedded NULs and truncated records before invoking these calculations.

## Data and identity

Use signed 64-bit exact numeric fields, explicit null tags, nonnegative
category codes and unsigned 64-bit insertion slots. Check index conversion
to `size_t`. Day zero means 2025-01-01, a day is a civil date offset.
Price uses exactly two ASCII fractional digits for major units or integer
cents in an explicitly named cents column. No whitespace, exponent,
implicit conversion, thousands separator or inferred missing code.
Boolean is 0 or 1. Empty fields mean NULL only where permitted.
Defaults for the bounded sales profile are ±1,000,000 after scaling.
The fixture uses a reserved integer outside this range for NULL.
Application codes use a separate tag and do not reserve an ordinary value.

CSV is ASCII numeric, comma-delimited, LF terminated, one optional pair
of double quotes enclosing a field. Require the exact header and field
count. Reject extra or nested quotes. Quoted empty is also NULL. The
bounded reference accepts short lines up to 127 bytes including LF.
The application limit is 4,096 bytes including LF. User schemas name a
subset of the supported types, prescribed scale and nullable columns.

| Profile | Columns and constraints |
| --- | --- |
| sales | `key,units,price,active,day`. Optional category, required signed units, optional money, optional Boolean, required day. |
| retail | `day,region,category,item,qty,cents,bps,band`. M04 dimensions and integer units. Require discount plus adjustment within [0,10000]. Actual CSV uses explicit IDs by position. Generator shortcut only for the complete certified sequence. |
| activity | `project,lines`. Nonnegative code 0–6 and count. |
| scenarios | `units,cost,weight,copies,mask`. Optional first two values, positive exposure and copies, mask 0–3. Apply SC1–6 bounds or validate extended bounds. |
| dimension | `key,value` with nullable category and integer value. Keep a separate presence bit for the outer extension. |

`AN1` is the reference snapshot for sales, a line `AN1,slots,age`
then exactly that many canonical rows or `#` tombstones with no header
or trailing data. The fixture limits slots to 512 and age to 999,999,999.
Restore validates counts and age first and builds a new store before
publication. A cache token belongs to the live store, its current
incarnation and edit age. Advance the incarnation after successful
restore, rejecting exhaustion. Never reuse tokens after store teardown. For the product use `AN2,profile,slots,version` followed
by the typed header and one record per slot in the same canonical grammar.
Store custom column types, scales and nullability in an additional
schema line for the custom profile. No raw C structs or Mesh handles.
Reject unrecognized versions. Allocate fresh non-recycled internal
identities on each restore and mutation. Retain the next slot index.
Version exhaustion requires an explicit range error.

Keep unreduced exact output pairs separate from query keys. Follow
[M14–15](mathematics.md) for checked same-unit comparisons. Preserve
both the selected present count and sum in each cached taxable basis.
Invalidate the complete pair together with the token.

CSV results use ordered named columns, empty for NULL, integer cents
where labeled and separate numerator/denominator columns for ratios.
JSON uses decimal strings for exact integers, pairs of such strings for
ratios, JSON null and Boolean literals, arrays for ordered rows and a
typed column header. The two-value JSON reference tests the ordered
value array. The application adds [run metadata](verification.md).

## Build and distribution after approval

Target 64-bit Linux with GCC 15 and Clang 21. Require Make with
pkg-config or CMake ≥3.21, Mesh 1.0.0 MIT with all built-ins and libm.
Test static and shared link paths. No mandatory DuckDB, Python, Lean,
network access or extra library dependency for consumers. Include
[MIT terms](../LICENSE) and input provenance. Keep proof tools separate.

* Checkout mode is opt-in from this project. Planned `cmake -S . -B build/app -DAN_MESH_SOURCE=../..` uses the public checkout target with upstream tests and tools off. Build with `cmake --build build/app`, then `ctest --test-dir build/app`. Make may use the checkout's staged installation via `make MESH_PREFIX=/absolute/stage test`.
* Standalone mode uses just this directory and an installed prefix.
  Planned `cmake -S . -B build/app -DCMAKE_PREFIX_PATH=/absolute/prefix`
  resolves `find_package(Mesh 1 CONFIG REQUIRED)` and `Mesh::mesh`.
  Repeat build and tests, or `make test` with `PKG_CONFIG_PATH` set to
  the install. Both supply `mesh-analytics demo`. Inspect include, runtime,
  data and link paths in a clean unrelated directory.
* Embedded mode installs `Analytics::analytics` and `analytics.pc`,
  private backend dependencies propagated as required for static links.
  Build the consumer independently by CMake and with
  `cc -std=c11 consumer.c $(pkg-config --cflags --libs analytics) -o consumer`.
  Run twice with a different input and one recoverable failure, without
  linking the command entry point. Include usage examples for each mode.
