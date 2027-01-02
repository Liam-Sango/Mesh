# Mesh Analytics

How much of a sales report needs to be recalculated when the analyst
changes a discount or corrects a single transaction? G6 supplies the
[product contract](specification/product.md), [proofs](specification/proofs.md)
and five C11 references for a small analytical database. Full application
development and comparison with production database engines await approval.

## What you can run today

[Retail320](reference/flagship.c) streams all **320,000,000** synthetic
transactions as a conventional check. Mesh works with **100,000** different
payloads. Each transaction remains individually addressable. Identical
sales count separately, including after 10,000 individual corrections.

| Initial payload boundary | Flat | Grouped |
| --- | ---: | ---: |
| 64-byte tuples | 320,000,000 | 100,000 |
| Bytes | 20,480,000,000 | 6,400,000 |
| Logical records per stored tuple, on average | 1 | **3,200** |

The [derivation](specification/mathematics.md) compares payloads at equal
width. The executable also constructs a reversible counted layout of the
same size. It uses a special ID rule for this dataset. Ordinary imports
need membership storage. The streaming oracle never allocates 20.48 GB.
The [process capture](specification/evidence/process.txt) covers both
calculations and their checks. It cannot establish a speedup, process
memory ratio or maximum database size.

| Reference | Check |
| --- | --- |
| [records](reference/records.c) | Typed CSV to ordered report, AVG keys and ties, nullable caches, edits, reload, grouping loss and real project activity |
| [joins](reference/joins.c) | Four nullable join modes and all one billion pairs of a many-to-many aggregate |
| [scenarios](reference/scenarios.c) | Price sweeps, derivatives, inverse targets, weighted covariance and option rollups |
| [routes](reference/routes.c) | Three ways to sum a shared-key join, a changed filter and a budget refusal |
| [flagship](reference/flagship.c) | 500 report groups, 256 discounts, 1,000 price settings with sensitivities, 160 tariff classes, the correction stream and a sparse 80-group annual report |

## Reproduce

Use Linux x86-64, GCC 15 or Clang 21, Make, pkg-config and installed
Mesh 1.0.0 with all built-ins. From this directory with the installation's
pkg-config directory in `PKG_CONFIG_PATH` run

```sh
sha256sum -c specification/evidence/SHA256SUMS
pkg-config --modversion mesh
make -s -C reference records
make -s -C reference joins scenarios routes flagship
(cd formal && lake build && lake env lean Audit.lean)
```

A clean copy needs no adjacent project, network or input download with
Mesh and Lean 4.36.0 installed. Use a new output directory or clean copy
after changing compilers. The first command checks retained evidence.
[Verification](specification/verification.md) explains how to compare
fresh outputs and run instrumented builds. All cases are deterministic
and bounded. The programs expect the supplied fixtures and abort on an
unexpected observation. Application commands in the specifications are
planned. The eventual library has a separate error-return contract.

[Operation inventory](specification/operations.md) ·
[Specialists](specification/specialists.md) ·
[Engineering](specification/architecture.md) ·
[Review record](specification/record.md) · [MIT license](LICENSE)
