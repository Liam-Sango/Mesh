# G3 engineering contract

[Product](product.md) · [Operations](operations.md) · [Model](mathematics.md) · [Execution](specialists.md) · [Verification](verification.md)

Everything on this page describes the future application. The fixed
C checks in `reference/` are independent specification witnesses.

## IN-A01 · Boundaries

| Directory | Responsibility |
| --- | --- |
| `include/inference/` | Installed C11 declarations, types, units, statuses, ownership, concurrency and version rules. |
| `include/internal/` | Project-private checked storage, exact arithmetic and backend contracts. |
| `src/core/` | Validated model, variable mapping, edits, decomposition, action log and session lifecycle. |
| `src/conventional/` | Independent enumeration, exact factor-tree propagation and bucket elimination with ordinary reuse. |
| `src/mesh/` | Public imports, checked decomposition, message preparation, regional caching, pinned calls and counters. |
| `src/analysis/` | Evidence, explanations, event and reliability queries, exact sensitivity and comparisons. |
| `src/io/` | Models, scientific output, transactions, state snapshots, graph and SVG encoding. |
| `src/application/` | Thin terminal driver, replay and isolated measurement workers. |
| `configurations/`, `datasets/` | Versioned generators, small original fixtures and expected answers under the project license. |
| `docs/`, `examples/`, `tests/`, `benchmarks/` | Guides, independent consumers, automated checks and experiment recipes. |

Share the immutable job, parser, checked integer primitives, result
schema, file writers and experiment harness. Implement physical factor
indexing, ordering, reductions, messages and update invalidation
independently on the conventional path. Keep the exhaustive oracle
separate. Expose the actual route per observation, including shared
host-only work. No implicit switch of backend.

### Coding and review

Use four-space indentation, braces on function definitions and descriptive
lowercase names with underscores. Public functions begin with `in_`,
public handle types with `In`. Prefix private cross-module helpers with
`in_internal_` and declare them only under `include/internal/`. Keep
file-local helpers static. Install only `include/inference/`. For every
public declaration document each argument, units, permitted ranges and
nulls, returned status, ownership, lifetime, and output state on failure.
Comment the mathematical invariant at each transformation, including
scope and score ordering, signs, exact scaling, exceptional branches,
cache validity and non-obvious bounds. Explain why a check is sufficient.
Require warning-free GCC and Clang builds with
`-std=c11 -Wall -Wextra -Wpedantic -Werror` and MSVC with
`/std:c11 /W4 /WX`. Group `tests/` by module, include separate independent
oracle and public consumer tests, and run the three specification programs
unchanged as regression tests. Keep temporary outputs under the build root.

## IN-A02 · Embedding and lifecycle

Use the `in_` prefix and versioned, size-tagged public views. The
library owns opaque `InModel`, `InSession` and `InSnapshot` handles.
Document the following required contracts including units and limits.

1. `in_model_create` deep-copies axes, labels, tables, owners or order
   hints, scores and events. `in_model_read` consumes a bounded byte
   reader. Reject invalid dimensions, unsorted internal positions after
   canonicalization, bad rational data, malformed CPTs, cycles or
   inconsistent declarations. Provide model inspection and canonical
   writing. Validate the base partition before admitting observations.
2. `in_open` takes an immutable model, explicit `mesh`, `conventional`
   or `enumerate` backend and limits. Retain the model. Initialize a
   private cache, blank evidence and cursor zero. Build and validate
   the selected schedule. Report chosen order, cuts, bags, maximum
   product, planned allocations and actual route.
3. `in_apply` takes one observation, a full replacement evidence set,
   an atomic evidence batch, a clear or a transaction of model changes. Stage a replacement before
   retiring old values. Expose `in_query` for ordered queries and
   `in_compare_candidates` for alternative models. A failed candidate
   must not modify the base job. Support an explicit fresh recomputation
   for verification. `in_report` copies status, counters and progress.
4. Stream synchronous samples with request index, model revision,
   observation version, kind, ordered coordinates, exact fraction,
   unit and status. Borrowed views expire on return. Use signed
   magnitude base-$2^{32}$ limbs and positive reduced denominators.
   Preserve zero as `0/1`. The host may copy, accept or cancel.
5. `in_snapshot` captures a completed action. `in_restore` verifies
   the portable state and constructs a new session on the requested
   backend. `in_reset` returns to the immutable entry model and blank
   evidence. No global cache or shared mutable context. A session is
   serial and non-reentrant. Independent sessions can run separately.
6. `in_close`, `in_snapshot_release` and `in_model_release` accept null.
   Release each owned value once in its creating context. No public
   API returns a Mesh handle, terminates the process, assumes a path
   or requires a terminal.

