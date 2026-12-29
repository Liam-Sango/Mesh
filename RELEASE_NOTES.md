# Mesh v1.0.0-rc.2

This prerelease candidate is pending verification and publication. The
C headers, linked library and CMake package report `1.0.0`. Identify
the candidate by its distribution version and exact source commit when
reporting results. Mesh is an embeddable C11 library released under the
[MIT License](LICENSE). See the [changelog](CHANGELOG.md) and the
[published RC.1 release notes](https://github.com/Liam-Sango/Mesh/blob/v1.0.0-rc.1/RELEASE_NOTES.md).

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

## Proposed Mesh 1.x compatibility

The [compatibility policy](docs/development/compatibility.md) defines the
proposed stable C declarations, callbacks, formats, adapters and built-in
registrations. It records no deprecations. The stable commitment begins
with the final 1.0.0 release. The opt-in v2 work model and its related
entry points remain experimental. `mesh_context_create` uses
`mesh.work.v1`. Pin the candidate and recheck admission and accounting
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

The [release process](docs/development/release-process.md) requires full
snapshot verification, the RC.1-linked consumer check and native package
consumer checks on Linux x86-64, macOS ARM64 and Windows x64. Record the
selected commit and its verification runs before publishing. The
[published RC.1 evidence](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
applies to the preceding candidate.
