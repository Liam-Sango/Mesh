# Mesh application demonstrations

Stage G asks what a person can compute on a given machine with Mesh.
Each demonstration will be a usable application that can run two ways,
through Mesh and through a conventional implementation. A user should
be able to compare the same task immediately, then take the project out
of this tree and build on it.

The central question is **how large a useful calculation fits on the
same machine**. Each project must show what stays compact through the
calculation, measure the complete workflow at comparable sizes and test
the largest validated workload under a common resource budget. A small
offline run should let a user inspect the result and repeat the comparison.

**G0 defines the specification process.** The [preservation contract](framework/preservation.md)
requires the same mathematical task and observations throughout. Each
package must meet the [mathematical completeness rule](framework/operations.md).
Every core operation requires a Lean proof, a C demonstration and a
resource comparison before implementation. The existing [examples](../examples/README.md) teach the
API and the [benchmarks](../benchmarks/README.md) measure individual
operations. Neither establishes an application result.

## Planned projects

The order is the order of specification work. The names reserve a path
for each project. No algorithm, specialist assignment or performance
target in this list has been approved as a result.

| Stage | Directory | User task | Question to investigate |
| --- | --- | --- | --- |
| G1 | [volume/](volume/README.md) | Process and inspect a scientific field | How large a field stays tractable through a sequence of operations? |
| G2 | [acoustics/](acoustics/README.md) | Simulate propagation and inspect receiver signals | Which excitations and boundaries preserve reusable spatial state? |
| G3 | [inference/](inference/README.md) | Update probabilities as evidence changes | What limits the largest intermediate in exact inference? |
| G4 | [structures/](structures/README.md) | Compare structural changes under load | How much of the solve survives a modification and result recovery? |
| G5 | [gpt/](gpt/README.md) | Train, save and run a generative model | What storage and throughput are possible for the same learned function? |
| G6 | [analytics/](analytics/README.md) | Load data and answer a changing set of queries | When does reuse pay for constructing and maintaining groups? |

## What the specification references establish

The [G0 framework](framework/operations.md) at
`9fee3df7ca249d49d946bb1910a9eede53f4ab1f` passed independent Astra
review at Extra High on 2026-12-31. The reviewer reproduced its seven
Lean checks on a clean export. This revision makes mathematical coverage,
working C compositions and comparative costs mandatory for every core
operation. Independent rechecks are required after corrections.
The linked records identify the reviewed project snapshots, tested inputs,
derivations, observed results and limitations.

| Operation inventory | Comparison at the declared boundary | Where the advantage ends |
| --- | --- | --- |
| [G1 Volume](volume/specification/operations.md) | [2048³ input](volume/specification/record.md) uses 18,432 coefficients for 8,589,934,592 logical entries, about **466,034×** fewer input slots. | Full export still writes every voxel. Individual reconstructed samples can cost more. |
| [G2 Acoustics](acoustics/specification/operations.md) | [Eight steps at 16,384²](acoustics/specification/record.md) require 8,388,608 representative pressure updates for 2,147,483,648 full-grid updates, **256×** fewer. | An edit that breaks the symmetry can require every site. Frequency analysis and frame output have separate costs. |
| [G3 Inference](inference/specification/operations.md) | [Radial57](inference/specification/record.md) has 224 local coefficients for a joint table with $2^{57}$ entries, about **6.43 × 10¹⁴** times as many joint slots. | Intermediate tables depend on the graph and query. The small evidence-migration example takes more arithmetic than direct enumeration. |
| [G4 Structures](structures/specification/operations.md) | [Bridge512](structures/specification/record.md) uses 57,344 prepared scalar probe operations against a sparse substitution floor of 95,150,080, over **1,659×** fewer. | The same comparison including a full field at every setting gives about 11.61×. The small guided case loses after setup. |
| [G5 GPT](gpt/specification/operations.md) | [Expanded attention](gpt/specification/record.md) uses 1,024 factor coefficients for a 65,536-square operator with 4,294,967,296 entries, **4,194,304×** fewer coefficient slots. | The model still learns 501,952 parameters. Actual storage includes descriptors and activations. Matching the same trained model leaves quality against an independently trained ordinary GPT to be tested separately. |
| [G6 Analytics](analytics/specification/operations.md) | [Retail320](analytics/specification/record.md) has 320,000,000 transactions and 100,000 distinct payloads. At 64 bytes per tuple this gives **3,200×** fewer payload bytes. | Membership, query state and output are separate. A stream can avoid materializing the flat table. Unique rows erase the grouping advantage. |

These are six different mathematical comparisons. Each uses the same
problem and observations on both sides. Logical dense sizes and direct
schedule counts can be derived without allocating the largest conventional
case. Whole-application timing, throughput, peak memory and maximum
validated size require separate measurements. No application is assigned
or accepted by this review.

## Specify one application

1. Start a [project record](framework/record.md). Define the user's task,
   required outputs and conventional methods before selecting Mesh routes.
2. Write the [mathematics and Lean obligations](framework/mathematics.md).
   Account for the entire calculation, including the largest intermediate.
3. Complete the operation and proof indexes. Run each calculation and
   its critical combinations in the C references.
   Write the [product and engineering specification](framework/application.md)
   and the [comparison protocol](framework/measurement.md).
4. Have an independent reviewer check the complete package. Resolve the
   findings and obtain approval for the exact specification revision
   before assigning the application. Follow the [handoff and review
   process](framework/review.md) through acceptance.

Complete and review all six packages before assigning any full application.
Specification approval and authorization to implement are separate
decisions. Keep both in the project record.

## Where work belongs

Keep all Stage G work here. `framework/` contains the shared rules. Each
project owns its specification, proofs, reference, eventual application
and documentation. Create directories as they acquire real content. Build
out of tree. Keep local captures, tool caches, downloaded datasets, models
and generated media out of version control unless explicitly selected for
distribution and reviewed for provenance and size.

A project must remain usable when copied alone. Refer to a specific
framework revision in its record and restate the decisions a downstream
user needs locally. Do not require a sibling project, a shared source
directory or the Mesh checkout to use an exported project.

After individual acceptance, G7 checks independent builds and consistency
across applications. G8 reproduces comparative results. G9 selects
demonstrations, plots and animations for presentation. Each published
number must lead back to a defined workload, a comparator and evidence.