Return distinct statuses for success, invalid model, invalid operation,
unsupported version, invalid decomposition, incompatible snapshot,
impossible evidence, range, memory, work, time, output, cancellation,
I/O, backend error and mismatch. Return null handles on construction
failure. Distinguish successful delivery of the mathematical `impossible`
result from an execution failure. Check all arithmetic before indexing,
conversion, allocation and counter addition. Test cancellation at action,
region, bucket and output-row boundaries. A failed mutable operation
preserves the previous committed state. On interrupted output report
the delivered prefix and withhold completion. Require transactional sinks
to discard that action. Stage files in a new directory, refuse overwrite
and promote only complete outputs. Exit 0 for completed investigations
including recorded impossible evidence, 2 for invalid input, 3 for
resource refusal or unsupported operation, 4 for mismatch and 5 for
other execution failures.

## IN-A03 · Interchange

Use canonical ASCII, one record per line with single spaces and LF.
Accept CRLF on input. Unsigned decimal counts and positions have no
leading zeros. Rationals use reduced `num/den` with positive denominator,
no redundant signs or negative zero. Identifiers and state labels match
`[A-Za-z][A-Za-z0-9_]{0,62}`. IDs are unique within a kind and state
names within an axis. Counts repeat the next group in place. All
references use external IDs. Declaration order gives tuple order.

```text
INM 1
kind <bayes|factors>
axes <N>
axis <id> <arity> <state...>
tables <M>
table <id> <rank> <axis...> <length>
weights <rational...>
scores <S>
score <id> <unit> <terms>
term <table-id> <integer...>
events <E>
event <id> <all|complement> <tests>
test <axis> <count> <state...>
end
```

Each `table` has one following `weights` line with the exact product
length. In Bayesian input the last axis is the child, all others
are parents. Require one child table per axis and each parent-row
sum one. General factors may be scalar. Each score term has one signed
64-bit integer per table cell, at most one term per table per score.
Absent terms are zero. An event intersects nonempty sets of states
on distinct axes, then optionally takes the complement. Empty
intersection denotes the entire sample space. Reject duplicate IDs, repeated axis names within a scope or parent
list, repeated labels in a state list or test, trailing records, missing
values and dangling names. Repeated coefficient values are legal. Allow a named
event only once. File order is independent of generated order hints.

Support 64-bit platforms. Require at least one axis and one table.
Ceilings are 65,536 axes, 65,536 states per
axis, 262,144 tables, $2^{26}$ entries per input table and $2^{28}$
total entries. Allow up to 64 scores, 4,096 events, 4,096 candidate
models and $2^{20}$ actions per session. Cap individual input numbers
at 4,096 bits, intermediate integers at $2^{20}$ bits and source
files at 256 MiB each. Record machine limits and enforce lower worker,
context and output budgets as applicable. Never require $P(\Omega)$
to fit a machine integer to accept a compact model. Count logical
assignments with checked arbitrary-width integers or an exact product
of arities. Bound a requested table separately.

### Session commands

```text
observe <axis> <state>
likelihood <axis> <rational...>
retract <axis>
batch <patch|set> <count>
clear
mass
joint <axis...>
event <id>
score <id>
explain
model <path>
compare <event-id> <candidate-list-path>
render <path> [axes <count> <axis...>] [candidates <event-id> <candidate-list-path>]
save <path>
quit
```

One command per line except for `batch`. Its header is followed by
exactly `count` lines of `observe`, `likelihood` or, for `patch` only,
`retract`. An axis may appear at most once. Validate the entire block
against the same model before committing. A patch preserves omitted
slots. A set clears every omitted slot. `clear` equals `batch set 0`.
Compute the dirty set from **all** slot differences against the previous
canonical state, including cleared slots. Invalidate their union once.
Expose no intermediate observation or cache. If any line or resource
check fails, commit nothing. Otherwise append one replay action, advance
the cursor once and increment the evidence revision once if the final
slots changed. An impossible set is a valid committed observation.
Return a single post-commit mass and status. Use the same semantics
for the API array and interactive command.

A likelihood has one entry per state.
`joint` permits an empty list or any ordered list of distinct axes.
A repeated identical edit is idempotent. Retracting an absent slot
succeeds unchanged. `model` replaces the entire model atomically,
allowing additions, deletions and rewiring. Retain evidence by ID and
state labels, rejecting incompatible changes. Hard evidence must
still name an existing state. For a soft vector require the same
state set and reorder by label. Reject incompatible live references.
Follow the [M05 algorithm](mathematics.md) for each retained vector.
Treat the validated positive base mass as part of the model revision.
The `mass` response includes the base and active masses, evidence type
and exact active-to-base ratio, including zero for impossible evidence.
See [T24](verification.md) for the checked migration and rollback.
The embedding edit API must also build revised models from individual
edits in a single transaction.

