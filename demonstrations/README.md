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

## Specification packages

**The G1–G6 specification packages are complete and independently
reviewed.** Each project contains a product definition, mathematics,
Lean proofs, C references and evidence. The order below follows the
specification work. Full application development awaits owner approval.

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
`901a2f9951897fe2abc451be94e1ccdb9ab973e4` applies the same
review to all six projects. Follow the values from the input through
the Mesh and host operations to the final observation. Check the
representation changes, ordering, decisions and refusals as well as
the headline case. The linked records identify the tested inputs,
derivations, observed results and limitations.

| Operation inventory | Comparison at the declared boundary | Where the advantage ends |
| --- | --- | --- |
| [G1 Volume](volume/specification/operations.md) | [2048³ input](volume/specification/record.md) uses 18,432 coefficients for 8,589,934,592 logical entries, about **466,034×** fewer input slots. | Full export still writes every voxel. Individual reconstructed samples can cost more. |
| [G2 Acoustics](acoustics/specification/operations.md) | [Eight steps at 16,384²](acoustics/specification/record.md) require 8,388,608 representative pressure updates for 2,147,483,648 full-grid updates, **256×** fewer. | An edit that breaks the symmetry can require every site. Frequency analysis and frame output have separate costs. |
| [G3 Inference](inference/specification/operations.md) | [Radial57](inference/specification/record.md) has 224 local coefficients for a joint table with $2^{57}$ entries, about **6.43 × 10¹⁴** times as many joint slots. | Intermediate tables depend on the graph and query. The small evidence-migration example takes more arithmetic than direct enumeration. |
| [G4 Structures](structures/specification/operations.md) | [Bridge512](structures/specification/record.md) uses 57,344 prepared scalar probe operations against a sparse substitution floor of 95,150,080, over **1,659×** fewer. | The same comparison including a full field at every setting gives about 11.61×. The small guided case loses after setup. |
| [G5 GPT](gpt/specification/operations.md) | Through training, restart and inference, [Expanded and Combined](gpt/specification/record.md) retain 1,024 coefficients per 65,536-square attention operator. Its exact expansion has 4,294,967,296 entries, a **4,194,304×** ratio. | The ratio applies to one operator in Expanded and nine in Combined. The rest of the model, optimizer state, activations and runtime storage have separate costs. |
| [G6 Analytics](analytics/specification/operations.md) | [Retail320](analytics/specification/record.md) has 320,000,000 transactions and 100,000 distinct payloads. At 64 bytes per tuple this gives **3,200×** fewer payload bytes. | Membership, query state and output are separate. A stream can avoid materializing the flat table. Unique rows erase the grouping advantage. |

These are six different mathematical comparisons. Each uses the same
problem and observations on both sides. Logical dense sizes and direct
schedule counts can be derived without allocating the largest conventional
case. Whole-application timing, throughput, peak memory and maximum
validated size require separate measurements. No application is assigned
or accepted by this review.

## GR7–GR8 · Specification review, 2027-01-02

**Ready for owner review.** The combined specification snapshot is
`e7571e2b482677fbf7dc1efbfac180a363d566d7`. It contains
the six packages, the G0 contract and their independent review records.
The corrections start from `6a651cfbe7f21d2ecd98d6236577bf18cd40ece5`.
The Mesh library and its installed interface are unchanged.

Independent Astra reviewers at Extra High checked clean exports on a
shared Linux x86-64 host with Lean 4.36.0 and static Mesh 1.0.0.
They reproduced the seven G0 checks and the project proofs and C
references. Each project record above gives its reviewed revision,
specific findings, rechecks and limits. The combined source, data,
proofs and evidence match the reviewed trees at
`6b58626ba11585993f9360c9cf8fa2c785aa7b8b`. The subsequent project
edits record the decisions and name additional helper lemmas in
the G5 and G6 indexes.

The integration check matched the 1,216 project audit entries to
their retained reports and verified the digests of 46 evidence files.
To reproduce a package, export its directory from the named snapshot
and follow its README with a separately installed Mesh. Run the Lean
build and audit from a clean copy. Compare the deterministic results
under the rules in its verification plan. Timings depend on the host.

The [approval and assignment steps](framework/review.md) are open.
A change to a reviewed calculation, guarantee or comparison requires
a new check of the affected evidence before assignment.

## G5-P0–P10 · Practical training extension

The [G5 record](gpt/specification/record.md) extends the GR8 snapshot.
The [Shakespeare references](gpt/specification/practice.md) trained
Expanded (501,952 parameters) and Combined (499,520 parameters), saved
their compact weights and restarted inference in a separate process.
Short paired runs matched conventional evaluation of each model through
updates, validation and resumed generation. Independently trained Standard
GPT answers a separate question about architecture choice.

The 8,192-update campaign belongs to the application phase. The GR8
counts above describe the earlier snapshot. The six current proof
indexes match 1,343 retained theorem reports.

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
