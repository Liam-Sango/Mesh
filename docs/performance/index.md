# Performance and benchmarks

Start with the output and numerical guarantee your application needs. Match
them across Mesh and the best applicable conventional method. Include
preparation, materialization and reuse when they affect the decision.

| Question | Where to start |
| --- | --- |
| Will the application fit its work, memory or output allowance? | [Design the comparison](methodology.md) and [measure resources](resource-measurement.md). |
| How does a specialist family behave on representative workloads? | [Run quick or full family comparisons](benchmarking.md#run-a-family-comparison). |
| What does an exact implementation cost on prepared operands? | [Run isolated registrations](benchmarking.md#run-an-isolated-registration) and [interpret the report](interpreting-results.md#read-an-isolated-registration-capture). |
| How much does plan reuse save at the expected call count? | [Run capacity and lifecycle workloads](benchmarking.md#run-capacity-and-lifecycle-workloads) and review the [optimization checklist](optimization.md). |
| Did this change preserve prepared-call throughput across builds? | [Qualify the change](qualification.md) and review deterministic resource changes separately. |

The family suite exercises all 100 specialist families. Its cases may
include several operations and controls in one workload. The isolated suite
covers all 394 public implementation IDs, including three core registrations,
with independent oracle checks and three reference comparison levels per pin.
Coverage counts describe the fixtures. Claims apply only to the tested
shapes, encodings, guarantees and measurement boundaries.

The [historical resource snapshot](../benchmark-results.md) records one
unoptimized family sweep. Generate a fresh report when making a decision
about your workload or build.

## Read a private candidate report

The [release verifier](../development/testing.md#verify-a-private-release-locally)
writes `measurements.md` next to the full data in `benchmark.json`. It takes
all seed 1 sizes for separated functions, low-rank matrices, decision
diagrams, separable filtering, inference validation, Sylvester solves and
bounded Monte Carlo. This fixed selection shows cases where a specialized
reference can be cheaper as well as cases where the explicit method is
expensive. Inspect the named methods, peak bytes and limits before comparing
times. The [measurement guide](methodology.md) explains the boundaries.
