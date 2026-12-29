# Registration and reference audit

[registrations.json](registrations.json) follows the compiled registry's
describe order. Its 394 rows cover S01 through S100 and the three core
registrations. Each row preserves the implementation pin, exact operation
ID, ordered input formats, output format, guarantee, availability and native
contract. The cited test receipt names the exact registration and the
operand and output domains exercised by an independent oracle.

[workloads.json](workloads.json) links those registrations to the 101
ordinary quick and full workload variants. S01 has separate legacy-affine
and staged-modular cases. A workload names its primary pin, the ordered
pinned pipeline with repeated calls where applicable, and any separately
explained routed alternatives. The output description identifies what
the fixture actually checks. The declared registration output may be a
richer object.

| Coverage | Meaning |
| --- | --- |
| `measured_directly` | The pinned trial measures one substantive operation and its import and observation costs. |
| `measured_composed` | The pinned operation is part of a measured multi-operation job. The evidence identifies the job and its other stages. |
| `supporting` | A timed trial uses the registration to read or decode a result, or a separate route explanation identifies it as an alternative. The evidence identifies which applies. |
| `contract_only` | The registry and independent tests cover a stored-property access with no separate performance workload. |
| `outstanding` | The pin is registered and has the cited contract test. A targeted quick or full performance workload is outstanding. |

The coverage column describes the strongest quick/full evidence for each
registration. All 262 rows marked `outstanding` in that column also have
[isolated calls and three-level comparisons](../registrations/README.md). The same applies
to the other 132 rows. Pass an unfiltered capture to `--registration-report`
to verify this separate coverage against the compiled registry and the
oracle contracts. A pipeline timing cannot stand in for a missing call. For example, S37 is a direct comparison in its own Markov
job and a composed stage in S62. The separate historical developer sweep
and validated-scale report have different timing and coverage contracts.

## Reading the reference audit

Every workload records its two measured reference names, methods and
assumptions. `same_observation` means a reference produces the checked
observation under the stated input constraints. `fixture_shortcut` means
the reference can exploit privileged knowledge such as an identity
matrix, fixed endpoint, cycle, or constant array. `weaker_result` means
the reference omits a material check such as feasibility, certification,
or confidence calculations.

The two references may receive already constructed fixture descriptors
and perform less validation than the Mesh trial. Work and memory bounds
are source-level fixture estimates for the references and context charges
for Mesh. The reference schemes and bounds apply to the named operation
and observed result. They do not give equivalent timings for every
registration in the family, an unobserved intermediate object, or
a different implementation with the same operation ID.

S88's references only evaluate the supplied minimizer's objective while
Mesh verifies optimality. S100 compares a deterministic replay mean;
the references skip the confidence computation. S76 and S94 expose one
coordinate of a larger Mesh result. S49 has an explicit pinned CP tile
trial and additional TT-conversion route evidence from a separate plan
explanation.

## Checking the inventory

Run the structural check from the repository root.

```sh
python3 benchmarks/inventory/catalogue.py
```

Use the registry dump and matrix from the same `test-full` run to check the
exact registry rows and cited receipts. A quick or full report from the same
source revision adds a check of observed workload keys, reference names and
emitted pins. This example uses the [default verification build directory](../../tests/README.md#verification-profiles)
and the [benchmark build](../README.md) for the capture.

```sh
python3 benchmarks/inventory/catalogue.py \
  --registry build/make/full/registry.txt \
  --matrix build/make/full/matrix.json \
  --report build/perf-cmake/S15.json
```

Use `--registry-dump EXECUTABLE` to generate the dump on demand. The validation
accepts a family-selected benchmark report for the `--report` check. After a fixture
change, review the pin calls, checked outputs, reference code and resource
assumptions together. A registry addition needs an ordered row and a
stated quick/full coverage disposition. Every new pin also needs a checked
[comparison design](../registrations/comparisons.json) and three paired cases.
