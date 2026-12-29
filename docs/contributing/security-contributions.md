# Contributing a security fix

General hardening, documentation and test infrastructure can use the
[ordinary workflow](development-workflow.md) when the change reveals no
suspected vulnerability. If in doubt, ask privately first.

Start with the [security policy](../../SECURITY.md) if the issue has not
been reported. Use the existing private thread if you are already working
with the maintainer on it. Agree on the target revision and a private review
channel before exchanging patch material.

Share the minimal patch and focused regression check through the private
advisory, its temporary private fork if available, or another private channel
agreed with the maintainer. Include the affected revision, expected behavior,
and verification commands and results. Keep evidence, patch branches, test
fixtures, and logs in the approved channel. Check where CI, review tools,
and artifacts publish before running them. Public forks and ordinary
`development` pull requests are suitable once the maintainer has cleared the
material for disclosure.

The maintainer coordinates review, release or backport, disclosure timing,
and credit with the reporter and contributors. See
[vulnerability triage](../security/triage.md).
