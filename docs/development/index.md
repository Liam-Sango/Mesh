# Maintaining Mesh

The installed API is the set of public declarations under `include/mesh/`. The private headers, source paths, test fixtures and development tools described here belong to a source checkout.

| Task | Guide |
| --- | --- |
| Trace a call from adapter to kernel | [Architecture and source layout](architecture.md) |
| Review the experimental work model | [Second-generation resource accounting](resource-accounting-v2.md) |
| Find the implementation and a representative test | [Specialist map](coverage.md) |
| Add an application-defined format or operation | [Extension callbacks](../guides/extensions.md) |
| Change an existing kernel or add a route | [Implementation checklist](implementing-specialists.md) |
| Check failure behavior and consumer builds | [Testing](testing.md) |
| Regenerate or audit the manual | [Documentation workflow](documentation.md) |
| Compare against a conventional implementation | [Benchmarking](../performance/benchmarking.md) |

Read the [compatibility policy](../../RELEASE_NOTES.md) before changing a public name, selector, operation contract, layout or guarantee.
