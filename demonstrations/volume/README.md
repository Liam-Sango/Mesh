# Mesh Volume

**G1 specification and executable references.** The revised
specification passed independent review and awaits owner approval. The complete application has not been
implemented. The reference checks discrete field operations on the
public Mesh API.

The reference filters three separated heat sources on a logical
2,048 × 2,048 × 2,048 grid twice. It reads neighborhoods, projected
windows and the total without materializing the cube. It also compares
every cell of small cases with an independent dense oracle, including
both boundary conventions and derivative branches.

| Logical input | Coefficients |
| --- | ---: |
| Dense cube | 8,589,934,592 |
| Three supplied products of one-dimensional profiles | 18,432 |

The **466,034×** figure is a rounded ratio of input coefficient counts.
The large run uses interval scalars. See [the record](specification/record.md)
for observed storage and the distinction between input representation,
working memory and application performance.
No application timing or memory advantage has been demonstrated.
Acceptance requires the original field and all requested outputs,
with separate performance checks against dense and native factored C.

## Read the specification

- [Product](specification/product.md) defines the user experience and
  acceptance requirements for the future application.
- [Mathematics](specification/mathematics.md) derives the algorithms,
  assumptions, counterexamples and costs.
- [Specialist mapping](specification/specialists.md) connects the math
  to Mesh registrations and host work.
- [Architecture](specification/architecture.md) specifies interfaces,
  project layout, builds and a portable job format.
- [Verification](specification/verification.md) defines the reference
  cases, independent checks and future comparisons.
- [Evidence and handoff](specification/record.md) connects requirements,
  declarations, tests, review findings and decisions.

## Run the C reference

Start in this directory. Use a 64-bit C11 toolchain, GNU Make, pkg-config
and an installed Mesh 1.0.0. On POSIX systems point `PKG_CONFIG_PATH`
to the directory containing `mesh.pc` if it is outside the search path.
For shared linkage make the runtime library discoverable as well.

```sh
pkg-config --modversion mesh
make -C reference check
```

If starting with just the Mesh checkout, this local installation uses
CMake 3.20 or later. It is unnecessary for an exported project with
Mesh already installed.

```sh
cmake -S ../.. -B build/mesh -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build/mesh --config Release -j1
cmake --install build/mesh --config Release --prefix "$PWD/build/prefix"
export PKG_CONFIG_PATH="$PWD/build/prefix/lib/pkgconfig"
make -C reference check
```

Expect seven lines marked `ok` following the version. A nonzero exit
means at least one requirement failed. The counters are Mesh-tracked peak
bytes, charged v1 work units and emitted bytes per context. The large
run checks 222 observations of a field with 8.6 billion voxels. The last
two lines check refusal of a two-term diagonal at a one-term limit and
all four values when the limit is raised to two. For a bounded repeat
on Linux with GNU time and coreutils, use

```sh
(ulimit -v 131072; /usr/bin/time -f '%e s %M KiB' timeout 10 build/reference/check > build/check.txt)
cat build/check.txt
diff -u specification/evidence/check.txt build/check.txt
```

[The oracle](reference/dense.c) and [Mesh check](reference/check.c)
share only [fixed case definitions](reference/cases.h) and the input
generator. There is no parameter parser, production API or benchmark
runner in this reference.

## Check the mathematics

Use Lean 4.36.0 and its matching Lake. The [pinned package](formal/lean-toolchain)
uses only the bundled standard library. No external mathematical package
is required. In a fresh project copy with that toolchain available, run

```sh
mkdir -p build
(cd formal && lake build && lake env lean Audit.lean > ../build/axioms.txt)
diff -u specification/evidence/axioms.txt build/axioms.txt
```

The default [entry module](formal/Volume.lean) imports all proof modules.
[Audit.lean](formal/Audit.lean) reports the trust dependencies separately.
The checked statements concern rational mathematics and explicit cost
models. C correspondence and interval widths are tested independently.

## Scope and distribution

The directories under `src/` and `include/` and the future application
support directories are intentionally empty apart from Git markers.
Only the programs under `reference/` are runnable C checks. Copy this
directory with its [MIT notice](LICENSE) to reproduce the standalone
reference against an installed library. All current fixtures are generated
in the project.
