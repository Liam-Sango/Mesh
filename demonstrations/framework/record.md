# Project specification and evidence record

Copy this document to `<project>/specification/record.md`. Replace the
instructions with project data. Use project-relative paths and stable
identifiers. Expand the tables as needed. Keep the record readable by
someone with only the exported directory.

## Identity

| Field | Entry |
| --- | --- |
| Project, stage and short ID prefix | |
| User task and required observation | |
| Current decision and next action | |
| Framework revision and location | |
| Mesh revision, build options and dependency pins | |
| Specification snapshot and inventory | |
| Candidate revision and evidence index | |
| Supported environments and limits | |
| Outstanding questions and owner | |

## Requirements

Use a project prefix and permanent local identifiers. For example,
`APP-F01` may name a functional requirement, `APP-M01` a mathematical
claim, `APP-R01` a route, `APP-T01` a test and `APP-C01` a proposed
advantage. Do not recycle retired IDs. Use lists of IDs for many-to-many
relationships. Link to the definition instead of restating it.

| Requirement | Product or architecture section | Observable acceptance rule | Claims and routes | Tests and evidence | State |
| --- | --- | --- | --- | --- | --- |

Cover functionality, interfaces, numerical behavior, resource handling,
builds, portability, documentation and independent consumption. Distinguish
mandatory requirements from experimental targets.

## Mathematics and public API

Link the project-local `specification/operations.md` and
`specification/proofs.md`. Apply the [operation requirements](operations.md).
Keep the record as an index. Link to the cost, evidence and finding IDs
for each operation. Identify any mandatory reduction, its threshold,
the precise input and output, and its current decision.

| Claim | Equation and premises | Lean declaration and file | Trust report | Reference case and correspondence | State |
| --- | --- | --- | --- | --- | --- |

| Stage or route | Claim | Mapping in specialists.md | Expected registration or host step | Observed route and result | Evidence |
| --- | --- | --- | --- | --- | --- |

Use the mapping in `specialists.md` for ordered inputs, outputs, conversions
and edge conditions. Include the actual data used for the check. Identify
which assumptions are discharged by a proof and which by runtime checks.

## Verification and claims

Record the [preservation contract](preservation.md) locally, including
the fixed inputs, action sequence, state relation, numerical contract,
excluded cases and counterexample. Give separate decisions for fidelity,
capacity, cost and each protected performance measure against the
conventional baseline. Identify the independent oracle and any optional
diagnostics separately.

| Test | Requirement | Case and command | Expected answer, tolerance and limits | Actual result and evidence | State |
| --- | --- | --- | --- | --- | --- |

| Claim | Case and comparator | Quantity, units and boundary | Derivation or observation IDs | Ratio and uncertainty | Disposition |
| --- | --- | --- | --- | --- | --- |

Use **planned**, **passed**, **failed**, **blocked**, **stale** or
**inapplicable with reason** for checks. A future application test remains
planned at specification handoff. Proof and reference checks must already
have results. A claim may be **proposed**, **supported**, **inconclusive**
or **withdrawn**. Identify derived, measured and projected quantities
individually. Record contrary evidence.

## Evidence and reproduction

| Evidence ID | Revision and inputs | Toolchain and invocation | Artifact path or durable location | Digest and reproduction result |
| --- | --- | --- | --- | --- |

Include the clean proof build, axiom checks, minimal reference, actual
routes and reviewer reports. At implementation review add the application
test suite, checkout build, standalone copy, embedding consumer, comparison
data and known limits. Provide an ordered reproduction recipe with required
working directories and prerequisites.

## Findings and decisions

| Finding | Requirement and revision | Severity and evidence | Expected versus observed | Owner and resolution | Reviewer recheck |
| --- | --- | --- | --- | --- | --- |

| Decision and date | Snapshot | Author or reviewer and role | Verdict or explicit approval | Open limits and next action |
| --- | --- | --- | --- | --- |

## Assignment brief

Name the approved snapshot, implementation owner, project directory,
required deliverables, reproduction commands, dependency policy and
decisions requiring escalation. Record the independent reviewer's role
separately. Leave the assignment pending until the owner approves it.
