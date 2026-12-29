# Changelog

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

See the [release notes](RELEASE_NOTES.md) for compatibility, migration
details, and the scope of the verification evidence.
