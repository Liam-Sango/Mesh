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

## What the ten-step simulation demonstrated

Mesh advanced a **128 × 128 pressure field by computing 64 new pressures
per step**. The array contains 16 × 16 repeats of an 8 × 8 tile. Each
step applies the source, damping and wave propagation to that tile,
including interactions across its edges. The resulting compact state
feeds the next step directly.

| Array reference | Conventional full-grid stencil | Mesh |
| --- | ---: | ---: |
| Logical grid | 128 × 128 | 128 × 128 |
| Pressure values retained across two time levels | 32,768 | 128 |
| New pressures computed per step | 16,384 | 64 |
| New pressures computed over ten steps | 163,840 | 640 |

The simulation used **256× fewer spatial pressure updates**. Both time
levels matched the independent full-grid calculation exactly at every
coordinate, initially and after each step. All 360,448 comparisons passed.

The full-grid reference allocates **256 KiB** for its two 64-bit pressure
arrays alone. The [recorded Mesh context peak](specification/evidence/check.txt)
for this case was **89,458 bytes** (87.4 KiB), including the sparse
operator and working state. These figures cover different allocations.
The 256× factor describes pressure updates and retained values. Whole-process
memory and elapsed time will be measured separately in the application.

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
