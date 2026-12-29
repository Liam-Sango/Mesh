# Release and manual publication

The [maintainer](../../MAINTAINERS.md) decides when to publish a release or
deploy the manual. The [published candidate](https://github.com/Liam-Sango/Mesh/releases/tag/v1.0.0-rc.1)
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
3. Dispatch **Mesh release artifacts** from `master`. Match its commit to
   the selected revision. Require full snapshot verification and successful
   package consumer checks on Linux x86-64, macOS ARM64 and Windows x64.
   If the selected revision changes, repeat verification and packaging.

## Stage the downloads

Download the four artifacts from that run. Check their SHA-256
digests against the run before extraction. Verify the source and manual
bundle's `SHA256SUMS` from its directory. Review the full verification
manifest, including the commit, profile, counts and results. Keep each
native package with its `.sha256` and `.commit` sidecars. Staging requires
the Linux verification manifest to record a passing `rc1_linked_consumer`
check. A skipped check cannot qualify the bundle.

In a clean checkout of the selected commit, run the following with Python
3.10 or later. Replace the version and paths with those of the verified
bundle. This example uses the first candidate's filenames for local
verification only. The output directory must be new.

```sh
python3 tools/stage_release.py path/to/bundle path/to/staged-release \
  path/to/linux/Mesh-1.0.0-rc.1-linux-x86_64.tar.gz \
  path/to/macos/Mesh-1.0.0-rc.1-macos-arm64.tar.gz \
  path/to/windows/Mesh-1.0.0-rc.1-windows-x64.zip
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
mapped to full release commits. After publication, add the new version
and its peeled tag commit without changing previous entries. With a full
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
release ZIP for documentation pinned to a specific candidate.
