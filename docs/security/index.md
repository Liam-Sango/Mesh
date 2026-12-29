# Security response

[SECURITY.md](../../SECURITY.md) is the public entry point for suspected
vulnerabilities and lists the revisions covered by the reporting process.
Liam Sango owns report intake, patch and release decisions, and disclosure.
See [maintainers](../../MAINTAINERS.md) and [governance](../../GOVERNANCE.md).

- [Report intake and triage](triage.md)
- [Confidential patch contributions](../contributing/security-contributions.md)
- [Branch and release maintenance](../development/maintenance.md)

Keep the report, evidence, affected revision assessment, fix, and disclosure
discussion in the private advisory or an agreed private channel. A public
advisory should give users enough information to identify affected revisions,
upgrade or mitigate, and find the verified fix.

## Runtime safety

- [Threat model and caller obligations](threat-model.md)
- [Memory safety contract](memory-safety.md)
- [Allocation and ownership inventory](ownership.md)
- [Callback and concurrency boundaries](trust-boundaries.md)
- [Review and verification](verification.md)
