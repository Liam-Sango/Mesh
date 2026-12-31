# Specification handoff and independent review

[Stage G](../README.md) · [Project record](record.md)

Use the [record](record.md) for one project at a time. Freeze what the
application must do before assigning its implementation. A review is a
recommendation. The project owner decides whether to proceed.

## Responsibilities

| Role | Responsibility |
| --- | --- |
| Specification author | Resolve the user task, mathematics, Lean obligations, minimal reference, product scope and verification plan. |
| Specification reviewer | Independently challenge the assumptions, rerun proofs and the reference and determine whether one engineer can implement the package without inventing requirements. |
| Implementation owner | One dedicated Astra agent at Extra High owns the entire application, tests, build and user documentation. It may organize modules but cannot silently change an approved requirement. |
| Implementation reviewer | A fresh independent Astra agent at Extra High with no authorship role checks the candidate against the approved package and reports findings directly. |
| Integrator and project owner | The integrator verifies corrections and prepares the decision record. The project owner approves the specification and accepts or returns the application. |

Use an independent Astra reviewer at Extra High for the specification too.
Give reviewers the original requirements, exact revisions and reproduction
instructions. They should form their own judgment before reading the
author's conclusions. Record any shared environment or unavailable
toolchain limiting independent reproduction. Reviewers report findings
without editing the candidate under assessment.

## Decision sequence

| Decision | Required evidence before advancing |
| --- | --- |
| Scope agreed | User task, meaningful output, conventional methods, boundaries, unsupported cases and candidate claims identified. |
| Mathematics checked | Definitions, assumptions, pipeline, error and cost obligations in [mathematics](mathematics.md) traced to a clean proof build and reviewed trust report. |
| Reference checked | Minimal conventional and public Mesh calculations run within their envelope. Each [required operation](operations.md) and its compositions have passed, with independent answers and comparative costs. |
| Specification reviewed | Complete [product and engineering package](application.md), [comparison protocol](measurement.md), requirement coverage and reviewer reproduction. Resolve all blocking findings and recheck corrections. |
| Implementation authorized | All G1–G6 packages have completed independent review. Owner approves a named specification snapshot and assignment. Record the decision, exact scope and allowed paths. Stop here without approval. |
| Candidate ready | Implementation owner supplies a complete project and evidence against every approved requirement, including all three build modes. |
| Candidate independently verified | Fresh reviewer reproduces results, challenges claims and checks compatibility. Implementation owner fixes findings. Reviewer rechecks affected evidence against the corrected revision. |
| Application accepted | Integrator verifies preservation, checks performance against the practical conventional baseline on required paired workloads, records the separate capacity result and reconciles the independent verdict. Owner records acceptance. Claims keep their own evidence status. |

G0 is a review of the framework only. At that point check whether the
rules cover all six kinds of projects, are consistent with the repository
and make the above decisions possible. Check the shared [preservation
rule and Lean package](preservation.md). Application proofs, C references
and performance results belong to individual projects.

## Prepare the assignment

Present a self-contained brief with the project record and source files.
Include the exact framework and Mesh revisions, specification snapshot,
proof and reference commands, known constraints, supported platforms,
allowed dependencies and writable directory. Identify the intended
conventional and Mesh methods, required deliverables and any decisions
reserved to the owner.

Use an immutable commit or a manifest of relative paths and content
digests. Keep the snapshot identifier outside the content it identifies
to avoid a self-reference. Verify the recipient can reproduce the clean
baseline before beginning implementation. Give the agent one project
directory. Coordinate shared framework changes separately. Approval to
implement never implies permission to merge, push or publish.

If a requirement proves infeasible, preserve the smallest contrary
evidence, describe the impact and propose a bounded change. Stop the
dependent work. The owner must approve a revised specification before
it replaces the original. Retain earlier decisions, mark dependent
evidence stale and repeat affected proofs, tests and reviews. Changing
a baseline, guarantee, workload or measurement boundary changes the claim.

## Independent checks

For the specification, trace **every** mandatory mathematical operation
in both directions from user output to mathematical claim, Lean statement,
registration or host step, executable C case, cost comparison and application
test. Check the [operation inventory](operations.md) for missing cases.
Recompute the numerical comparisons and distinguish counted work, derived
bounds and measurements. A missing link blocks the decision.
A user-interface requirement may have no theorem. A theorem about storage
may have no time measurement. State the reason for each inapplicable link.

Try to invalidate the main claim. Check for vacuous assumptions, missing
conversions, growth at intermediate stages, precision changes, weaker
outputs, omitted setup and unrealistic comparators. Verify the alternate
case where the structure changes or disappears. Identify any result that
depends on unseen data, a private header or an undeclared external service.

For the implementation, use a fresh build and independent fixtures.
Reproduce all acceptance procedures, including the exported build and
consumer, public API behavior, actual backend selection, mathematical
checks, resource refusals and cleanup. Inspect the code for correctness,
clear module boundaries, documentation, portability and unnecessary
dependencies. Recalculate published ratios from retained evidence and
rerun the cases that support them. Record what could not be reproduced.

## Findings and disposition

Each finding needs an ID, requirement, revision, severity, evidence,
expected behavior, observed behavior, owner, resolution and independent
recheck. A missing required proof, wrong result, unapproved fallback,
unreproducible mandatory check or misleading comparison blocks the
affected decision. An editorial improvement can remain open with an
owner and rationale if it does not affect meaning or reproducibility.

Use **ready**, **changes required** or **unverified** for a review verdict.
Missing evidence is unverified. A negative experimental result can be
valid evidence. If a proposed advantage does not hold, withdraw or narrow
the claim with a recorded decision. This cannot waive a [preservation or
performance gate](preservation.md). If the advantage was an explicit
product requirement, return the project for a scope decision.

After acceptance, G7 reviews the set of applications, G8 reproduces
comparisons under recorded conditions and G9 prepares presentation
material. Neither acceptance nor a successful run authorizes publication.
