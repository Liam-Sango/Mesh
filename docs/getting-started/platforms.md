# Platforms and toolchains

Mesh uses C11. A host can link the installed archive or use the exported
`Mesh::mesh` CMake target. C++17 is the tested C++ consumer language.
Python is used for development checks and manual generation. The installed
library and the standalone example projects have no Python dependency.

## Candidate verification scope

| Target | Evidence for this candidate | Scope |
| --- | --- | --- |
| Linux x86-64, GCC | Local verification | Static and shared libraries, C11 and C++17 consumers, installed examples, registration replay and diagnostic builds |
| Linux i386, GCC with SSE2 | Local static Make run | Native 32-bit C tests and examples. Benchmark capacity, shared libraries and C++ consumers on i386 require separate checks. |
| macOS, Apple toolchain | CI configured, confirmation pending | Static and shared CMake builds and installed consumers |
| Windows, MSVC | CI configured, confirmation pending | Static and DLL builds, including import definitions and installed consumers |

A configured job describes intended coverage. Record the actual compiler,
target, build flags and test outcome for each commit you distribute. This
table does not establish support for other architectures, arbitrary compiler
flags or arbitrary floating-point environments.

## Check your environment

- Use the [provided build settings](installation.md). Enclosure operations
  depend on the floating-point environment. Fast-math optimizations may
  invalidate rounding assumptions. Consult the [precision guide](../guides/precision.md)
  before changing those settings.
- Budget counters and storage sizes use `size_t`. A bound representable on a
  64-bit host may exceed the 32-bit range. A refusal can be appropriate even
  when a small mathematical result exists.
- Match compiler ABI, architecture, alignment and runtime library settings
  across the application and library. A CMake consumer inherits the DLL
  definitions. For manual linkage on Windows, define `MESH_SHARED` for the
  DLL consumer and put the matching DLL on the runtime search path.
- Verify the [installed consumer](integration.md) and run the [test profiles](../development/testing.md)
  on a new target. The public C and C++ test compares sizes, alignments
  and selected field offsets on that target, then links all public symbols.
