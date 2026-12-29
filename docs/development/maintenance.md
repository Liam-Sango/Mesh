# Maintaining the public repository

[Governance](../../GOVERNANCE.md) assigns merge, disclosure and release
decisions to the [maintainer](../../MAINTAINERS.md). Mesh is public. Treat
issues, branches, pull requests, workflow output and uploaded artifacts as
public material.

## Route incoming work

| Incoming work | Maintainer action |
| --- | --- |
| Usage question | Use the [support guide](../../SUPPORT.md). Turn recurring misunderstandings into examples or documentation fixes. |
| Defect or proposal | Confirm the affected revision and expected behavior. Agree on scope before asking for a large implementation. |
| Ordinary pull request | Check the base is `development`, review the [evidence](../contributing/review-requirements.md) and request missing tests or documentation. |
| Dependency update | Review the upstream changes, action permissions or renderer requirements and test the affected workflow. Check the base branch even for automated requests. |
| Suspected vulnerability | Move directly to [private triage](../security/triage.md). Keep confidential patches and test cases out of the public development workflow. |
| Conduct concern | Follow the [code of conduct](../../CODE_OF_CONDUCT.md). Keep personal information private. |

## Integrate and promote

1. Check the proposed diff and relevant CI results on the latest review
   revision. Review workflows and build scripts before running outside code.
   Do not expose secrets or grant write access to untrusted jobs. Explain
   changes requested or the reason for closing an ordinary contribution.
2. Integrate accepted work into `development`. For a release, compare the
   complete branch difference against `master`, including packaging and
   generated files. Review compatibility, migration notes and known issues.
   Open a promotion pull request to `master` and satisfy its required checks.
3. Verify the resulting `master` commit. Record the exact revision and the
   checks that ran on it. Follow the [release process](release-process.md)
   when a release or manual deployment is approved. A merge alone does
   neither.

For an urgent security fix, coordinate the first public change with
[disclosure](../security/triage.md#coordinated-disclosure). If unrelated
development changes must stay out of the fix, prepare a minimal patch from
the affected release base privately. At disclosure, apply the reviewed fix
through the protected release workflow, verify the resulting commit and
carry the fix and regression test into `development`. Check each affected
line separately. The [security policy](../../SECURITY.md#supported-revisions)
defines current support.

## Review repository settings

Check these controls before a release and after changing repository access,
branch names, required checks or workflow permissions.

- Keep `master` as the default branch. Review pull request and CI requirements,
  deletion and force-push protection, and protection of `v*` tags against
  updates and deletion. Match required checks to jobs that actually run on
  pull requests. Keep manual release and deployment jobs separate.
- Confirm private reporting is available, alerts reach the maintainer and
  the issue forms direct confidential reports to the private channel.
  Review CodeQL, secret scanning, push protection and Dependabot alerts.
  Check weekly dependency updates for Actions and the manual renderer.
- Review collaborators, deploy keys, token permissions and the Pages
  environment. Remove obsolete access. Check the public project description,
  manual link and support routes when responsibilities change.
- Before publishing, check author and committer email preferences, including
  web merges. Check the actual revision history for unintended personal data,
  attribution and license issues before tagging it.
