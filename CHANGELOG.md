# Changelog

## v1.0.0

The first stable release retains the 100 specialists and 394 registrations
from RC.1. The following changes apply when upgrading from that candidate.

- Check allocation extents and alignment across the runtime, planner and
  specialist implementations. Preserve caller output slots on failure and
  unwind temporary storage and references before returning.
- Preserve the first extension scratch failure under both work models.
  A failed `mesh_scope_alloc` prevents the callback from publishing a result.
- Document the Mesh 1.x compatibility contract and add compiled
  ABI checks and an RC.1-linked shared consumer check on Linux with glibc.
- Expand fault injection, lifecycle and strict-alignment testing. Report
  allocation and ownership evidence by registration and identify the
  fixtures exercised under ASan and UBSan.
- Use the root `VERSION` for release artifacts and package metadata.
  The manual supports archived editions pinned to release commits.

See the [release notes](RELEASE_NOTES.md) for migration details and
verification scope.

## v1.0.0-rc.1 (prerelease candidate)

- Mesh source and documentation use the [MIT License](LICENSE).
- Static packages include relocatable CMake and pkg-config metadata.
  Local vcpkg and Conan recipes build the source checkout. The
  [installation guide](docs/getting-started/installation.md) covers both.
- Both extension registration APIs now reject format IDs reserved for built-in input conversions. Check custom IDs and allow for the additional registration checks under tight work limits.
- The C11 library exposes 100 specialists and 394 implementations across
  252 operation names. New specialist families cover factor inference,
  compiled constraints, verified solves, transforms, reduced models,
  and optimization.
- The static build and optional CMake shared build support embedding through
  public headers. The installed CMake package exports `Mesh::mesh`. Runnable
  examples replace the former demo and cover all 100 specialists.
- Experimental v2 work accounting offers guaranteed or incremental
  admission through `mesh_context_create_v2`. Existing
  `mesh_context_create` callers use `mesh.work.v1`.
- The manual groups calculations by task and documents observed operation
  signatures, result guarantees, and resource limits. Its optional HTML
  edition provides offline search.

See the [RC.1 release notes](https://github.com/Liam-Sango/Mesh/blob/v1.0.0-rc.1/RELEASE_NOTES.md) for compatibility, migration
details, and the scope of the verification evidence.
