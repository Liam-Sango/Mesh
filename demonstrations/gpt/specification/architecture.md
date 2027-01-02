# Engineering handoff

[Features](product.md) · [Equations](mathematics.md) · [Routes](specialists.md) · [Acceptance](verification.md)

These are requirements for the separately authorized implementation.
Only the fixed [C references](../reference/Makefile) and Lean package
are delivered at G5. Directory markers reserve the application layout.

The fixed [Combined exchange](roundtrip.md#files-and-acceptance)
uses the original MGPTIN02 and MGPTTR02 records. GPTCMB01 is a small
external weights carrier for this one layout. Keep file conversion,
the independent explicit reader and the BLAS trainer free of Mesh
runtime dependencies. Only a binding to the scheduled reader creates
a Mesh context and imports the eleven learned tiles. No executable
accepts another reader's trace as a model.

## A01. Library boundary

Use C11. Public header `include/gpt/gpt.h`, project-private declarations
under `src/core`. Install a library `MeshGPT::gpt`, executable `mesh-gpt`
and pkg-config module `mesh-gpt`. Own no names in the Mesh namespace.
Use `gpt_` for public functions and `gpti_` for internal cross-file symbols.
Use four spaces, include guards, const inputs, size_t byte lengths and
explicit units on numerical fields. Document direction, shape, range,
ownership, lifetime, aliasing, error and retry contracts with every public
declaration. Comment invariants and numerical decisions at their use.
No hidden global streams or workspaces. Require warning-clean GCC and
Clang builds with -Wall -Wextra -Wpedantic -Werror and MSVC /W4 /WX.
Test static and shared against installed Mesh 1.0.0 with built-ins.
Support 64-bit Linux, macOS and Windows, binary32 and binary64, no fast
math, FP contraction disabled. Report unsupported rounding environments.
POSIX clocks in the timing reference are a reference-only dependency.

Opaque session and immutable result handles, versioned records with
`size`, `version=1` and zero-reserved fields. Span = borrowed pointer
and byte count, character data is never implicitly terminated. Required
signatures, with separate create and load returning new handles, are

```c
gpt_status gpt_create(const gpt_config *, gpt_session **);
gpt_status gpt_load(gpt_span image, const gpt_config *, gpt_session **);
gpt_status gpt_run(gpt_session *, const gpt_request *, gpt_result **);
gpt_status gpt_read(const gpt_result *, gpt_view *);
gpt_status gpt_save(const gpt_session *, gpt_result **);
void gpt_release(gpt_result *);
void gpt_destroy(gpt_session *);
```

Config contains immutable profile, family, shape, seed, backend, step and byte
limits, a corpus span and split, optional allocator triple, cancellation
callback and context. Copy input bytes at creation or use a versioned
read-at callback with declared size and stable corpus ID, borrowed for
session lifetime. Request tag selects train, validate, prefill, sample,
inspect, compare, diagnose, run a control or export inference weights. Supply window length, batch, count, prompt,
temperature, k, view mask and ordered row or column indices as appropriate.
Return actual route, condition, observation count, stats and requested raw
spans in the result. Return a verification field with value certified,
matched or unverified under M13. Standalone conventional execution
without certificates or a complete matched trace is unverified. Never
silently promote it from the OK status alone. The verification field
describes execution of the selected model. Report the Standard GPT
comparison in its own [comparison record](verification.md#machine-readable-results)
and preserve the execution status for either outcome. Emit requested inspection
rows and columns in the M13 format and preserve the caller's order. Views borrow until result release. Copy result bytes
out of Mesh before destroying their context. Results retain their allocator
and outlive sessions. No terminal, paths, process exit or ambient RNG in
the library. Null release and destroy are harmless. Caller serializes
one session and any callbacks. Separate sessions can run independently.

For F28 the diagnose request takes case `schedules`, with the ordered
result rows defined in [M14](schedules.md). Keep the extension local to
the diagnostic context. Use its declared working precision or an
equivalent verified wider implementation. If that profile is unavailable,
report UNSUPPORTED for that diagnostic. If an eligible computation
cannot resolve a required store, report AMBIGUOUS. Preserve the case,
location and bounds. Exercise these results on platforms with narrower
`long double`. Keep the full reference pass on the recorded profile
mandatory. A refusal supplies no positive equivalence evidence.

## A02. Modules and state

| Location | Owns and implements |
| --- | --- |
| `src/core` | Validated manifests and byte slices, physical slot offsets in M02 order, common attention, normalization and activation kernels, adjoints, tied accumulation, AdamW, sampling, metrics, memory planner and command transaction |
| `src/conventional` | Explicit dense operators with contiguous rows, blocked or streamed construction and optional prepared reuse. Independent explicit-feature and scalar derivative oracles. Standard GPT control |
| `src/mesh` | Context, pinned calls, immutable input handles and key caches, descriptor adapters, plan signatures, observed routes, output cell certificates, context accounting, optional experiments |
| `src/io` | Bounded little-endian codec, corpus and prompt identity, atomic write, JSON Lines and byte exports |
| `src/application` | Thin argument parser and reporter using only public functions. A command cannot change precision, calibration or comparator silently |
| `tests`, `benchmarks`, `examples`, `configurations` | Conformance, equal-budget runners, standalone embedding example, versioned default cases. Ship the guide under `datasets` and a local manual under `docs` |

Initialize → validate → reserve → prepare → execute → check → commit or
discard → release. Commands use a transaction with candidate slot arrays
or an equivalent rollback log. Commit one complete requested update
group, including cursor and moments, only after all checks succeed.
Cancellation between layers or windows discards uncommitted changes.
Prior snapshots and outstanding views are never modified. On parameter,
axis, graph, policy or registry changes discard dependent results.
Compatible projected keys live only for one model revision and exact
prefix with unchanged positions. The reusable plan contract is in
[specialists](specialists.md). Serialize no Mesh pointer. For a restored
sample prefix reconstruct affected layers before issuing the next byte.
Pool the maximum simultaneous scratch required by a session. Zero sums
and adjoints on each reuse. Preserve current and replacement storage
until the final commit. Preserve boundary activations for the selected
recomputation policy or the complete tape, never a mixture under one label.

## A03. Failure and resource ownership

Statuses are OK, INVALID (shape, index, short file or invalid targets),
INCOMPATIBLE (format, layout, checkpoint, data identity or training
coordinates), UNSUPPORTED (platform or route), RANGE (size or finite
range), AMBIGUOUS (precision cell or decision), BUDGET (named phase and
requested limit), STALE (stale handle or signature), NOMEM, CANCELLED,
IO and INTERNAL (failed invariant). Preserve the underlying Mesh status
and copy its diagnostic before another mutating call. Return null
output handles on failure. In compare mode an overall incomplete result
may contain individually successful and refused tagged observations.
Do not count a fallback as a success of the original request.

Check sum, multiply and offsets against SIZE_MAX and all 64-bit fields
before conversion. Check buffer overlap and access mode. Preflight
the live allocation schedule, output bytes, work and wall-clock limit.
Track borrowed application storage once separately from Mesh live bytes.
Release blobs with the producing context, results, values, plans and graphs
before destroying that context. Unwind partial acquisitions in reverse.
Refuse a route before allocating its explicit expansion when over budget.
A backend cannot silently lower resolution, k, batch or context.

## A04. Persistence

Canonical v1 application snapshot, fields packed consecutively without
ABI padding. Magic ASCII `MGPTSN01`, u32 version 1, then u32 family
(0 Standard, 1 Expanded, 2 Structured), n, R, vocabulary, context,
D,F,L,H, numerical policy 1, token policy 1 and optimizer 1. Unused
n/R fields take defaults 16/2. Next u64 active P, step, next cursor,
corpus bytes, split, then u32 initial seed, current stream and prefix
length. Append the 32-byte SHA-256 corpus identifier, prefix bytes,
P binary32 weights, P binary64 first moments, P binary64 second
moments, and the SHA-256 of all preceding bytes as a corruption check.
Use an established digest library for the application. Integers and
IEEE bit patterns are little endian. P determines all vector lengths,
no spare capacity is written. Preserve bit patterns. Reject nonfinite
values, negative second moments, inconsistent sizes, codes, stream
bounds, prefix over 256, unsupported counters, trailing data or changed
corpus on resume before installing state. Save only at committed command
boundaries. Validate then atomically rename a temporary file in the
destination directory. During sampling retain the last min(length,256)
bytes and restart from their exact positions. In-memory session loads
require the same layout and numerical profile. A new backend is allowed.

The same-process reference codec in run.c is deliberately smaller. Its
nine uint32 fields are schema 5, family, n, R, P, step, cursor, stream,
prompt length. Three P-wide binary64 arrays precede the raw prompt.
It tests the state transition and layout mismatch. It is never accepted
as the production interchange format.

### Practice profile wire format

The [practice study](practice.md) uses separate v2 image kinds for
Standard (0), Expanded (1) and Combined (3), n=16 and R=2. The magic
identifies the whole fixed profile, including the M16 store policy,
M17 epoch rule and M09 optimizer. Reject unknown profiles. Do not
reinterpret a v1 image or the guide's internal codec. Use the same
little-endian and atomic-write requirements. Limit the practice split
and byte offsets within a pass to u32. Check sizes before arithmetic.

| Byte offset | Common header or training-only extension |
| ---: | --- |
| 0 | Eight ASCII bytes `MGPTTR02` for training or `MGPTIN02` for inference |
| 8 | Four u32 fields in order, family, active P, prefix length q in 0–256, current sampling stream |
| 24 | Training only. Eight u32 fields, seed, committed step, epoch, next cursor, split, length, batch, freeze-attention flag (0 or 1) |
| 56 | Training only. One u64 corpus byte length |
| 64 | Training only. SHA-256 of the original corpus as 32 raw bytes |

After the 96- or 24-byte header put q prefix bytes, P binary32 weights
in physical order, then **only for training** P binary64 first moments
and P binary64 second moments. Append the raw 32-byte SHA-256 of the
preceding bytes. No padding. Use the exact [M20 lengths](lifetime.md)
and position equations. Validate before exposing any state. Compare
each immutable field to the requested experiment, including data
identity, freeze mask, seed, model and geometry, before accepting an
image into that experiment. A standalone load may adopt a supported
self-described configuration. Loading a training image advances local
revision even at the same step. Never deserialize a binding or plan.

[snapshots.c](../reference/snapshots.c) implements the bounded
self-describing codec. It checks internal consistency and the supplied
training data. The paired fixture separately compares the decoded
state to its expected checkpoint. The Lean typed load starts after
these checks. Allocate a fresh, correctly sized immutable weight buffer
per inference image. Do not overwrite a bound view. The file passed
between the two C processes contains the Expanded image followed by
the Combined image at q=256. This ordering is a test fixture. Each
application export is a single image. Inference requires no corpus,
moment arrays or training cursor. Reject attempts to train it.

For raw output write byte IDs in order, no text transcoding. A matrix
export starts with ASCII `MGPTAR01`, u32 rank, u64 extents in dimension
order, then row-major finite binary64 values. The report names each
axis, selected logical indices, stored precision, path, byte length and
digest. Explicit W export streams by row, preserving order, and charges
all bytes. Pair it with [the observation schema](verification.md).

## A05. Reproduction and delivery

Use CMake 3.20+, Make and pkg-config, C11 standard library, platform
timing and resource APIs, libm where separate, Mesh and a disclosed
permissively licensed digest provider. Bundle no compiler, third-party
model or full external corpus. Include the [scene provenance](practice.md) with the fixture. Record dependency versions, licenses and
notices. No build-time network or mandatory Lean, scripting or media
dependency for consumers. Keep the [MIT license](../LICENSE) and origin
of the included guide. The two additional C targets use OpenSSL libcrypto
for SHA-256. This dependency is local to the demonstration. These commands are acceptance targets for the
application phase, from the indicated source directories.

```sh
# Mesh root, explicit opt-in only
cmake -S . -B build/show -DMESH_BUILD_DEMONSTRATIONS=ON
cmake --build build/show --target mesh-gpt
build/show/demonstrations/gpt/mesh-gpt demo

# Isolated exported gpt directory
cmake -S . -B build/local -DCMAKE_PREFIX_PATH="$PREFIX"
cmake --build build/local
ctest --test-dir build/local --output-on-failure
build/local/mesh-gpt demo
cmake --install build/local --prefix "$DEST"
PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" make -j1 all check demo
```

Use `find_package(Mesh 1 CONFIG REQUIRED)` and `Mesh::mesh` or
`pkg-config --cflags --libs mesh`. The checkout mode may reuse the
public target. Install no demonstration by default with Mesh. Verify a
separate consumer using only installed project and Mesh headers, targets
and data. Run two sessions with different inputs, test recovery and
release all handles. Scan the exported build resolution for checkout
paths. Include this example, expected outputs, tests, report reader,
troubleshooting, format documentation, limits and performance caveats.
