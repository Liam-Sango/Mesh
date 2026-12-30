# Mesh v1.0.0

Mesh is an embeddable C11 library for structured mathematical computation.
This first stable release includes 100 specialists, 394 registered
implementations across 252 operations and 68 runnable examples. Use the
[installation guide](docs/getting-started/installation.md) to link the
library and the [example catalogue](docs/tutorials/examples.md) to explore
combinations. Mesh is distributed under the [MIT License](LICENSE).

The package, headers and library use version `1.0.0`. Earlier candidate
builds also report that numeric library version. Record the distribution
tag and source commit when comparing results. See the [changelog](CHANGELOG.md).

## Upgrading from RC.1

- Rebuild statically linked applications. For shared libraries, test the
  existing executable with the replacement library on the same platform
  ABI. CMake consumers can use the installed `Mesh::mesh` target. See
  the [integration guide](docs/getting-started/integration.md).
- Recheck tight work and live-byte budgets with representative inputs.
  Failure preserves caller result slots and releases temporary allocations
  and references. A failed attempt may still consume work and raise the
  peak byte count. See [resource budgets](docs/guides/resource-budgets.md).
- Check each extension callback's scratch allocation status before using
  its output. A zero-size request or null output slot records
  `MESH_INVALID` on a live scope. The first recorded scope failure takes
  precedence over the callback's return and blocks publication under
  both work models. Mesh reclaims outstanding scratch at scope exit.
  Keep borrowed handles live and avoid reentering the same context from
  a callback. See the [extension guide](docs/guides/extensions.md).

## Allocation, ownership and execution

- Check sizes and alignment for packed buffers and typed allocation
  sites across the runtime and specialists. Check call argument pointers,
  counts and input contexts before building a temporary graph. Bound
  nested conversion search across operands.
- Delay publication of call results, imported values and exported blobs
  until work accounting completes. Reject invalid dispatch results before
  using them as conversion arguments or graph values. Each successful
  plan output owns a reference, including duplicate outputs of the same
  handle.
- Document [memory safety](docs/security/memory-safety.md),
  [storage ownership](docs/security/ownership.md) and
  [private reporting](SECURITY.md).

## Mesh 1.x compatibility

The [compatibility policy](docs/development/compatibility.md) defines the
stable C declarations, callbacks, formats, adapters and built-in
registrations. It records no deprecations. The stable commitment begins
with the final 1.0.0 release. The opt-in v2 work model and its related
entry points remain experimental. `mesh_context_create` uses
`mesh.work.v1`. Pin the release and recheck admission and accounting
when upgrading an experimental v2 integration.

The `VERSION` file supplies the distribution version for CPack, the
manual and package recipes. CMake and pkg-config expose the numeric
version. The HTML manual builder supports archives rendered from
specific published release commits.

## Verification scope

The test suite adds compiled ABI layout checks on measured targets and a
shared-library compatibility check on Linux with glibc. The latter links
a consumer once against RC.1 and runs the same executable with each
library. It checks representative registry, lifecycle, numeric and budget
behavior on that ABI. Expanded tests exercise allocation faults,
cross-specialist composition, duplicate outputs, independent contexts and
strict 32-bit alignment.

Registration reports distinguish available and unavailable implementations
and identify which fixtures ran under ASan and UBSan. These reports cover
the exercised fixtures. See the [verification guide](docs/security/verification.md)
for their scope and the [benchmark guide](docs/performance/benchmarking.md)
for how to compare resource usage between builds.

The fixed-input smoke test exercises expression DAG, circuit and
tensor-train descriptors. Coverage-guided testing across every public
input family remains future work. Use the [memory safety contract](docs/security/memory-safety.md)
when integrating caller-owned storage and callbacks.

[Release downloads and verification links](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0)
include source archives, the offline manual, native static packages for
Linux x86-64, macOS ARM64 and Windows x64, a manifest and SHA-256 checksums.
