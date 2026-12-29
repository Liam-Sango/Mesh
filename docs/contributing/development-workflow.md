# Development workflow

For a suspected vulnerability, start with [private reporting](../../SECURITY.md)
before creating a branch or sharing a reproducer. For a substantial public
change, discuss the intended behavior in a [proposal](https://github.com/Liam-Sango/Mesh/issues/new/choose)
before starting implementation.

1. Fork Mesh for ordinary contributions. If the fork contains only the
   default branch, fetch `development` from the upstream repository.
   From a clean clone of your fork, create a topic branch as follows.

   ```sh
   git fetch https://github.com/Liam-Sango/Mesh.git refs/heads/development
   git switch -c my-change FETCH_HEAD
   ```

   Use the [source guide](../development/architecture.md) to
   find the owning module. Public declarations live under `include/mesh/`.
2. Update the affected examples, tests and documentation for a behavior
   change. Generate reference pages from their sources using the
   [documentation workflow](../development/documentation.md).
3. Run the checks that cover your change and record the commands and results.
   For C changes, run the quick suite during iteration and the standard suite
   before submission. These commands assume a Unix-like shell, GNU Make,
   a C11 compiler, an archiver and Python 3.10 or later as `python3`.
   Run them from the source root.

   ```sh
   make -j1 test-quick
   make -j1 test
   ```

4. Check the diff, author email and any attached logs for information you
   do not intend to publish. Push the topic branch to your fork. Open a
   pull request with `Liam-Sango/Mesh` and `development` as the base
   repository and branch. GitHub may initially select `master`. Describe the change and
   attach the evidence in the [review requirements](review-requirements.md).
   The maintainer handles promotion to `master`.

See the [build guide](../getting-started/installation.md) for CMake and
multi-configuration builds. Use the [test guide](../development/testing.md)
to select focused, sanitizer, compatibility and installed-consumer checks.
