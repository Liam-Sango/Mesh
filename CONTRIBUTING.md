# Contributing to Mesh

The [MIT License](LICENSE) applies to Mesh source and documentation. By
submitting a contribution, you agree to license it under the same terms.
See the [code of conduct](CODE_OF_CONDUCT.md) for participation and the
[security policy](SECURITY.md) for suspected vulnerabilities.

## Report an issue

Search existing reports and open an issue with the appropriate template.
Include the Mesh revision, compiler and version, platform, build flags,
and static or shared linkage. Attach a small C example or exact commands
and describe the expected and observed behavior. For an operation or
planner issue, include the operation or implementation ID, input format,
requested guarantee, relevant limits, and returned status or diagnostic.
For performance reports, include the case, scale, seed, and measured
boundary. See [GitHub Issues](https://github.com/Liam-Sango/Mesh/issues)
and the [benchmark methodology](docs/performance/methodology.md).

## Prepare a change

- Check the [source guide](docs/development/architecture.md) for the owning
  module. Public declarations live under `include/mesh/`.
- For a kernel or planner change, compare small results with an independent
  calculation and exercise applicable refusal and cleanup paths. Follow the
  [specialist checklist](docs/development/implementing-specialists.md).
- For public contract changes, check the [compatibility policy](RELEASE_NOTES.md#version-and-compatibility)
  and update the affected reference and examples. Follow the
  [documentation workflow](docs/development/documentation.md) for generated
  tables.
- Keep the review focused. In the pull request, describe the affected
  behavior and include the commands and results for the checks you ran.

## Verify locally

Run these commands from a source checkout with Make, a C11 compiler and
Python 3.10 or later.

```sh
make -j1 test-quick
make -j1 test
```

Use the [test guide](docs/development/testing.md) to choose focused,
sanitizer, compatibility, and installed-consumer checks for the change.
