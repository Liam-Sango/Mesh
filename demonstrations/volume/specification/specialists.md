# Specialist mapping and reference correspondence

[Mathematics](mathematics.md) · [Operations](operations.md) · [C check](../reference/check.c) · [Evidence](record.md)

## Pinned path

The baseline is Mesh 1.0.0 on the revision in the record. No private
headers or custom extensions. The [C reference](../reference/check.c)
calls `mesh_call_specialist` with the full IDs below. This tests each
link directly, without relying on planner search or fusion. A successful
pin and checked return metadata are the route evidence. The project
does not claim to execute every Mesh specialist.

| Route | Public input, request and result | Role |
| --- | --- | --- |
| R01 | `mesh_value_import` with `function.cp@1` and `MeshCpInput`. Ordered IDs 10,20,30, lengths a,b,c, three axes, R terms and P descriptors. | M01. S15 CP representation. Import copies the coefficients. No S15 operation is inferred from the format. |
| R02 | `mesh_fields_kernel` with `MeshGridKernelInput` imports `signal.separable_kernel@1` with three matching `MeshGridKernelAxis` records. | M02. Each provides its own ID, length, tap count, signed offsets and weights. The reference sets spacing to one. The convolution uses the weights as supplied. |
| R03 | `S48.filter.cp.v1`, `signal.filter`, operands R02 then R01, no attributes, returns `field.separable_discrete@1`. | M02–03. Initial heat or user filter, same ordered axes and term count. |
| R04 | `S48.filter.field.v1`, `signal.filter`, operands R02 then the field from R03 or an earlier R04, no attributes, returns the same field format. | M03 and M05. Advance again or form a diagnostic branch. Use identity taps on unaffected axes. |
| R05 | `S48.field.sum.v1`, `function.sum` on a field, no attributes. | M04. Scalar total, before physical spacing. |
| R06 | `B10.separable.cp.v1`, `convert.cp` on a field, no attributes, returns `function.cp@1`. | M04. Retained reference to the underlying CP. No coefficient copy. Release this reference independently. |
| R07 | `S49.field.cp.project.v1`, `field.project` on R06, with `axes` of type `MESH_ATTR_U64_LIST` containing ID 30. Returns `function.cp@1` over 10,20. | M04. Sum z into the first surviving factor. The temporary and published plane storage overlap. |
| R08 | `S49.field.cp.tile.v1`, `field.materialize_tile` on R06 or R07. `starts` and `sizes` are `MESH_ATTR_U64_LIST` in surviving axis order. | M04. A dense `vector.number@1` of the extent product, last axis fastest. Only the tile call enables dense materialization. |
| R09 | `mesh.vector.entry.v1`, `vector.entry` on R08 with zero-based `index` of type `MESH_ATTR_U64`. | M04–05. Core scalar extraction. Each returned handle belongs to the caller. |

R01–R09 are exercised for Q and INTERVAL. Operand domains match within
each call. For `MESH_DOMAIN_Q` require `MESH_PRECISION_EXACT` and
`scalar.rational@1`. Read scalars via `text/canonical` and compare with
the reduced fraction. For `MESH_DOMAIN_INTERVAL` require
`MESH_PRECISION_ENCLOSED` and `scalar.interval@1`. Read both endpoints
using `mesh_value_get_interval`. The input descriptors use degenerate
intervals containing exactly represented values. A wider or different
guarantee is not interchangeable. Shape and domain checks precede use.
The reference checks all operation outputs for format, domain and
guarantee. T02–05 and T19 also verify tile lengths. T20 requests a
singleton and verifies its first entry. Axis order is tested numerically
on unequal lengths. It does not inspect private factor storage.

T05 also tests the original CP at time zero. At a one-term budget
R01 refuses the two-term diagonal. In a fresh context allowing two
terms, R01 feeds R08 directly, then R09 reads all four entries.
The host must separately enforce the VOL1 term limit before import.

**R10 · Host energy conversion.** Use the M04 whole-grid sum from R05
after heat steps. The C reference reads the same interval once for
both material cases. For the fixed T04 inputs, multiplication by 2
or 4 scales its finite endpoints exactly. T19 also checks time zero
via R11 and proper regions by accumulating R08 tiles. Apply the capacity
and volume factors with the original precision guarantee and record
the host work, units and route. Keep the full field compact for full
totals. A separate Mesh registration is unnecessary.

## Physical cases in [physical.c](../reference/physical.c)

T19 uses R01–R10 on intervals and adds these steps. The only additional
Mesh import is R11. R12–R15 are named host work. No new registration
is required.

