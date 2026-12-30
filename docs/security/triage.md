# Vulnerability triage

## Intake and assessment

1. Acknowledge the report in the private thread. Confirm the revision and
   environment, ask for missing evidence, and agree on how to share progress.
   Track the report and its disposition in that thread.
2. If details are posted publicly, ask the reporter to move to private
   reporting. Remove or redact sensitive material where repository controls
   permit, avoid restating it, and account for what has already been exposed
   when planning the response.
3. Assess the stated behavior against the API contract and the way affected
   callers use Mesh. Record the affected operation, reachable inputs,
   prerequisites, observable impact, and any isolation or resource limits that
   change exposure. Verify the behavior in an isolated environment with
   sanitized inputs and check the published candidate and current
   `development` revision. Record what is confirmed, unknown, or unaffected.
4. Prioritize by impact and reachability. Consider confidentiality, integrity,
   availability, and whether there is evidence of public exposure. Track
   duplicates together in maintainer records. Reply to each reporter in
   their own thread without sharing another reporter's identity or evidence.
   Ask before moving an ordinary defect to a public issue and agree on what
   can safely be shared.

## Remediation and release

1. Agree on a minimal fix or mitigation and record the planned target
   revisions. Keep code, tests, logs, commit messages, and review private
   while they reveal the issue.
2. Validate the fix against the reported behavior with a focused regression
   check. Verify affected configurations and relevant API, error, and
   resource-limit behavior. Record the commands, expected and actual results
   privately. Invite reviewers only when needed and through the private channel.
3. Prepare the fix for `development` and a fixed candidate on `master`
   when a published candidate is affected. If the current development patch
   depends on unrelated changes, assess a minimal backport and verify it
   separately on the candidate's release base. Publish a new candidate tag
   for a release fix. Keep the original tag intact. Use the
   [maintenance process](../development/maintenance.md) for release
   verification and record any affected revision that will remain unpatched.

## Coordinated disclosure

Agree on disclosure timing, planned credit, and any sensitive details to
omit with the reporter. If the issue is already public or users need an
urgent mitigation, assess what can be shared safely and notify the reporter
through the private thread.

Coordinate the public fix, release notes, and GitHub advisory so users can
identify the update as it becomes available. State the impact and
prerequisites, affected and fixed revisions, upgrade or mitigation steps,
and agreed credit. Request a CVE through GitHub when appropriate. Verify
that advisory links and release artifacts point to the fixed revision and
record the disposition in the private thread.
