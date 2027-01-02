# Mesh Structures

**G4 specification and executable references.** How far does a bridge
move as one member becomes stiffer? What changes if a load moves or a
second member is lost? The application will let an analyst investigate
these questions, replay the study with a conventional solver and inspect
the complete solution. This directory contains the design, proofs and
fixed calculations that must work before implementation.

## An actual stiffness sweep

The [bridge reference](reference/bridge.c) changes the centre vertical
member of a 512-panel truss through **4,096 distinct stiffnesses**. It
requests downward displacement at the load for every setting. An exact
one-coordinate system represents the response of the entire structure
at this port. The public Mesh S27 specialist evaluates each case.

| Fixed workload | Result |
| --- | ---: |
| Nodes, members, free translations | 1,026 / 2,561 / 1,986 |
| Unrounded rational responses checked | 4,096 |
| Coordinates checked against fresh band solves | 8,134,656 |
| Conventional sparse substitution arithmetic, lower bound | 95,150,080 |
| Prepared S27 probe arithmetic | 57,344 |
| Reduction for these repeated operations | **at least 1,659×** |

The mandatory threshold is **601×**. [Lean](formal/Structures/Costs.lean)
proves the probe identity and inequality together, with a weaker structural
bound that already suffices. The sharper bound uses the assembled matrix
count checked by C. One scalar arithmetic operation means an addition,
subtraction, multiplication or division. Integer widths affect actual cost.

The comparison counts the two triangular substitutions and diagonal
scaling in a conventional sparse LDLᵀ solve for each changed system
against evaluation of the prepared displacement. It excludes preparation
on both sides, conventional refactorization, full-field recovery,
verification, I/O and memory traffic. A conventional solver that prepares
its own scalar response can also exploit this identity. The comparison
with an optimized solver, whole-application latency and equal-budget
capacity have separate [acceptance tests](specification/verification.md).

## Run the references

Use a 64-bit POSIX system, GNU Make, C11, pkg-config, an installed Mesh
1.0.0 with all built-ins and Python 3.10+ standard library for the
bridge certificate. No data download. From this directory run

```sh
mkdir -p build
pkg-config --modversion mesh
make -s -C reference check CFLAGS="-O2 -Werror" > build/check.txt
cat build/check.txt
diff -u specification/evidence/check.txt build/check.txt
make -s -C reference pipeline CFLAGS="-O2 -Werror" > build/pipeline.txt
diff -u specification/evidence/pipeline.txt build/pipeline.txt
make -s -C reference decisions CFLAGS="-O2 -Werror" > build/decisions.txt
diff -u specification/evidence/decisions.txt build/decisions.txt
make -s -C reference flagship CFLAGS="-O2 -Werror" > build/flagship.txt
cat build/flagship.txt
diff -u specification/evidence/flagship.txt build/flagship.txt
```

With an installed library set `PKG_CONFIG_PATH` to its pkg-config
directory and make its runtime libraries discoverable. To build the
recorded static library locally in a Mesh checkout, first use

```sh
cmake -S ../.. -B build/mesh -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build/mesh --config Release -j1
cmake --install build/mesh --config Release --prefix "$PWD/build/prefix"
export PKG_CONFIG_PATH="$PWD/build/prefix/lib/pkgconfig"
```

Counters can vary with ABI and build. Investigate differences separately
from required mathematical checks. The small reference includes planar
and spatial examples, damaged structures, load changes, a two-level
reduction and interval geometry. The [connected cases](reference/pipeline.c)
derive a port from an assembled structure, solve a changed beam through
two independent correction routes and certify a trial displacement box.
The [certificate generator](reference/bridge.py)
assembles and solves the original bridge just once in exact arithmetic,
checks every force balance, and supplies a stiffness and expected
fractions. The C program independently assembles and solves all modified
systems. Generated data stays under `build/`.

For the formal checks use Lean 4.36.0 with matching Lake. Only the
bundled standard library is required.

```sh
mkdir -p build
(cd formal && lake build && lake env lean Audit.lean > ../build/axioms.txt)
diff -u specification/evidence/axioms.txt build/axioms.txt
```

## Handoff

- [Product and investigations](specification/product.md)
- [Mechanics, reductions and arithmetic](specification/mathematics.md)
- [Operation coverage and comparative costs](specification/operations.md)
- [Material changes, ranked decisions and replay](specification/decisions.md)
- [Formal coverage and assumptions](specification/proofs.md)
- [Public Mesh calls and host work](specification/specialists.md)
- [Embedding, formats and ownership](specification/architecture.md)
- [Cases, independent checks and comparisons](specification/verification.md)
- [Evidence and decisions](specification/record.md)

Export this directory with its [MIT license](LICENSE). The application
directories contain markers only. This research example has no design
code checks or safety approval. Do not use it to approve a structure.
