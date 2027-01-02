# Mesh Volume

**G1 specification, Lean proofs and executable references.** The full
application is pending. These checks exercise the public Mesh API.

## Two heat steps on a field with 549 billion voxels

The largest reference run evolved three heat sources on an **8192³
grid**. A dense binary64 input would occupy **4 TiB**. The Mesh context
peaked at **24.38 MiB** while filtering the compact field twice and
reading the requested observations. Each pass operates on the three
sets of one-dimensional profiles. Only the requested windows expand.

| Grid | Dense FP64 input | Input coefficients | At 8 bytes per coefficient | Measured Mesh context peak |
| --- | ---: | ---: | ---: | ---: |
| 2048³ | 64 GiB | 18,432 | 144 KiB | 6,394,630 bytes |
| 4096³ | 512 GiB | 36,864 | 288 KiB | 12,784,390 bytes |
| 8192³ | 4 TiB | 73,728 | 576 KiB | 25,563,910 bytes |

The input columns are derived. At 2048³ the ratio of input coefficient
counts is **466,034×** rounded. The runs used interval arithmetic and
a 64 MiB context limit. The [capture](specification/evidence/check.txt)
reports context usage per trial. [E17](specification/record.md) records
the peak resident memory of the entire reference process. No dense run
was attempted at these sizes.

At each size the reference checked 222 observations against independent
impulse calculations, including voxel neighborhoods, depth projections
and the total. It also checked excess thermal energy at two material
capacities after each step. Small exact cases compare every cell with
a dense oracle. Application timing and capacity comparisons against
optimized dense sweeps remain planned.

## Read the specification

- [Product](specification/product.md) defines the user experience and
  acceptance requirements for the future application.
- [Mathematics](specification/mathematics.md) derives the algorithms,
  assumptions, counterexamples and costs.
- [Operation inventory](specification/operations.md) maps each required
  feature to construction, checks and comparative cost. The two 2048³
  heat passes use 154,618,822,656 dense versus 110,592 compact tap
  slots in the specified schedules. Both return the same number of values.
- [Proof index](specification/proofs.md) identifies the 98 audited
  declarations, their assumptions and the C correspondence.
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

Expect nine original trial lines marked `ok`, a `thermal ok` summary,
then `physical-zero` and `physical-wrap` with 667 checks each. These
include signed thermal readings, unequal spacings, all three section
orientations, custom filters and off-grid sampling.
A nonzero exit means at least one requirement failed. The counters are
Mesh-tracked peak bytes, charged v1 work units and emitted bytes per
context. The diagonal tests check a rank refusal and exact recovery.
For a bounded repeat on Linux with GNU time and coreutils, use

```sh
(ulimit -v 131072; /usr/bin/time -f '%e s %M KiB' timeout 10 build/reference/check > build/check.txt)
cat build/check.txt
diff -u specification/evidence/check.txt build/check.txt
```

[The oracle](reference/dense.c) and [Mesh checks](reference/check.c)
including the [physical cases](reference/physical.c) and [exact VOL1 energy](reference/exact.c)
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
The checked statements concern rational mathematics, conditional
error and enclosure bounds, and explicit cost models. C correspondence and interval widths are tested independently.

## Scope and distribution

The directories under `src/` and `include/` and the future application
support directories are intentionally empty apart from Git markers.
Only the programs under `reference/` are runnable C checks. Copy this
directory with its [MIT notice](LICENSE) to reproduce the standalone
reference against an installed library. All current fixtures are generated
in the project.
