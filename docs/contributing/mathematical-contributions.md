# Mathematical contributions

State the mathematical problem, accepted input domains and shapes, and
the result's representation. Name the operation and implementation ID
when changing an existing route. Give the assumptions and a derivation
or reference that supports the guarantee.

Keep exact, enclosed and IEEE64 results distinct. For an enclosure, explain
the containment argument and check any promised width separately. For a
numerical method, describe the applicable convergence or error conditions.
State when Mesh should refuse a request, including when the guarantee
cannot be established within the available resources.

Compare a small result with an independent direct calculation. Include
edge cases that exercise the assumptions and applicable refusal paths.
For a planner change, check the same calculation through the routes whose
selection can change. For a resource-accounting change, describe which
phases and inputs determine the bound and check budgets around the
threshold.

Use the [specialist checklist](../development/implementing-specialists.md)
for registration, contracts and resource accounting, and the
[test guide](../development/testing.md) for focused checks and replay.
Update the relevant mathematical explanations and generated references
using the [documentation workflow](../development/documentation.md).
