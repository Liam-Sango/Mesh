# G3 public Mesh execution

[Model](mathematics.md) · [Operations](operations.md) · [C reference](../reference/public.c) · [Evidence](record.md)

Use installed Mesh 1.0.0 with built-ins and default v1 accounting. All
witnesses use the stable public C interface, one serial context and
the default exact policy. No private headers, registration substitutions,
planned graphs or speculative APIs. Each listed kernel is called via
`mesh_call_specialist` with the **full registration ID**, a single
operand, the operation string shown and no attributes except where
specified. Imports use `mesh_value_import`. Validate every returned
format, domain and exact precision via `mesh_value_describe`.

## Route map

| ID | Input and operation | Output and use |
| --- | --- | --- |
| IN-R01 | Host. Original ID order, domains, mechanisms and observations. Validate M01–03 and choose factor owners, bags and separators. | Exact ordered local rows, scope permutations, size and validity certificate. Fixed witnesses supply these directly. |
| IN-R02 | `MeshInferenceInput` via `inference.input@1` with domain Q. | `inference.input@1` for R03. Use direct axis arrays even beyond 63 variables. |
| IN-R03 | `S51.inference.validate.v1`, `inference.validate` on R02. | `inference.tree@1`, Q. The checked tree feeds R04, R05 or R09. |
| IN-R04 | `S51.inference.bag.v1`, `inference.bag` on R03, U64 `bag`. | `vector.u64@1` in NAT. Export `array/row-major-u64`. Width, largest product, bag product, separator product, shared count and shared positions. The C witness checks the root record length, maximum and empty separator. |
| IN-R05 | `S52.inference.prepare.v1`, `inference.prepare` on R03 with empty cutset. | `inference.messages@1`, Q. Retain both directions and full unnormalized bag tables for this exact input. |
| IN-R06 | `S52.inference.total.v1`, `inference.total` on R05. | `scalar.rational@1` mass. Positive base mass is required. Evidence mass may be zero. |
| IN-R07 | `S52.inference.marginal.v1`, `inference.marginal` on R05, U64 `bag` and `length` equal to the complete bag product. | `vector.number@1`, Q, last axis fastest. Use R11 and reduce unwanted coordinates before dividing by R06. |
| IN-R08 | `S54.inference.statistics.v1`, `inference.statistics` and `S54.inference.normalize.v1`, `inference.normalize` on R05 with scores. | Q `vector.number@1` of mass plus weighted sums, or means only. Expect `MESH_INVALID` for attempted zero-mass normalization. Translate known zero mass to `impossible` before a production normalization request. |
| IN-R09 | `S53.inference.condition.v1`, `inference.condition` on R03, cutset positions retained in factors and excluded from bags. | `scalar.rational@1` total over all cutset assignments. For events repeat on the masked model. |
| IN-R10 | `MeshFactorGraphInput` via `factor.graph@1` in Q, then `S33.factor_graph.sum.v1`, `function.sum`. | Q `scalar.rational@1` after eliminating all positions. Optional alternate reduction and independent route cross-check for at most 63 axes. |
| IN-R11 | `mesh.vector.entry.v1`, `vector.entry` on R07 or R08 with U64 `index`. Export the resulting `scalar.rational@1` or R06, R09, R10 via `text/canonical`. | Exact integer or reduced fraction bytes. Consume exactly the blob size, release it and the temporary scalar. |
| IN-R12 | Host. M05, read R07 entries for an explicitly isolated region with its boundary retained. | Keyed, unnormalized conditional tables. Join unaffected regions with new R05–07 results and the original boundary factors. Recompute the root and any affected outgoing tables. |
| IN-R13 | Host. M06 rational max-product and first-optimum recovery using the same scopes and evidence. | Assignment in original order and recomputed weight. [Prefix recovery](../reference/recovery.c) supports arbitrary validated small trees. Verify the chosen tuple through R06. See O09 for limits and tie order. |
| IN-R14 | Host. M02, M07. Exact event arithmetic, candidate editing, reports, graph rendering, replay and checkpoints. | Same ordered user observations on both backends. Full interactive and file behavior awaits implementation. |
| IN-R15 | Independent C reference or conventional solver. Full enumeration on small models, direct tree passes or bucket elimination at scale. | Exact checks independent of the Mesh tree, including the original local rows and externally stated answers. |

## Descriptor and memory contract

Include `mesh/formats/inference.h` and the arithmetic and structured
discrete types it exposes. `MeshInferenceInput` carries domain, axis
count, unique U64 IDs, positive arities, bag count and array, factor
count and array, cutset count and positions, then statistic count.
Positions are zero-based indices, distinct from external labels.
Use strictly increasing scope positions. Root 0 names itself as parent,
other parents precede children. A `MeshInferenceBag` holds parent, count
and positions. Assign every `MeshInferenceFactor` one owner and supply
its scope length and positions, entry count, values and optional consecutive
signed 64-bit scores per entry. Scores require Q. An additive component
must appear once per intended contribution. Native inputs store the whole
table even for deterministic zeros. For R10 use one bit per position in
each `MeshFactorInput`, the same arities and coordinate order, and a
permutation of all axes. Its elimination order is independent of the bags.

