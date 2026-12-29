# Maintaining Mesh

The installed API is the set of public declarations under `include/mesh/`. The private headers, source paths, test fixtures and development tools described here belong to a source checkout.

| Task | Guide |
| --- | --- |
| Trace a call from adapter to kernel | [Architecture and source layout](architecture.md) |
| Find the implementation and a representative test | [Specialist map](coverage.md) |
| Add an application-defined format or operation | [Extension callbacks](../guides/extensions.md) |
| Change an existing kernel or add a route | [Implementation checklist](implementing-specialists.md) |
| Change a charge, capacity bound or reservation phase | [Accounting review checklist](implementing-specialists.md#review-an-accounting-change) and [v2 specification](resource-accounting-v2.md) |
| Check failure behavior and consumer builds | [Testing](testing.md) |
| Regenerate or audit the manual | [Documentation workflow](documentation.md) |
| Propose and review a change | [Contributor guide](../contributing/index.md) |
| Handle a confidential report | [Security response](../security/index.md) |
| Maintain branches and review project settings | [Maintenance](maintenance.md) |
| Prepare a release and publish the manual | [Release process](release-process.md) |
| Compare against a conventional implementation | [Performance and benchmarks](../performance/index.md) |
| Qualify the timing of a change across builds | [Guarded qualification](../performance/qualification.md) |

Read the [compatibility policy](../../RELEASE_NOTES.md) before changing a public name, selector, operation contract, layout or guarantee.
