# Mathematical completeness before application work

[Stage G](../README.md) · [Preservation](preservation.md) · [Evidence record](record.md)

**Every mathematically distinct operation in a required workflow must
have a completed Lean argument, a working C11 demonstration and a
comparative resource account before the specification is ready.** The
engineer receiving a project should be able to implement the application
without inventing an algorithm, accuracy rule or comparison method.

## Identify the operations

Start from each user action and trace back from every required answer,
decision and diagnostic to the original inputs. Identify the conventional
calculation first. Include preparation, validation that determines the
mathematical domain, changes of basis or units, transformations, branches,
reconstruction, analysis and the state carried into later actions. Cover
host calculations as well as public Mesh calls. A helper that selects a
winner, decides that a denominator vanishes or certifies a physical model
can change the answer and belongs in this inventory.

Separate operations when the law, representation invariant, admissible
domain, accuracy rule or cost changes. A single general theorem and
parameterized fixture may cover many cases. Show the substitution and
test distinct branches, including seams, ties, invalidation or refusals
where relevant. A new dimension alone need not imply a new algorithm.
Do not count procedures, theorems or test cases as a proxy for coverage.

Use `specification/operations.md` in each project. Assign stable operation
IDs and include a reverse mapping from all mandatory functional IDs. Mark
engineering-only requirements with the application test that covers them.
The following fields may be spread over linked tables keyed by operation.

| Field | Required at specification review |
| --- | --- |
| Task | Feature, equation, admissible inputs, required observations, units, shape and order. |
| Construction | Conventional algorithm, compact representation, how to produce it, owners and actual public registration IDs or named host steps. |
| Formal evidence | Named theorems in `specification/proofs.md`, instantiation, assumptions, proof of composition, accuracy and checks of the premises. |
| Executable evidence | Named C fixture and source, independent oracle, passing observation and evidence ID. Include an adverse case where applicable. |
| Comparative cost | Mathematical units, both schedules, intermediates, work, storage, conditions for reuse, required output and result of the comparison. |
| Decision | Passed, failed, blocked or unverified with reason. Separate application delivery tests and measured claims. |

## What constitutes evidence

1. **Prove the calculation.** Follow [the mathematics contract](mathematics.md).
   Define the operator independently of the desired result. Prove its
   meaning, validity through successive operations and readout. A proof
   that identical inputs give identical outputs for an arbitrary function
   only establishes transport. Also prove that the actual function computes
   the required result. Establish attainable premises, with a concrete
   instance where necessary. For interval or approximate paths, prove
   the error implication and how the algorithm obtains its bounds.
2. **Run the calculation.** Demonstrate the method on a small, nontrivial
   instance in C. Use the public Mesh path for every credited Mesh operation.
   Pass actual produced values through conversions into their consumers.
   Compare with an independent direct calculation or a derived oracle.
   Expected answers, supplied intermediate tables and external scripts
   can cross-check the result. They cannot replace the construction being
   demonstrated. A reduced fixture must retain the relevant coupling,
   precision, control flow and representation. Run the named flagship at
   the scale needed to support its claim.
3. **Establish what changes.** Follow [the measurement contract](measurement.md).
   Compare like observations under the same mathematical contract. Give
   counts or proved bounds for both schedules, including preparation,
   repeated work, retained state, largest intermediates, conversions and
   output. Connect the formulas to executed dimensions, routes and checks.
   Record the gain, parity, loss or conditional crossover for each stage.
   When a ratio has no meaningful denominator, give absolute costs.
   Count shared work once in a composed total. Never multiply independent
   stage ratios to obtain a pipeline speedup.
4. **Check the claim.** Prove every advertised reduction in its named
   resource at the stated workload, or supply the prescribed paired
   evidence for a measured claim. A mandatory target must pass at its
   original boundary. A stage with no savings must remain visible. It
   does not invalidate a separate reduction elsewhere. UI, report
   generation, build integration, production file I/O and full-application
   benchmarking can wait for implementation. The mathematics of what the
   files and UI represent cannot.

## Project-specific checks

Use these as minimum challenges alongside each project's full inventory.
All six workloads have specification references. Check each numerical
claim against its own operation inventory and evidence record. Reproduce
the headline case and exercise the transitions that can change its
answer, even when the headline case never enters those branches.
Application performance and capacity retain their separate gates.

| Project | Essential calculation and limits |
| --- | --- |
| G1 Volume | Preserve the complete field through filters, differential and resampling branches, integrals and energy. Check the 2048³ rank-three input ratio of $2048^2/9$ (about 466,034×), evolution work and output costs separately. |
| G2 Acoustics | Preserve the physical model, propagation and analysis through boundary and source changes. Demonstrate 256× fewer spatial pressure updates on the 16,384² array. Account separately for retained layers, velocity, energy, spectral work and export. |
| G3 Inference | Preserve the complete joint law through evidence changes and inference. Demonstrate $2^{57}/224$ (over $6\cdot10^{14}$) for joint versus local input slots. Include cache widths, invalidation, scores, conditionals and explanation recovery separately. |
| G4 Structures | Preserve the assembled mechanical problem through reduction, corrections and recovery. Require at least 601× lower repeated probe arithmetic on the named bridge. Account for preparation, coupled edits, sensitivities and full recovery separately. |
| G5 GPT | Demonstrate the 4,194,304× structured operator weight-storage target against its exact expansion. Include contractions, gradients, training updates, inference, decisions and resume under the same learned function and training semantics. Separate operator, model and working storage. |
| G6 Analytics | Demonstrate the 3,200× grouped payload target while preserving records and query semantics. Include changes of groups, joins, aggregates, invalidation and output costs. |

## Release to the implementation engineer

The independent reviewer must check every operation, rerun the proofs
and C references, reproduce the reductions and challenge each critical
boundary. Missing mathematics, missing executable correspondence or an
unestablished mandatory reduction blocks handoff. A planned application
test cannot close that gap. Retain historical findings, identify revised
evidence and obtain a fresh decision for the new snapshot under the
[review protocol](review.md).
