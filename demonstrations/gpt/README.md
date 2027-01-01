# Mesh GPT

G5 specifies a four-block, byte-level NanoGPT and includes executable
C11 references for training, validation, replay and generation. The
product library and application are reserved for a separate implementation
decision. The references use the public installed Mesh library and a
[small real text corpus](datasets/guide.txt) from the Mesh manual.

## What the network actually uses

In one attention head the learned operator is a product of four 16×16
matrices. The projected queries and keys are nonlinear functions of
actual token embeddings. Mesh applies the operator to each key and
contracts the result with subsequent queries. The scores feed
softmax, the training loss, gradients, optimizer and next-byte decisions.
Removing any one of the four factors changes the observed loss. All
four receive a gradient.

| Same operator | Conventional array | Factors |
| --- | ---: | ---: |
| Rows × columns | 65,536 × 65,536 | 65,536 × 65,536 logical |
| Coefficients | 4,294,967,296 | 1,024 |
| At four bytes per coefficient | 16 GiB | 4 KiB |
| Coefficient count ratio | **4,194,304×** | 1× |

The byte row illustrates equal-width storage. Even a binary64 expansion
can round a learned product. The [numerical contract](specification/mathematics.md)
requires certification at the shared score and projection stores.
The [proof](formal/GPT/TensorCosts.lean) covers every entry and the
contraction. The [scale check](specification/evidence/scales.txt)
constructs the full operator in Mesh without allocating that dense
array. Its interval-format W reports 106,624 stored bytes. The
whole Expanded model learns 501,952 parameters. No arbitrary dense
checkpoint compression or free four-billion-parameter training is implied.

The [paired runs](specification/record.md) distinguish a smaller explicit
matrix comparison, the full-width explicit-feature comparison, host-only
diagnostics and independent Standard GPT training. The latter is a
quality check on different learned functions. The first R=2 quality
screen missed its threshold. Read the follow-up and timing limitations
before interpreting a speed or quality claim.

## Equivalent execution schedules

[Three-way checks](specification/schedules.md) start from the same
weights and compare conventional evaluation, Mesh's built-in
operations and a batched schedule using Mesh's public extension API.
At context 256 they check all 32,896 specialized causal scores and all
122,880 structured feed-forward outputs in separate models, including
replay, gradients, AdamW state and decoding after restore. The schedule
retains intermediates for training. It reduces the two R=2 maps from
92,160 to 64,512 nominal multiplications per token including reverse,
before interval arithmetic and any refinement. It also needs extra
tape storage. These counts describe the changed operations only.

## Reproduce locally

Run from this directory with an installed Mesh 1.0.0, all built-ins,
64-bit POSIX C11, libm, Make and pkg-config. Set `PKG_CONFIG_PATH` to
the install's pkg-config directory. No training download, Python,
graphics or network required. First verify the [input and retained
evidence](specification/evidence/SHA256SUMS). On Linux use

```sh
sha256sum -c specification/evidence/SHA256SUMS
pkg-config --modversion mesh
make -s -C reference check
make -s -C reference scales
make -s -C reference routes
make -s -C reference pilot
make -s -C reference practical
make -s -C reference control
make -s -C reference statistics
make -s -C reference generate
make -s -C reference schedules
```

The check compares complete short tapes, gradients, parameters and
decisions. Scales includes an extra million-coordinate stress test.
Routes exercises seven alternative compositions. Pilot, practical
and control measure training, cached inference and validation, including
adverse results. Statistics exercises acceptance decisions and recounts
the retained captures. Generate compares greedy and sampled 64-byte
continuations on all three trained models and reports the raw bytes in
hex. Schedules needs a wider `long double` with at least 64 significand bits.
The retained near-boundary regression uses the Linux x86-64 arithmetic
profile in [the record](specification/record.md). Allow 512 MiB resident
for this comparison. Run `make -s -C reference all` for all nine. For timing, use a
single worker and no other benchmark jobs. Expect the timing and
memory counters to vary. See [how to compare](specification/verification.md).
The fixed regression programs use the included bytes. Do not replace
their corpus to reproduce the recorded evidence.

For a local installation from a Mesh checkout only, first run

```sh
cmake -S ../.. -B build/mesh -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DMESH_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_LIBDIR=lib
cmake --build build/mesh -j1
cmake --install build/mesh --prefix "$PWD/build/prefix"
export PKG_CONFIG_PATH="$PWD/build/prefix/lib/pkgconfig"
```

The proofs are independent. With Lean 4.36.0 and its bundled Lake and
Std, on a clean export run

```sh
mkdir -p build
(cd formal && LEAN_NUM_THREADS=1 lake build && lake env lean Audit.lean > ../build/axioms.txt)
diff -u specification/evidence/axioms.txt build/axioms.txt
```

## Implementation package

- [Product, three models and planned commands](specification/product.md)
- [Mathematical construction and numerical semantics](specification/mathematics.md)
- [Operations, costs and crossovers](specification/operations.md)
- [Checked proof obligations and assumptions](specification/proofs.md)
- [Mesh registrations and host work](specification/specialists.md)
- [Architecture, snapshot and integration](specification/architecture.md)
- [Tests and application performance gates](specification/verification.md)
- [Evidence, findings and decision](specification/record.md)

The project exports with its [MIT license](LICENSE). Application
directories contain markers only. No changes to the Mesh library are
needed to run this reference.
