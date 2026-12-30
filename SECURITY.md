# Security policy

## Report a suspected vulnerability

Use GitHub's [Report a vulnerability](https://github.com/Liam-Sango/Mesh/security/advisories/new)
form to send a private report to Mesh maintainer Liam Sango. Keep details,
reproducers, and security patches out of public issues, pull requests, and
discussions while the report is confidential.

If the form is unavailable, use an existing private channel to the maintainer.
If you have no private channel, open a blank [GitHub issue](https://github.com/Liam-Sango/Mesh/issues/new)
with a neutral title such as “Private contact request.” Ask only how to reach
the maintainer privately. Keep the title, body, attachments, and follow-up
comments free of vulnerability details.

Once you have a private channel, include the following if available.

- Candidate tag and exact commit, operating system, architecture, compiler, and build options.
- Affected API or operation, prerequisites, and what an affected caller or deployment can observe.
- A minimal reproducer or sanitized diagnostic, relevant input and resource limits, and any known mitigation.
- Disclosure timing constraints and whether you would like credit, with your preferred name or handle.

Remove credentials, personal data, and other sensitive material. Use the
same private thread for follow-up, patch review, and disclosure coordination.
You can submit a report before all the details are known.

## Supported revisions

Report issues affecting the latest stable Mesh 1.x release or the current
`development` branch. The first stable release is
[`v1.0.0`](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0).
Include the exact tag or commit. RC.1 also reports numeric version 1.0.0.
Upgrade prerelease builds to the stable release. There is no long-term
backport commitment. See the [release notes](RELEASE_NOTES.md).

The maintainer uses the private thread to acknowledge and assess reports,
coordinate any fix or mitigation, and agree on disclosure and credit. See
the [security response process](docs/security/index.md).
For ordinary usage questions and public bug reports, see [Support](SUPPORT.md).