| Route | Input, owner and output | Evidence |
| --- | --- | --- |
| R11 | `mesh_value_import` of `field.separable_discrete@1` with `MeshSeparableFieldInput` wrapping R01. Same domain, axes, term count and context. Retained CP, no pass. | `physical_case` → `totals` at position zero, followed by independent releases. |
| R12 | Host physical scaling. R09 returns the requested cells or planar sums. Divide first and second branches by h and h² respectively. Accumulate the second components at matching indices. Multiply R05 or a proper-box sum by the cell volume, planar sums by h_z. | `derivatives`, `regional`, `totals`, `projection`. Each host result is checked against direct differences or exact dense reductions. |
| R13 | Host clock for cubic heat-only histories. Map the step count and positive diffusivity to seconds. A non-cubic field retains sequence positions only. | `clocks` uses an equivalent index-space heat calculation for the two materials. T19 reimports profiles for the cubic geometry. |
| R14 | Host sampling. Compute index and floor, map the exterior, read nonzero corners individually via R08–09, then apply trilinear weights. | `sample`, `resample` and `third_sample`. The non-dyadic seam uses integer quotient and remainder before reciprocal enclosure. |
| R15 | Host interval propagation. Read both R05 or R09 endpoints. Widen each endpoint sum or scaled product by one adjacent binary64 value, reversing the pair for negative scales. Bound an uncertain multiplier by both endpoint products. | `add`, `scale`, `third_sample`, `within`, `verify`. Require finite results, containment and width. |

## Edges and lifetime

Start with R01 and R02. Keep the input until R03 returns, then release
the original CP. Retain the first state while checking it and each
independent R04 result. Release a branch before creating its sibling.
The reference never holds eight evolved fields simultaneously.

For each observed field, R05 consumes the field, not the extracted
vector. R06 feeds R07 and a three-axis R08. R07 feeds a two-axis R08.
Read each tile via R09 and release its scalars, exports and vector before
the next tile. Release the projection, CP alias, field and finally the
context. Even handles to the same payload need separate releases.
Check the pre-import live-byte baseline after dropping all handles.

Use `mesh_config_default` and `mesh_policy_default` with the specific
overrides in [verification](verification.md). On R08 set `compact_only`
false and `allow_dense` true. The other calls retain the compact policy.
The work allowance spans all calls in a trial. No v2 accounting, graph
cache, implicit conversion or automatic fallback is involved.

## Application integration

The full application should reuse this path, including the explicit
bridge. For time zero, the original CP can be tiled or projected
directly. Wrap it via R11 for R05 totals. For the first custom filter use R03 with those taps. Report
actual pins, metadata and any deviation from the reference. A substituted
route requires an equivalence check and a new cost record.

The host owns generator, serialization, coordinate transforms, region
iteration, grid spacing, thermal clock and final combinations of
observations. Trilinear sampling may gather up to eight point tiles and
combine their values using M04. The integer lattice translates of the
half-cell case also have a direct R04 implementation checked here.
Scale derivatives through their tap weights where representable or
after extraction. Sum second differences at matching points, retaining
the requested tile rather than three whole fields.

For exact host operations preserve rational values or reject a range
that cannot be represented. For interval operations propagate enclosures
with validated outward rounding, accounting for coordinate conversion
and scaling. Never use just a midpoint to certify containment. Retain the independent
T19 cases alongside the production tests. No new Mesh
operation is presumed. Refuse a missing format, incompatible metadata,
bad guarantee or exhausted budget and preserve the original diagnostic.

## Review sources

For the pinned checkout inspect `include/mesh/formats/separated.h`,
`include/mesh/formats/grid.h`, `include/mesh/adapters/fields.h` and
`include/mesh/mesh.h`. Check the compiled registry and operation tables
for the IDs above. The live-array model was checked against
`src/specialists/fields/s48_filter.c`, `s49_field_extraction.c` in the
same directory and `src/specialists/algebra/s15_separated_functions.c`.
These are audit references only. A standalone build needs only the
installed library and headers.

**T20 · R05–06, R08–10.** [Exact VOL1](../reference/exact.c) reads
both Q scalars via `text/canonical` before releasing the blobs.
The one-step unit impulse has absolute total at most one and a
denominator dividing 64. `ticks` checks these bounds and maps a signed
fraction n/d to n(64/d) exactly. At unit cell volume the numerator of
each energy in sixty-fourths of a joule has magnitude at most 2,048.
Other input ranges require a separately checked exact representation.
