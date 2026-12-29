# First public prerelease

The repository owner controls the visibility change, the first public GitHub
release and any Pages deployment. Keep the reviewed candidate on `master`.
The tag is `v1.0.0-rc.1` and the C library, headers and CMake package use
version `1.0.0`.

## Review the candidate

1. Review the exact commit, the files in the distribution archives and the
   repository material that will become public. Include history, branches,
   tags, issues, pull requests, releases and Actions logs and artifacts.
   Confirm that licenses, attribution and contributor permissions cover the
   material. Resolve any credentials, private data or third-party material
   before changing visibility.
   [GitHub visibility guidance](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/managing-repository-settings/setting-repository-visibility)
2. Check regular CI for the candidate commit. From **Actions**, run
   **Mesh release artifacts** on `master` and check that the workflow run
   uses that same commit. Require a successful full release verification
   and all three extracted-package consumer checks. If `master` advances,
   verify the intended commit again before creating the release.
   [Running workflows manually](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow)
3. Download the source and manual bundle and the Linux x86-64,
   macOS ARM64 and Windows x64 packages from the successful run. The
   package artifacts each contain an archive and a matching SHA-256
   sidecar. Verify those and the source and manual checksums in the bundle's
   `SHA256SUMS`. Confirm the commit and full verification result in
   `manifest.json` and read the [candidate notes](../../RELEASE_NOTES.md).

## Configure the public repository

1. When the owner approves the reviewed material for publication, use
   **Settings → General → Danger Zone → Change repository visibility** to
   make the repository public. Confirm that `master` is the default branch
   and verify the resulting visibility while signed out.
   [Changing repository visibility](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/managing-repository-settings/setting-repository-visibility)
2. In the repository's **About** settings, set the description to
   “Embeddable C11 library for computation with structured mathematical
   inputs.” Suggested topics include `c`, `c11`, `cmake`,
   `scientific-computing` and `numerical-methods`. Add the manual URL
   after the first successful Pages deployment.
   Enable Discussions for application questions and ideas when the maintainer
   can monitor them. Keep bug reports and concrete change proposals in Issues.
3. In **Settings → Rules → Rulesets**, apply a branch ruleset to `master`.
   Require pull requests and the normal CI checks, and block force pushes
   and branch deletion. Select the check names from a recent successful
   pull request instead of making manual release or scheduled jobs required
   status checks. Set a review requirement that the available maintainers
   can satisfy. Protect `v*` tags against updates and deletions while
   allowing the owner to create release tags. Review the rules after
   changing visibility.
   [Managing repository rulesets](https://docs.github.com/en/repositories/configuring-branches-and-merges-in-your-repository/managing-rulesets/managing-rulesets-for-a-repository)
4. Confirm that security alerts reach the maintainer. Enable private
   vulnerability reporting and test that the reporting form is available
   from the repository's **Security** tab. Follow the
   [security policy](../../SECURITY.md) for intake. If the form is
   unavailable, a reporter can use an issue to ask for a private contact
   channel and keep all vulnerability details private. Review the dependency
   graph, Dependabot alerts, secret scanning and push protection settings.
   Dependabot version updates cover workflow actions and the manual's Python
   dependencies.
   [Security and analysis settings](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/enabling-features-for-your-repository/managing-security-and-analysis-settings-for-your-repository)

## Publish the candidate

1. In **Releases**, begin a draft for `v1.0.0-rc.1` and point the tag to
   the exact verified commit. If the tag already exists, verify that it
   resolves to that commit before using it. Set **This is a pre-release**
   and adapt the candidate notes for the description. Replace relative links
   with GitHub links pinned to the release tag.
   [Managing GitHub releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)
2. Extract each Actions artifact. From a tools checkout at the verified
   commit, run the staging tool with the bundle directory, a new output
   directory and the paths to the three binary archives. Keep each binary
   archive beside its checksum and `.commit` sidecars when staging it.

   ```sh
   python3 tools/stage_release.py path/to/bundle path/to/staged-release \
     path/to/linux/Mesh-1.0.0-rc.1-linux-x86_64.tar.gz \
     path/to/macos/Mesh-1.0.0-rc.1-macos-arm64.tar.gz \
     path/to/windows/Mesh-1.0.0-rc.1-windows-x64.zip
   ```

   Attach the staged files to the draft, including the combined
   `SHA256SUMS` and the public manifest.
3. Review the draft, confirm the tag target and then publish it using the
   repository owner's account. Verify the public prerelease badge and assets.
   Download the published archives and check their digests against the
   published checksums.

## Publish the HTML manual

1. In **Settings → Pages → Build and deployment**, set **Source** to
   **GitHub Actions**. In **Settings → Environments**, restrict the
   `github-pages` environment to the `master` branch and add any
   owner-approved deployment review.
   [Configuring the Pages source](https://docs.github.com/en/pages/getting-started-with-github-pages/configuring-a-publishing-source-for-your-github-pages-site)
2. In **Actions**, select **Publish the Mesh HTML manual** and run it
   against `master`. The build requires the public Mesh repository and
   the deploy job checks visibility again just before publishing.
3. Open the Pages URL while signed out. Check the manual home page, a
   nested operation reference, a worked example and offline search.
   Add the verified URL to the repository's **About** settings. Run the
   workflow again when the owner approves an update to the hosted manual.
