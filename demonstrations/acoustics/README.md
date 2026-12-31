# Mesh Acoustics

**G2 specification, Lean proofs and small C reference.** The proposed
application simulates driven acoustic pressure in a two-dimensional
medium. The full solver, viewer and performance comparisons are pending.

Imagine an array of synchronized transducers in a periodically repeated
medium. Pressure can cross the edge of a repeating cell. When the medium,
excitation, boundaries and both initial pressure levels have the same
period, one cell of the array determines the full evolution. The calculation
keeps the original grid spacing, time step and propagation law. A single
isolated transducer generally destroys that equivalence.

The reference runs exact wave updates through Mesh and compares **every
cell of both pressure levels at every step** with a separate full-grid
stencil. Its largest case has 16 × 16 identical repeats.

| Ten-step reference | Whole domain | One repeating tile |
| --- | ---: | ---: |
| Grid | 128 × 128 | 8 × 8 |
| Pressure slots at two levels | 32,768 | 128 |

**256× fewer pressure slots** is a derived count for one retained
two-level state versus the full grid. It excludes the simultaneously
live replacement vector during a Mesh update. A conventional program that exploits the same periodicity can use the
same number. Matrix storage, forcing, integer width, scratch space and
outputs count separately. No application speed or peak memory advantage
has been established.

## Reproduce the reference

Use a 64-bit POSIX environment with a C11 compiler, GNU Make, pkg-config
and an installed Mesh 1.0.0 with built-ins. Set `PKG_CONFIG_PATH` to the
directory containing `mesh.pc` and make any shared library discoverable.
Run from this directory.

```sh
mkdir -p build
pkg-config --modversion mesh
make -s -C reference check CFLAGS="-O2 -Werror" > build/check.txt
cat build/check.txt
diff -u specification/evidence/check.txt build/check.txt
```

The capture uses Linux x86-64 and static Mesh. Accounting may differ on
other builds. Each case must still print `ok` with the same dimensions,
nonzero count and number of pressure comparisons. The check also tries
to invalidate the period and verifies cleanup. See [verification](specification/verification.md).

For a checkout without an installed Mesh, first run these commands here
with CMake 3.20 or later. An exported copy needs only the installation.

```sh
cmake -S ../.. -B build/mesh -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build/mesh --config Release -j1
cmake --install build/mesh --config Release --prefix "$PWD/build/prefix"
export PKG_CONFIG_PATH="$PWD/build/prefix/lib/pkgconfig"
```

## Reproduce the proofs

Use the pinned Lean 4.36.0 and matching Lake in a fresh copy. The only
imports outside the package are from the bundled standard library.

```sh
mkdir -p build
(cd formal && lake build && lake env lean Audit.lean > ../build/axioms.txt)
diff -u specification/evidence/axioms.txt build/axioms.txt
```

## Project documents

- [Product](specification/product.md) defines the future simulation, outputs and acceptance criteria.
- [Mathematics](specification/mathematics.md) derives propagation, admissibility, storage and limitations.
- [Specialist mapping](specification/specialists.md) identifies the actual Mesh work and data layout.
- [Architecture](specification/architecture.md) defines interfaces, packaging and lifecycle.
- [Verification](specification/verification.md) separates present checks from future comparisons.
- [Record](specification/record.md) links claims, evidence, independent review and authorization.

Copy this directory with its [MIT license](LICENSE). Reserved application
directories contain only Git markers. The generated reference cases
need no downloaded data. The reference is the only runnable C program here.
