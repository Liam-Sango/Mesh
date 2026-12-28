# V2 planner work and capacity composition

This argument covers the shared planner for all 394 enrolled built-in IDs in
`include/internal/registry/work_v2.h`, including the three
core registrations, legacy routes, native modules, conversions and selected
fusions. It also gives the condition an extension must meet to use the same
composition. The result is conditional on route-local proofs. Enrollment,
a successful probe and finite arithmetic each establish a different fact.
None certifies that a route prices all its events.

## Sequential composition

For a phase let `D` bound total consumption and `U` bound the starting
balance sufficient for every gate in that phase. Both bounds must cover
successful paths and prefixes that fail for a reason other than work.
At each gate, a direct debit of `h`, a child reservation of `h` or a
read-only admission test against `h` requires that much free capacity in the
current scope. A child reservation does not consume `h`. Closing the child
returns its unused balance to its immediate parent. The precondition for
delegation and the debit rules give the child exclusive control of its
balance. See `src/api/work_ledger.c`.

For one observed sequence in a given scope let `c_i` be consumption in that
scope and completed descendants before gate `i`, and `h_i` its required
capacity. The scope starts with no open child. Its required initial balance
is `max_i(c_i + h_i)`, with a zero maximum for an empty sequence. This assumes
each admitted child fits its own balance and closes on all paths. Necessity
follows from the gate checks. Sufficiency follows by induction because each
completed child reduces its parent's balance by its actual consumption.
A fixed-stream replay also needs unchanged route, operands, policy and
non-work conditions. A replay cannot supply the supremum over unseen inputs
or a missing debit.

For sequential phases `1..m`, sufficient bounds are
`D_seq = sum_j D_j` and
`U_seq = max_j(sum_(k<j) D_k + U_j)`. A simpler common bound is
`sum_j B_j` where every `B_j >= max(D_j, U_j)`. Starting with that sum,
each phase sees at least the sum of its own and the remaining allowances.
This permits a failing phase to consume its prefix and still close its
children without further admission. The proof does not hold across a
reservation that escapes the phase or a cleanup loop that needs a new debit
after the balance has failed.

## What a route must supply

For every admitted request and compatible operand, a route's declared work
must be at least the common bound for its runtime reprobe and dispatch in
sequence. Include the route body, internal reprobes and dispatch scans,
child reservations, numeric helpers, output construction and any emission
within the route. Exclude the planner's separate one-unit entry gates.
For probing at compile time the candidate debit covers entry and the
callback has its own pricing obligation, including rejected probes. In
particular, treating a reservation as a prepaid amount does not establish
coverage of an unmetered algorithm.

The route must supply a live-byte envelope including the newly retained
result, scratch and any recursive call or alias that extends the lifetime of
otherwise releasable storage. The bound is incremental to storage already
live upon entry. Runtime shape checks must preserve every premise needed by
the local proof, either by binding the original value or by checking adequate
bounds. See `src/planner/routes.c`,
`src/planner/signatures.c` and
`src/planner/validation.c`.

The dispatch cases share the same composition and differ in their local
proof obligations.

| Dispatch path | What the route bound must include |
| --- | --- |
| Module-less built-in | Work in the selected legacy probe and run path or the facade bridge to a core algorithm, including work delegated to core. The standalone core interface has its own contract. |
| Native module | The selected probe and run paths, including any second probe inside the runner. A non-null `probe_metered` pointer selects the v2 entry point and does not certify the individual branch. |
| S49 field adapter | The adapter and the underlying tensor operation, including nested reprobe and run dispatch. `mesh_plan_probe_route` applies `mesh_field_v2_bound` to the returned estimate. |
| Explicit or automatic conversion | The same contract as an ordinary route, with the conversion request and metadata of the current intermediate. |
| Selected fusion | The registration that runs after rewriting the requests and dependencies. An elided producer supplies neither its result nor an allowance. A shared normalizer that remains live has its own allowance. |
| V2 extension | If `p` is the declared probe allowance, `q` the envelope work, and `b = max(1, payload_upper)`, the returned work is `p + q + 2 + byte(b) + byte(sizeof(MeshValue))`. The runtime probe spends at most `p`. Execution reserves the remainder and delegates `q` after the two allocation attempts and initialization. The body allowance covers the callback-entry units, execution, validation, scratch bookkeeping and prepaid reclamation. This depends on the extension's declarations and cooperation. |

The extension derivation follows `begin_probe`, `finish_probe` and
`execute` in `src/registry/extension.c`. An opaque
probe's declared fixed price is charged before invocation. A metered probe
draws against its writer allowance directly and a failed writer debit is
sticky. Neither mechanism measures host code that bypasses the callback
contract.

## Runtime overhead

Let `N` be the plan's node count, `I` its input slots, `O` its output
positions, `K` its used operation nodes, `E_edges` the number of their
operand positions and `S` the number of their automatic conversion steps.
Count repeated inputs and outputs by position. Then `I + K <= N` and
`E_edges <= 3*K`. Let `G` be the number of axis groups validated across
all signatures. Each such group is charged one unit and its saved record
contributes `sizeof(MeshAxisGroup)` to `signature_work`. Source-bound
inputs instead use retained identity. Define:

