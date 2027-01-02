# Mesh Inference

**G3 specification, Lean proofs and minimal C references.** A supply
feeds eight branches of six loads each. Two loads on the first branch
go dark. How likely is the feeder itself to be unavailable? What changes
when another branch is confirmed live?

The public Mesh API recovered the following exact probabilities on the
57-variable model. The [reference](reference/feeders.c) also changed
and retracted observations, recovered from impossible evidence, and
checked the results against fresh solves.

| Observations | Probability that feeder 1 is unavailable |
| --- | ---: |
| None | 95/2048 |
| One downstream load down | 1520/3473 |
| Two downstream loads down | 24320/26273 |
| Both down and a load on another feeder live | 256/287 |
| One down and another on the same feeder live | 0 |

## What stays compact

| Radial57 | Explicit joint table, derived | Factor input, executed |
| --- | ---: | ---: |
| Variables | 57 | 57 |
| Logical assignments | 144,115,188,075,855,872 | 144,115,188,075,855,872 |
| Coefficient entries | 144,115,188,075,855,872 | 224 |
| Illustration at eight bytes per entry | 1 EiB | 1,792 bytes |

The representation ratio is **approximately 6.43 × 10¹⁴** for this
pairwise tree. Incorporating the root prior into one edge takes the
original 226 coefficients down to 224. The
calculation keeps the same joint law, including zero-weight outcomes.
The C checks use exact rational arithmetic. Prepared messages,
observations, scores and intermediate integers take additional space.
The 57-variable base check reported an 87,404-byte Mesh context peak.
The prepared cache has 444 logical cells and two additional root
slots per channel. No exbibyte table was allocated.

The most likely **complete explanation** also depends on which variables
are in the model. With two loads down, the four-variable network favors
a local feeder outage. In the full network the single most likely
assignment has all 57 components down. Its posterior is 8192/26273.
The [derivation](specification/mathematics.md) shows why summing unseen
branches works for a diagnosis but fails for this question.

The [captured runs](specification/evidence/check.txt) also include a
**1,024-variable** model with evidence on axis 981, a redundant supply
with a three-state output, a most-probable explanation, and a controlled
increase in dependency width. In the nine-state experiment 57 of 72
regional tables were reused. The counts describe one specific schedule.

A conventional solver can also exploit local dependencies. Complete
application timings, measured savings and equal-budget capacity comparisons
await the [planned application](specification/product.md). The C
witnesses have fixed inputs and are the only executable C programs here.

## Reproduce the checks

Use a 64-bit POSIX environment with C11, GNU Make, pkg-config and Mesh
1.0.0 built with its built-ins. Set `PKG_CONFIG_PATH` to the directory
containing `mesh.pc`. Make any shared library discoverable. From this
directory an existing installation is sufficient.

```sh
mkdir -p build
pkg-config --modversion mesh
make -s -C reference check CFLAGS="-O2 -Werror" > build/check.txt
cat build/check.txt
diff -u specification/evidence/check.txt build/check.txt
```

A second fixed [investigation](reference/investigation.c) checks the
six source/output probabilities across two bags, cutset recovery, a
two-coordinate cache boundary, removal and reconnection, signed losses,
prefix explanations and ranking before and after charging for repairs.

```sh
make -s -C reference operations CFLAGS="-O2 -Werror" > build/operations.txt
cat build/operations.txt
diff -u specification/evidence/operations.txt build/operations.txt
```

The [label edit check](reference/migration.c) reads two unnormalized
Mesh totals, 10/3 before evidence and 29/6 after. Their ratio is the
expected likelihood 29/20. The probability of the selected two-state
event stays 17/29 after reordering three state labels and rejecting
five invalid edits.

```sh
make -s -C reference migration CFLAGS="-O2 -Werror" > build/migration.txt
cat build/migration.txt
diff -u specification/evidence/migration.txt build/migration.txt
```

Counts and bytes are for the recorded static Linux build. On another
ABI review counter differences separately. All exact results and the
success exit must match. For a checkout without Mesh installed, first
run these steps here with CMake 3.20 or later.

```sh
cmake -S ../.. -B build/mesh -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build/mesh --config Release -j1
cmake --install build/mesh --config Release --prefix "$PWD/build/prefix"
export PKG_CONFIG_PATH="$PWD/build/prefix/lib/pkgconfig"
```

Use Lean 4.36.0 and the matching Lake in a clean exported copy.
Only the bundled standard library is needed.

```sh
mkdir -p build
(cd formal && lake build && lake env lean Audit.lean > ../build/axioms.txt)
diff -u specification/evidence/axioms.txt build/axioms.txt
```

## Project documents

- [Product](specification/product.md) covers model construction and investigations.
- [Mathematics](specification/mathematics.md) defines the distribution, transformations and costs.
- [Operations](specification/operations.md) traces each calculation to a proof, public route, C test and comparative cost.
- [Proofs](specification/proofs.md) maps the Lean declarations and their assumptions.
- [Specialists](specification/specialists.md) separates public Mesh operations and host code.
- [Architecture](specification/architecture.md) defines the future library, data and driver.
- [Verification](specification/verification.md) specifies executable controls and future acceptance.
- [Record](specification/record.md) tracks evidence, findings and authorization.

Copy the directory with its [MIT license](LICENSE). The application
directories are reserved with markers. No downloaded dataset or
sibling demonstration is needed.