A candidate list starts with `INC 1` and `candidates <count>` followed
by `candidate <id> <positive-cost> <model-path>` lines and `end`.
Use exact rational costs in one declared budget unit per comparison.
Require the same event definition and evidence semantics by label.
Compute each candidate from the unmodified base. The report contains
both risks and evidence masses, differences, differences per unit cost,
validity, and separate rankings for both metrics. Compare ASCII IDs
ascending on ties. Failed or undefined rows have no numeric rank.

Paths are relative single tokens within explicit input or output
roots. Record imported bytes under stable local names for replay.
Use `INS 1` for checkpoints. Write `cursor <actions> <model-revision>
<evidence-revision>`, the original and current canonical INM blocks in
that order, `active <count>`, one `observe` or `likelihood` for each
active slot in declaration order and `end`. Never restore a cache,
pointer or handle from a file. Check counts, limits, compatibility and
mass again. Increment revisions on actual changes only. The cursor
counts completed commands excluding `quit`, including a successful
`save` itself. Record rejected commands in the diagnostic log only.
Save is allowed at zero evidence mass. The checkpoint holds the
current state and cursor. Prior commands and candidate inputs belong
to the replay bundle. Resume into a new output root starting after
that cursor. Replay bundles retain the original model,
the normalized input commands and every referenced input in order.

## IN-A04 · Output and graph

Write `model.inm`, `actions.txt`, `results.jsonl`, `answers.jsonl` and
a final `state.ins`. For each answer record schema `inference/1`,
action sequence number, model and evidence revisions, request ID,
kind, status, axis IDs and state indices, exact rational value or
null with reason, unit and backend. Include the model and evidence
masses. Explanations include the entire tuple, original weight and
posterior. Stream joint rows with last requested axis varying fastest.
Commit a summary with row count. Keep exact fractions as strings.
Qualify any optional decimal preview with its rounding method.
Normalized probabilities and ranks must never depend on preview text.

The `render` command produces an SVG and a sibling JSON graph. Use
stable declaration-order nodes, directed parent edges for Bayesian
networks and bipartite factor-to-axis incidence for factor models.
List node IDs, state labels, evidence and all singleton posterior rows,
edge endpoints, explicitly requested comparisons and a separate diagnostic
layer for the most recent cache invalidation. After restore mark a
full rebuild. This diagnostic can differ between backends. The graph,
observations and scientific labels must agree. Mark impossible results visibly with no invented value.
Provide a legend, escaped text, deterministic ordering and a bounded
view box. No external resources. For large networks allow explicit
subgraph selection with cut edges marked. Keep inference on the full
job. Select nodes by the optional `axes` clause. Include incident
factor nodes and mark omitted neighbors. A `candidates` clause reads
and evaluates its own comparison inputs as in `compare`. Without it
there is no comparison overlay. Count posterior calls and file generation in any measured render.

## IN-A05 · Delivery

Target C11 and 64-bit Linux GCC and Clang, macOS Apple Clang and Windows
MSVC. Use the standard runtime, platform measurement APIs, installed
Mesh 1.0.0 and project-local checked integer helpers. Exact wider
arithmetic is mandatory on both backends. No external data, network,
visualization tool or Lean runtime at application build or use time.
Ship the MIT license and dependency notices. New dependencies require
review and approval.

Provide static and shared libraries, `Inference::inference`, installed
headers, the driver and tests. CMake 3.20+ defaults to
`find_package(Mesh 1 CONFIG REQUIRED)`. Explicit
`-DINFERENCE_USE_CHECKOUT=ON` may use the checkout's public `Mesh::mesh`
target without enabling other Mesh projects. POSIX GNU Make uses
pkg-config module `mesh`. Keep generated files out of source directories.

Planned checks from the project directory, repeated with shared linkage
and both CMake modes, include the following commands.

```sh
cmake -S . -B build/app -DCMAKE_BUILD_TYPE=Release
cmake --build build/app --config Release
ctest --test-dir build/app -C Release
cmake --install build/app --config Release --prefix "$PWD/build/install"
make check
make install PREFIX="$PWD/build/make-install"
inference compare --case quick
```

Use the installed executable on `PATH`. Copy this directory alone to a
clean location and repeat against a separate installation with
`CMAKE_PREFIX_PATH` or `PKG_CONFIG_PATH`. Independently build a small
consumer outside both source trees. Verify resolved headers, libraries,
runtime paths and data dependencies. Normal Mesh builds must be unchanged.
