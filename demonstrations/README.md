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
| G5 | `gpt/` | Train, save and run a generative model | What storage and throughput are possible for the same learned function? |
| G6 | `analytics/` | Load data and answer a changing set of queries | When does reuse pay for constructing and maintaining groups? |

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