Use nonnegative `MeshNumberInput` numerators, positive denominators,
canonical little-endian base-$2^{32}$ magnitude limbs and sign zero
with no limbs for zero. The fixed inputs fit one numerator and one
denominator limb each. R11 checks wide results as complete strings.
The two-observation feeder fixture converts probabilities to
multiples of $1/8192$. That denominator clears the conditioned feeder
row and both observed drop rows. Verify divisibility and range before
the conversion. Silent branches contribute one. The final denominator
$64\cdot8192^2=2^{32}$ and all nonnegative partial sums fit `uint64_t`.
The four-variable feeder MPE products are bounded by $2048\cdot16^2$.
In [investigation.c](../reference/investigation.c), the full diamond
has denominator 64. The single-path variant has denominator 16. The
right-hand region uses deterministic integers. The inventory table uses
12. `units` checks canonical form and divisibility on these bounded
nonnegative R11 exports. `recovery.c` requires one common denominator per
factor, at most eight axes and bags, 64 cells per bag, with products and
numerators at most 65,536. Scalar multiplication is checked before narrowing.
All signed candidate comparisons fit a signed 32-bit long since the
largest absolute cross product is at most $64^4\cdot3$.
Use checked general rational arithmetic in the application.

[T24](../reference/migration.c) keeps the state names and soft slot
in R01 host data. Only the stable axis ID and positional arrays enter
R02. `edit` builds the likelihood in destination order before R03–05.
`prepare_session` reads the unobserved R06 total via R11 and releases
that preparation. The active R05 handle remains immutable. `report`
reads the active R06 total and all three R07 entries, applies a
two-label unary mask on a separate preparation and reads its R06
numerator. R14 forms both ratios using `fraction` on the exported
counts in sixths. In this case the largest count is 29. The active
mass may be zero, the base must be positive. Keep the original
preparation alive until the staged replacement succeeds or is discarded.

R05 counts an empty separator of product one at the root, in addition
to the real edges. S52 allocates two directional cells for it per
channel. For Radial57 use 446 numeric cells per channel, including the
224 bag cells, 220 directed edge cells and two root slots. This is a
separate allocation from the 224 folded input coefficients. Count
observation tables, score arrays and limb storage separately.

Hold descriptors through synchronous import. Keep live prepared handles
only in their original context. The reference releases the imported
input after R03 and the tree after R05. Release a queried vector after
its entries, blobs with `mesh_blob_release` in the same context, then
all owned values exactly once. On a failed application call record its
stage, status and resource counters, release partial values and retain
only the last committed session. The positive reference checks returned
live bytes and context destruction. Unexpected witness failures terminate
the test process. Production recovery is a separate requirement.

## Scope of reuse

R05 is immutable. The public API does not mutate one likelihood in an
existing message handle. A repeated read can use that exact handle.
A changed monolithic input requires new preparation. R12 obtains
selective reuse by partitioning the tree **before** preparation. Hold
each region's boundary assignment fixed in the derivation. Include
its conditional factors exactly once, omit externally owned priors,
and retain the boundary in a bag. In [feeders.c](../reference/feeders.c)
the root pair is the supply and a feeder. Each region contains all six
loads. [T23](verification.md) uses both A and B as the boundary. Each side
owns local evidence. Return all rows of both conditional tables, including
zeros, before recomputing each full bag and the joint of the two private
variables. This tests incoming context, simultaneous edits and a cold
restart. A topology change invalidates the entire layout.

R07 exports masses, so R12 uses them for unnormalized boundary joins,
probabilities and indicators. For a signed score use R05 with the
complete score tables then R08. Only the identical model, observations,
layout and scores may reuse that preparation. Count every new build.
T04 cross-checks the regional feeder probability against a complete
fresh scored solve at each state. The latter earns no regional hits.

A rebuilt subproblem with the same mathematical factorization remains
a rebuild. Count only live hits. No `MeshPlan` is used, so compiled-plan
compatibility and stale-plan tests are inapplicable. A new public route
or graph execution strategy requires a revised mapping and its own check.

S55 accepts integral min-plus costs. It cannot in general order rational
products through rounded logarithms. Use R13 and identify that work in
every mixed report. An explanation-only run is a host calculation.
S37 time evolution and approximate belief propagation are outside this
package. The reference needs no library extension.

**R09 → R11 → R14.** In T23 `cutset` exports each S53 scalar to a
bounded canonical buffer and converts it to units of 1/64 for the
diamond or 1 for the width probe. Keep the unmasked mass while solving
each fresh pinned model and divide only on positive mass. S52 is an
independent cross-check. In T03 `explanation` converts the winning
weight from sixty-fourths to the T04 cache scale by multiplying the
numerator by $8192^2$. The live state-2 denominator is nonzero.
