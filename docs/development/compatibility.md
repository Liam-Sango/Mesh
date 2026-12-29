# Compatibility and migration for Mesh 1.x

This is the proposed 1.0 contract. The published RC.1 remains a prerelease.
Use its exact revision when reproducing a result. The stable commitment begins
when 1.0.0 is released.

## Which interfaces can an application use?

| Classification | Scope | Upgrade rule |
| --- | --- | --- |
| Stable for 1.x | All installed C declarations, public callbacks, formats, adapters, constants and built-in registrations in the 1.0 inventory except the opt-in group below | Existing supported calls keep their documented meanings within major version 1. |
| Experimental | The v2 work model, its diagnostic and pricing types and its entry points listed below | Pin the version, recompile and rerun accounting and admission checks on upgrade. |
| Deprecated | None in the proposed baseline | A future notice must name the replacement or explain its absence. |

The experimental functions are `mesh_context_create_v2`,
`mesh_context_work_diagnostic_v2`, `mesh_register_format_v2`,
`mesh_register_operation_v2` and `mesh_meta_charge_v2`. This group includes
`MeshContextConfigV2`, `MeshWorkDiagnosticV2`, `MeshWorkPolicy`,
`MeshResourceKind`, `MeshCallbackContractV2`, `MeshProbePricingV2`, their
enumerators, `MESH_CONTEXT_CONFIG_V2_VERSION`,
`MESH_WORK_DIAGNOSTIC_V2_VERSION` and `MESH_WORK_MODEL_V2`.
The suffix on an implementation ID is independent of this choice.
Ordinary context creation keeps the [default work model](../guides/work-accounting.md).
Passing a shared callback type into a v2 registration does not change the
stable calling convention of the callback.

The private headers, internal representations, benchmark tools and native
object bytes are outside this contract. Never persist raw handles or move
values between contexts. Linkage definitions such as `MESH_SHARED` must
agree with the installed library. See [integration](../getting-started/integration.md).

## Version and migration rules

- A patch release fixes behavior within the existing contract. Document
  numerical corrections and changes that affect resource admission.
- A minor release may add symbols, new versioned descriptors and registry
  entries. Existing compiled layouts and signatures remain fixed. Add a
  new type or entry point if additional storage is necessary.
- A breaking stable change requires a new major version. Never reuse an
  identifier or enum value for a different operation. Continue to export
  deprecated stable symbols for the rest of that major series.
- Announce deprecations in the changelog, release notes and affected API
  reference. State the first affected version, earliest possible removal,
  replacement and migration steps. Include a before-and-after example
  and retain a regression test of the old behavior until removal.

Binary compatibility applies within a supported platform ABI, architecture,
runtime and compiler configuration. Use the same calling convention, packing
and scalar alignment in the client and library. Rebuild statically linked
applications when upgrading. Shared consumers should test the replacement
with the old executable before recompiling it. Do not exchange binaries
between the default and strict-alignment i386 builds.

## Numerical and resource behavior

Preserve operation names, ordered operands, domain rules, implementation
IDs, output formats, and the [precision contract](../guides/precision.md).
Exact answers must remain mathematically equal. Valid enclosures may
differ in width while honoring a requested supported tolerance. Follow the
documented floating-point environment and IEEE rules. No general guarantee
of identical bit patterns applies across toolchains.

A family request may select a different eligible implementation. Pin a
registration when testing a particular route. Resource limits still apply
to the pin. Work estimates, temporary storage, planner choices, diagnostics
text and timing can change. Recheck tight budgets and preserve the
documented refusal status, output ownership and accounting rules. Review
[work accounting](../guides/work-accounting.md) before switching policies.

## Enforcing the baseline

The source tree keeps the historical declarations and route signatures in
`tests/compatibility/baseline_4be3b87.json`. The 1.0 inventory in
`tests/compatibility/api_1_0.json` pins that file and names the experimental
additions. An unclassified declaration or registration requires review.
A future compatible addition needs an explicit inventory update. Do not
rewrite the original baseline to accept a changed declaration.

Run `make -j1 test-compatibility` and the [verification profiles](testing.md).
The compiled baseline checks layouts on the targets listed in
`tests/compatibility/public_abi_baseline.c`. Other targets check values and
signatures without asserting an unmeasured layout. Compare shared exports
and retain the mathematical checks when revising a route.

On Linux with glibc and the original tag available locally, run an additional check
using an ordinary shared library build.

```sh
cmake -S . -B build/abi -DBUILD_SHARED_LIBS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/abi --target mesh -j1
python3 tools/check_consumer.py --current-build-dir build/abi
```

This links a C11 application once against RC.1 and runs that executable
with each library. The test checks the loader's choice and representative
numeric, lifecycle, registry and budget behavior. It complements the
per-registration matrix and does not establish compatibility on other ABIs.
