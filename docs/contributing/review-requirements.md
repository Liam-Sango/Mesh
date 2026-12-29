# Review requirements

Explain the behavior affected by the change and provide the commands and
results that support it. Identify applicable checks you could not run.
Include the following evidence where it applies.

- **Public contracts.** Identify affected declarations, request schemas,
  status codes, guarantees and resource limits. Explain any migration and
  check the [compatibility policy](../../RELEASE_NOTES.md#version-and-compatibility).
- **Implementation.** Cover changed success and failure paths. For planner
  changes, compare equivalent fused and unfused results and check that
  requested intermediates stay available. For memory or resource changes,
  cover refusal and cleanup. Choose checks from the
  [test guide](../development/testing.md).
- **Mathematics.** State the guarantee and provide an independent check of
  the changed result. See [mathematical contributions](mathematical-contributions.md).
- **Performance.** Give the revision and build, case, scale, seed and measured
  boundary so the comparison can be repeated. Follow the
  [benchmark methodology](../performance/methodology.md).
- **Documentation.** Check changed links, examples and any generated
  outputs. Follow the [documentation workflow](../development/documentation.md).

Use the [private security process](../../SECURITY.md) for suspected
vulnerabilities.
