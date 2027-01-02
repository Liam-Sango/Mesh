# Mesh Acoustics

**G2 specification, Lean proofs and minimal C references.** The
flagship reference advanced a **16,384 × 16,384 acoustic field** for
eight steps with **24 MiB of rolling pressure buffers**. An incoming
pulse passes through slits in a repeating barrier. At a microphone
just inside the shadow, sound first arrives one step later than in
the open control.

The medium, rigid screen and source sheet repeat every 1,024 cells in
both directions. The field has 268,435,456 logical sites. Mesh updates
one representative per translation class and uses the resulting field
at the next step, including propagation across seams. Every grid point
keeps its original spacing, clock and discrete equation. A single isolated
source or a changed aperture can break this symmetry.

| Eight steps, same physical scene | Full-grid stencil, derived | Mesh reference, executed |
| --- | ---: | ---: |
| New pressures per step | 268,435,456 | 1,048,576 |
| New pressures over the run | 2,147,483,648 | 8,388,608 |
| Three signed 64-bit pressure buffers | 6 GiB | 24 MiB |
| Two pressure levels carried between steps | 4 GiB | 16 MiB |

The **256× reduction** applies to spatial pressure evaluations and
equal-layout pressure storage. The [flagship run](specification/evidence/flagship.txt)
used integer numerators with a common exact scale. Linux reported
32,236 KiB peak RSS for the bounded verification command. The Mesh
context peak was 4,045,706 bytes. These scopes overlap. The full-grid
column is calculated. An optimized solver may reuse history storage.

## What was checked

- The flagship checks every new representative pressure against an
  independent flux calculation. The microphone at (15,874, 15,362)
  reads exactly 130249344/4294967296 Pa at step eight.
- [Small references](specification/evidence/check.txt) compare an open
  path with a slotted screen at 2,560 Hz and test cancellation,
  absorbing boundaries and energy balance in a layered 3D room.
- A separate ten-step 128 × 128 case compares both pressure levels
  at **every logical cell** to a conventional full-grid solver.
  All 360,448 exact comparisons passed, with 640 Mesh pressure
  updates versus 163,840 conventional updates.
- The [parameter-driven reference](reference/experiment.c) constructs
  physical rows from density, speed, boundary types and two source
  schedules. Twelve runs matched an independent first-order solver at
  every site and oriented face. Energy residuals were exactly zero.
  The screened/open pressure-squared ratio at 0.5 Hz was 225/21481.
  Local edits forced full-width recovery with no spatial savings.
  Two square-wave edits use their recorded source samples for the
  transfer calculation. Drives of amplitude 5 and 1/3 require different
  initial scales, 1 and 15. Both give the same exact transfer $3i/2560$
  with the pulse off. The spectral tests also reject a corrupted
  polynomial inverse and check retry and refusal of numerical previews.
- The [wide pressure check](reference/wide.c) continues both 512²
  scenes through 32 steps. At step 16, 24 screened pressures already
  need numerators outside signed 64-bit range. Mesh returns exact
  integers that feed the next gather and history update. Both layers
  match an independent staggered full-grid solver at every step.
  This checks the propagation and ordered probes of T20. Its complete
  energy, spectral, movie and file workflow remains planned.

The [application specification](specification/product.md) requires
interactive experiments, field and animation export, frequency sweeps,
energy measurements, restart and a common-budget capacity comparison.
Those features and application performance tests await implementation.
No 16,384² dense timing or application speedup is claimed.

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

To repeat the larger check separately, use the same environment.

```sh
make -s -C reference flagship CFLAGS="-O2 -Werror" > build/flagship.txt
diff -u specification/evidence/flagship.txt build/flagship.txt
(ulimit -v 131072; /usr/bin/time -f '%e s %M KiB' timeout 240 build/reference/flagship)
```

The captures use Linux x86-64 and static Mesh. Accounting may differ on
other builds. Require successful exit, matching dimensions, exact pressures and
complex sums. See T17 for the separate energy diagnostic tolerance. The check also tries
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
- [Operations](specification/operations.md) connects each required calculation to the checks and costs.
- [Mathematics](specification/mathematics.md) derives propagation, admissibility, storage and limitations.
- [Proofs](specification/proofs.md) maps the mathematical claims to the Lean development.
- [Specialist mapping](specification/specialists.md) identifies the actual Mesh work and data layout.
- [Architecture](specification/architecture.md) defines interfaces, packaging and lifecycle.
- [Verification](specification/verification.md) separates present checks from future comparisons.
- [Record](specification/record.md) links claims, evidence, independent review and authorization.

Copy this directory with its [MIT license](LICENSE). Reserved application
directories contain only Git markers. The generated reference cases
need no downloaded data. Only the references contain runnable C code.