- `byte(x) = ceil(x/4)`, `X = N*sizeof(MeshValue *)`,
  `Y = N*sizeof(size_t)`, `Z = O*sizeof(MeshValue *)`.
- `T` is the planner's interval allowance. With tolerance enabled,
  `mesh_plan_overhead` adds `64` times the tuple visit count or interval
  vector entry count for each root. Other roots and disabled tolerance
  contribute zero.

The following totals bound the explicit planner debits in a run. A failed
run can stop earlier. This table assumes value destruction and cleanup
beneath a release are settled by the corresponding local contract.

| Runtime phase | Units |
| --- | --- |
| Entry and signatures | `1 + I + G` |
| Staging allocations and initialization | `3 + byte(X) + byte(Y) + byte(Z) + N + O` |
| Output use counts and first node scan | `O + N + E_edges` |
| Execution node scan, argument collection and last uses | `N + 2*E_edges` |
| Per-node form inputs and enter reprobes and dispatches | `E_edges + 2*K + 2*S` |
| Output validation and publication | `O + V + byte(Z)` |

Here `V` bounds the tolerance walker debits. For a tuple, the planned
visit counter caps the recursion. For an interval vector of length `l`,
it caps the walker at `1 + l`. Every remaining root uses at most one
walker debit. Thus `V <= T + O`, with no visits on a policy without
tolerance. Duplicate output positions are validated individually. The
initial `N + O` staging debit provides for the two array cleanup scans.
Publication precharges the pointer copy and performs zero-work admission
before writing caller slots. See `src/planner/execute.c`
and `src/api/native.c`.

On supported targets with pointer size at most eight bytes,
`byte(Z) <= 2*O`. The three initialization byte prices add at most
`byte(X+Y+Z) + 2` by ceiling subadditivity.
Also `3*N + 4*E_edges + 2*K + I <= 17*N`. Substituting gives a
bound of `6 + 17*N + 6*O + byte(X+Y+Z) + G + T + 2*S`.
The implemented overhead is
`8 + 20*N + 6*O + byte(X+Y+Z) + signature_work + T + 2*S`,
which dominates this debit bound. The live overhead is `X+Y+Z`.
The initial guaranteed reservation is a capacity gate and does not add
a new unit to the consumption bound.

## Plan admission and reuse

For each node, sum the selected kernel's bound and each selected automatic
conversion bound. A chain retains its old conversion value until the next
one is built. Completed conversions of earlier operands remain live through
dispatch. Summing conversion and kernel live envelopes gives room for these
overlaps, provided each result's retained envelope includes storage it keeps
alive. Unlike work, independent node envelopes need not be summed over the
whole run for memory. Add a node's live envelope to the still-live previously
computed intermediates, take the maximum, and add the staging arrays. Keep
requested roots until publication and count duplicate uses when determining
last-use release. Input residency is already charged to the context.
See `src/planner/frontier.c` and
`src/planner/compile.c`.

The guaranteed path reserves `p->work` before signature validation. For
valid local contracts, adding the implemented overhead and all used node
work envelopes bounds both starting capacity and consumption by sequential
composition. Route reprobes check compatibility before dispatch. In
particular conversion prefix bounds and the combined actual node bound
must fit their stored envelopes. The reprobe itself executes before that
comparison. Its cost must fit for every input allowed by the bound, even
when the actual probe eventually returns incompatible. Rechecking a
reported bound after paying for the reprobe cannot establish this premise.

Incremental execution starts without the plan-wide reservation. Direct
positive debits while running act as one-step reservations. Indivisible
kernel scopes and read-only admission checks may still need far more
starting capacity than their eventual consumption. A phase that reserves
a valid finite bound is safe under exactly the same child-scope proof.
Unknown whole-route work does not prove that finite steps exist. This must
be established for each split implementation. Incremental aggregation
keeps an overflow flag for a nonrepresentable sum, or for a metered native
probe using `SIZE_MAX` as its unknown marker. A representable sum equal
to `SIZE_MAX` and a fixed extension declaration of that size retain their
ordinary integer meaning. An unrepresentable live envelope fails under
either policy. See `include/internal/planner/steps.h` and
`include/internal/planner/plan.h`.

The run proof begins after graph construction and compilation. For one
outer call, compose graph construction, compilation and execution as
separate phases. For plan reuse each run checks context, registry generation
and input signatures and consumes fresh work. If earlier phases consumed
`D_prefix` and a later guaranteed run needs `U_run`, its work requirement
measured at entry is at most `U_outer = max(U_prefix, D_prefix + U_run)`,
where U_prefix includes the prefix's own peak capacity. Explanation,
exports and later oracle calls have their own resource boundaries.
The current explanation prints the same aggregate for `D` and `U`.
That is a common envelope field, with no independent proof or exact minimum
implied. Separate live, structural, output and precision checks can still
refuse a run.

## Search bounds and remaining gaps

