# Contributing to Mesh

Open ordinary pull requests against `development`. Liam Sango
(@Liam-Sango), the sole maintainer, decides what merges and controls promotion
to `master`. See [governance](GOVERNANCE.md) and the
[contributor guide](docs/contributing/index.md).

The [MIT License](LICENSE) applies to Mesh source and documentation. By
submitting a contribution, you agree to license it under the same terms.
Follow the [code of conduct](CODE_OF_CONDUCT.md) and report suspected
vulnerabilities privately through [SECURITY.md](SECURITY.md).

## Report an issue

Search existing reports and use the appropriate issue template. For a bug,
include the Mesh revision, platform, compiler version, build flags and
linkage. Supply a small C example or exact commands and describe the
expected and observed behavior. For an operation or planner issue, include
the operation or implementation ID, input format, requested guarantee,
relevant limits and returned status or diagnostic. For performance reports,
include the case, scale, seed and measured boundary. See
[GitHub Issues](https://github.com/Liam-Sango/Mesh/issues) and the
[benchmark methodology](docs/performance/methodology.md).

## Prepare a pull request

Follow the [development workflow](docs/contributing/development-workflow.md)
and use the [review requirements](docs/contributing/review-requirements.md)
to choose checks. Describe the affected behavior, compatibility impact and
verification results in the pull request.
