# Mesh library manual

Mesh is a C11 library for computing with known mathematical structure. A host application can ask for a statistic, a witness, an operator action or a small region without first constructing every entry of the represented object.

**New to Mesh?** [Build the library](getting-started/installation.md), [calculate a dot product](getting-started/first-calculation.md) and [connect your application](getting-started/integration.md). The first calculation uses two one-dimensional factors per vector and returns `21`.

## Choose a path

| If you want to | Read |
| --- | --- |
| Run a checked C client | [Browse calculations by task and specialist](tutorials/examples.md) and [build a client](../examples/README.md) |
| Pick an algorithm for existing data | [Select a specialist](getting-started/selecting-a-specialist.md) and [follow a calculation](concepts/execution-model.md) |
| Reuse a calculation safely | [Graph lifetime](guides/graphs-and-plans.md), [memory](guides/memory-management.md) and [concurrency](guides/concurrency.md) |
| Investigate a refused call | [Recover by status](guides/error-recovery.md), [work accounting](guides/work-accounting.md) and [configuration](reference/types/configuration.md) |
| Decide whether Mesh helps at your scale | [Performance guide](performance/index.md) and [resource measurements](performance/resource-measurement.md) |
| Modify or verify Mesh itself | [Developer guide](development/index.md) and [test coverage](development/coverage.md) |

The built-in registry groups 394 implementations under 252 operation names.
Three implementations belong to the core vector interface. The others
belong to the 100 specialist families. Read the [operation tables](reference/operations/index.md)
for observed signatures and the [mathematical notes](mathematics/index.md)
for assumptions, derivations and counterexamples.

## Find a calculation

| I have | I need | Start here |
| --- | --- | --- |
| A matrix supplied as thin factors | A product with a vector | [Linear algebra](tutorials/linear-algebra.md) |
| Repeated independent trials | Mean, variance or cumulative probability | [Probability](tutorials/probability.md) |
| A large product field | Four output cells after filtering and projection | [Field workflow](tutorials/fields.md) |
| Boolean constraints | A count and a witness | [Discrete search](tutorials/search.md) |
| Local factor tables and a bag tree | Repeated marginal or expectation queries | [Factor inference](guides/combining-specialists.md#reuse-a-checked-factor-model) |
| Local constraints, a circuit or a set family | Count, sample or combine decisions | [Circuits and decision diagrams](mathematics/compiled.md) |
| Exchangeable inputs, state partitions or mixed moments | Count or propagate expectations | [Symmetry and moments](mathematics/symmetry.md) |
| Repeated solves or independent interiors | Prepare factors or reduce an interface | [Exact systems](mathematics/exact-systems.md) |
| Least squares, iteration bounds or network queries | Check a solution or query a grounded factor | [Verified systems](mathematics/verified-systems.md) |
| Polynomial batches, series, derivatives or dyadic samples | Reuse a tree, truncate by order or read an ancestor path | [Transforms](mathematics/transforms.md) |
| A structured system or grid | Response bounds or a stencil action | [Simulation](tutorials/simulation.md) |
| A sparse linear update and a reduced basis | A lifted trajectory with an error bound | [Reduced dynamics example](../examples/reduction/trajectory_defect.c) |
| A factored design and target values | Rational ridge weights fed directly into loss evaluation | [Ridge composition example](../examples/workflows/ridge_fit.c) |
| A low-rank design or expression graph | Loss or derivatives | [Learning](tutorials/learning.md) |

See the [tutorial directory](tutorials/index.md) for example programs and independent checks. For other problems, [choose a representation](guides/choosing-representations.md) or browse [all 100 specialists](specialists/index.md). Start with [the computational model](concepts/structured-computation.md) if the input is currently dense.

## Implement and verify

1. [Import typed data](guides/importing-data.md) and [call an operation](guides/calling-operations.md).
2. [Combine specialists](guides/combining-specialists.md), then [compile and reuse a plan](guides/graphs-and-plans.md).
3. [Set budgets](guides/resource-budgets.md), [choose precision](guides/precision.md) and [extract results](guides/extracting-results.md).
4. Check [ownership](guides/memory-management.md), [worker isolation](guides/concurrency.md) and [error recovery](troubleshooting.md).
5. [Measure your workload](performance/methodology.md) against a conventional implementation.

## Look up a contract

Start with the **import selectors** when you have a C descriptor. If you
already hold a Mesh value, use `mesh_value_describe` and look up its stored
format in the **format matrix**. For instance, a column-compressed matrix
imported with `linear.csc@1` is stored as `linear.csr@1`.

[Compatibility and migration](development/compatibility.md) · [API by header](reference/api/index.md) · [Types and constants](reference/types/index.md) · [Configuration](reference/types/configuration.md) · [Operations](reference/operations/index.md) · [Import selectors](reference/formats/imports.md) · [Format compatibility](reference/formats/index.md) · [Conversions and fusions](reference/conversions.md) · [Status codes](reference/errors.md)

## Go further

[Mathematics](mathematics/index.md) · [Cost model](concepts/computational-complexity.md) · [Limitations](concepts/limitations.md) · [Extension callbacks](guides/extensions.md) · [Performance](performance/index.md) · [Development](development/index.md) · [Glossary](glossary.md) · [FAQ](faq.md)

[Contribute to Mesh](contributing/index.md) · [Report a security concern privately](security/index.md) · [Maintain the project](development/maintenance.md)

This edition documents the v1.0.0-rc.2 checkout. The published
[v1.0.0-rc.1 candidate](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
includes an offline manual for that revision. See the
[release notes](../RELEASE_NOTES.md), [MIT License](../LICENSE) and
[support guide](../SUPPORT.md).