For one v2 request copy let `a` be its attribute count, and let `L_s`
be the length including the terminator for each copied string (operation,
keys and string values). Each costs `2 + 2*byte(L_s)` for scanning,
allocation, the stored size and copying. A nonempty attribute array adds
`1 + 2*a + byte(a*sizeof(MeshAttr))` for allocation, initialization,
visiting and prepaid release. A nonempty word list of length `l` adds
`1 + byte(l*sizeof(uint64_t))`. The duplicate-key search bills at most
`2*byte(4097)*a*(a-1)/2` since every copied key is limited to 4096 bytes
before its terminator. Add one for request entry. An invalid input can stop
at a prefix of these gates. A missing terminator costs at most
`byte(4097)` for the scan itself. These are explicit request-copy debits,
including each copy of a fused request, not prices for later probes of
the copied attributes. See `src/planner/request.c`.

The search has a finite structural envelope independent of a successful
fixture path. For unpinned compilation, both variants share the probe
counter. There are at most two compilation variants and at most
`2*N*F` route searches per frontier variant, where
`F = min(max_plan_states, max_plan_candidates)` and the additional search
per state comes from shared fusion. The single-state path has at most
`N` route searches per variant. Each search enumerates at most two passes
over its indexed candidate range plus the registered extensions. Pins use
the single-state path and direct pass only. For unpinned search the candidate cap counts charged
probe positions, including conversion probes, but does not count all
candidate slot visits, table construction, comparisons or cleanup.

For a conversion table of `C` eligible entries put
`d = min(C, max_conversion_depth, MAX_CONVERSION_STEPS)`. For one operand,
a conservative bound on recursion entries before advancing to the next
operand is `J = sum_(l=1..d) sum_(j=0..l-1) C^j`. At a depth target
`l`, the loop can branch at most `C` times from each prefix and does not
recurse at the final step. The completed choices are bounded by
`P = max(1, sum_(l=1..d) C^l)`. With three operands, at most
`J*(1+P+P^2)` recursion entries and `P^3` complete operand choices
are possible per route. Each entry charges at most
`ceil(log2(C+1)) + C*(1+d)` units for source range search, table visits
and cycle checks, excluding probe entry and tail copying. Each successful
probe can trigger at most one tail allocation and copy; its tail is bounded
by `sizeof(ConversionTail) + d*sizeof(route_pointer)`. Loading the table
scans the built-in conversion range and extensions twice, with at most
`C*(C-1)/2` charged insertion comparisons. A built-in enrollment lookup
costs at most `63` units because at most nine visited keys each cost six
units plus at most one right edge. These formulas are mathematical ceilings.
Deriving them does not require their values to fit a machine word.
See `src/planner/routes.c` and
`src/registry/modules.c`.

Frontier scoring before a candidate comparison charges at most
`3*N + 6*N + O` for its three scans, edge walks and output positions.
It tests at most `F` prior states, each with at most `N` node visits
and `3*N` conversion-record visits. A winning replacement charges
`byte(N*sizeof(Node)) + 2*N` or less for copying and path ownership.
In single-state compilation the nested last-use scans can take
`N^3*(1+3)` visited nodes and edges, plus `N^2` prefix visits.
Request copies have additional size-dependent prices. These structural
counts alone cannot close compile-time tariff coverage.

- In `src/planner/frontier.c`, `state_better` walks two
  prefixes to predict work and can then compare their entire sequences
  of route and conversion IDs. Calls from the ranking loops do not have a
  dedicated debit for those walks. `same_frontier` charges a node visit
  before comparing route sequences of variable length. A full comparison
  can inspect every step for all three operands. A charged outer visit
  does not independently pay for each nested visit.
- In `src/specialists/discrete/s33_factor_graph.c`,
  `graph_probe_v2` discards the context and calls `graph_bound`. It
  invokes the unmetered `mesh_native_attr` search before checking the
  attribute count. A structurally valid request with extra distinct keys
  and no matching `input` key forces a scan of its entire attribute
  array even when the route then rejects it. The planner's one-unit probe
  entry is independent of that length. Request copying bears a separate
  charge and does not describe a tariff for this repeated scan.
- Frontier admission sets aside the final node, output and overhead
  visits and the run admission amount. Copying a selected fused request
  afterward can incur variable charges excluded from that pending
  allowance. Final compile admission checks the remaining budget again,
  so a state passing the frontier test can still be refused. Likewise a
  search truncated by candidate or state limits does not establish that
  every omitted route was infeasible.
- The generic intermediate metadata check compares selected certified
  fields and does not compare the entire layout for native results. For
  example it does not itself compare native vector length. Route-local
  output invariants and downstream probe assumptions remain necessary.
  The aggregate recheck detects some discrepancies but cannot prove
  event coverage or a safe bound for work already done.
- Planner release loops, value destructors, aggregate kernel prices and
  extension host callbacks require independent evidence that cleanup is
  prepaid and that unmetered work is covered by a reviewed tariff.
  A bounded loop and a matching debit on a fixture do not establish that
  correspondence for every branch.

The shared arithmetic therefore gives a sufficient way to compose reviewed
contracts across the full registry. The current evidence does not establish
a complete worst-case guarantee across all registrations or all paths of
compilation, reuse and cleanup.
