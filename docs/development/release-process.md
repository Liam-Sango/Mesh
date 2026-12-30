# Release and manual publication

The [maintainer](../../MAINTAINERS.md) decides when to publish a release or
deploy the manual. The [original candidate](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
is immutable. Its tag `v1.0.0-rc.1` points to `88bfa78`. The headers, runtime
and CMake package report `1.0.0`. Use the tag and commit to identify a build.

## Select a revision

1. Start with the [maintenance checks](maintenance.md). Choose an unused tag
   for each new release. Edit the root `VERSION` once, using a numeric
   release such as `1.0.0`, `1.0.1` or `1.1.0`, or a candidate such as
   `1.0.0-rc.2`. Run `python3 tools/mesh_version.py --write` to synchronize
   the installed header, citation and Conan and vcpkg metadata. Run
   `python3 tools/mesh_api_docs.py` after a numeric change. Review the
   [compatibility policy](compatibility.md), changelog, installation
   examples and release notes. Keep the previous release in the support
   policy until its successor ships. Verify the literals with
   `python3 tools/mesh_version.py`. CMake and pkg-config expose the
   numeric version. CPack, the manual and package recipes carry the full
   distribution version. Candidate bundles go under `build/prerelease/`
   and stable bundles under `build/release/`.
2. After promotion, record the full `master` commit. Check the build and
   verification workflow and CodeQL for that commit. Review unresolved
   alerts and any omitted checks. Do not rely on the previous release's
   [platform evidence](../getting-started/platforms.md).
3. Wait for **Mesh build and verification** to pass on the branch push.
   Dispatch **Mesh release artifacts** from `master`. Match its commit to
   the selected revision. Require full snapshot verification and successful
   package consumer checks on Linux x86-64, macOS ARM64 and Windows x64.
   If the selected revision changes, repeat verification and packaging.

For a rehearsal on `development`, use the same sequence on that branch.
The release workflow checks the latest `ci.yml` push run for the exact
branch and commit. Missing, pending, failed or cancelled CI prevents a
qualified source bundle. Successful native packages alone cannot qualify
the release. Inspect the push run for omitted checks and review CodeQL
separately on the pull request and promoted revision.

Only **Mesh release artifacts** runs full source verification. It also
retains a separate `mesh-release-evidence` artifact for review. **Mesh
exhaustive verification** covers sanitizers, portability, coverage and
benchmark campaigns independently. Check those results on the selected
revision before stable promotion.

## Evaluate a candidate before stable promotion

Keep candidate and stable decisions separate. For each candidate, record the
commit, toolchains, logs, unresolved issues and owner of each follow-up.
Before promoting a stable release, review the following with an independent reviewer.

- Reconcile the public [compatibility contract](compatibility.md), migration
  notes and examples with the headers, library and installed packages.
- Review [memory verification](../security/verification.md), allocation and
  cleanup receipts, supported sanitizer profiles and exercised input families.
  Record missing coverage explicitly. A fixed-input smoke test alone cannot
  establish coverage-guided testing across input families.
- Check the mathematical references and registration replays. Compare
  representative timings with the previous candidate on the same host.
  Investigate repeatable slowdowns and record the disposition of each.
- Review candidate feedback, platform results and open issues, including
  private reports through the appropriate channel. Resolve release blockers
  before sign-off. Keep confidential details out of public artifacts.

After evaluation and approval, select a separate stable revision. Update the
version, documentation and release notes, then repeat verification on that
revision. A local packaging rehearsal cannot replace those checks.

## Stage the downloads

Download the source and manual bundle and three native artifacts from
the same successful release workflow run. Keep the diagnostic evidence
separate. Check their SHA-256
digests against the run before extraction. Verify the source and manual
bundle's `SHA256SUMS` from its directory. Keep `hosted-ci.json` in that
directory for staging. Match its branch, commit, run ID and attempt to
the successful push run on GitHub. The receipt records the CI result at
packaging time. Check again before publication. Review the full verification
manifest, including the commit, profile, counts and results. Keep each
native package with its `.sha256` and `.commit` sidecars. Staging requires
all full Linux checks to pass, including `rc1_linked_consumer`. It checks
for successful CTest runs, replay and oracle totals, all 100 families in
the full benchmark and all 394 registrations available, replayed and
benchmarked. Inspect the underlying evidence when reviewing these totals.

In a clean checkout of the selected commit, run the following with Python
3.10 or later. Replace the version and paths with those of the verified
bundle. The output directory must be new.

```sh
python3 tools/stage_release.py path/to/bundle path/to/staged-release \
  path/to/linux/Mesh-1.0.0-linux-x86_64.tar.gz \
  path/to/macos/Mesh-1.0.0-macos-arm64.tar.gz \
  path/to/windows/Mesh-1.0.0-windows-x64.zip
(cd path/to/staged-release && sha256sum -c SHA256SUMS)
```

Use an equivalent SHA-256 checker where needed. Inspect the archive contents
for expected headers, licensing, source, manual and platform compatibility.
Check for private data and local paths. Attach only the eight staged files
to the draft. These are the three native packages, two source archives,
offline manual, public manifest and combined checksums. Keep internal logs
and the full build manifest out of the public downloads.

## Publish and verify

- Point the new tag at the exact verified commit. Set the prerelease flag
  for a candidate. Include compatibility notes, limitations, links pinned to
  the tag and verification runs. Check the saved target and compare each
  hosted filename and digest with the staged files before approval.
- After approval, publish the reviewed draft. Confirm the tag resolves to
  the selected commit, the release status is correct and tag CI passes.
  Download all eight assets without signing in, compare them with the staged
  files and verify the published checksums. GitHub's automatic source
  archives are separate from these downloads.
- Update the [support policy](../../SECURITY.md#supported-revisions),
  README, manual and platform evidence with the published tag, commit and
  verification links through a follow-up change. If a published
  artifact is wrong, warn users, assess the impact and issue a corrected
  version under a new tag. Follow [private reporting](../../SECURITY.md)
  when security is involved.

## Deploy the HTML manual

Keep published editions in `tools/manual_versions.json` as version strings
mapped to full release commits. When the release tag points to the current
checkout the builder includes it automatically. Pin the version and its
peeled tag commit before deploying a later revision, keeping all previous
entries. With a full
checkout and the manual dependencies installed, run
`python3 tools/build_pages.py`. Check `build/pages/versions.html` and
each `versions/v<version>/index.html` before deployment. The root edition
uses the checkout. Archived editions use documentation and example sources
from their verified tags, rendered by the current manual builder. The
release ZIP remains a standalone snapshot.

Pages uses GitHub Actions with the `github-pages` environment restricted to
`master`. Check the [manual build](documentation.md) and select the approved
revision on `master`. Dispatch **Publish the Mesh HTML manual** and verify
its commit and both jobs. The workflow checks that Mesh is public.

Open the [hosted manual](https://liam-sango.github.io/Mesh/) while signed
out. Check a nested operation, a worked example, search results and the
repository's About link. Test offline search from the extracted manual ZIP
too. The hosted manual follows the last successful deployment. Use the
release ZIP for documentation pinned to a specific version.
