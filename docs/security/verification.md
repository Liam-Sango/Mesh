# Verifying storage changes

Start with the [memory safety contract](memory-safety.md) and identify the
affected [owners](ownership.md). Use a clean build directory for each
compiler or instrumentation setting. Run from a source checkout with the
[development prerequisites](../getting-started/platforms.md).

## Review evidence

| Change | Evidence to provide |
| --- | --- |
| Allocation or packed layout | Show checked arithmetic, payload alignment, zero length and the last representable extent. Check clean refusal before an oversized request reaches the allocator. |
| Ownership or result publication | Exercise success, failure after partial acquisition, duplicate references and release in a different valid order. Compare live bytes to the baseline and verify unchanged output slots. |
| Graph or plan | Exercise compilation, repeated execution, alternative conversions and retained inputs. Check the recursion bound and failure at allocation boundaries. |
| Extension | Test declined probes, invalid envelopes, mismatched byte counts, scratch cleanup, callback refusal and validation failure. Check both work policies when applicable. |
| Threading | Keep each context serial. Test independent workers and the lifetime of shared user data. See [concurrency](../guides/concurrency.md). |

## Local checks

```sh
python3 tools/check_layout.py
make -j1 test-unit test-integration test-resources test-regression
make -j1 test-compatibility test-fuzz
make -j1 test-sanitize
```

The layout check flags direct allocation outside the two runtime allocator
files and incompatible pointer-to-pointer casts. It is a source convention
check. The sanitizer profile requires a supported compiler and CMake.
Use the [test guide](../development/testing.md) to inspect the replay
matrix, check the mathematical receipts and select specialist tests.
Run the standard suite and installed consumer checks before promotion.
Review 32-bit alignment and platform-specific builds when changing a layout.

The fixed-input smoke test covers selected public descriptors. Registration
replay checks exercised fixtures, including fault injection. A passing
matrix does not imply complete branch coverage, arbitrary-input safety,
or a separate safety audit of every specialist. Record revision, build
options, failing fixture and status for repeatability. Keep potentially
sensitive evidence in the [private reporting channel](../../SECURITY.md).

## Registration evidence

Use `make -j1 test-sanitize` and `make -j1 test-coverage` in a source
checkout. The default output directories are `build/make/sanitize` and
`build/make/coverage`. Use each profile's own registry dump and replay
log together. Regenerate old logs when the replay format changes.

1. Start with `matrix.json`. Under `specialist_memory_coverage`, select
   the specialist and read its verified and unavailable implementation
   IDs. The compiled registry assigns conversions to their owners.
   Review `core_memory_coverage` separately. An unavailable entry has no
   successful replay on that build.
2. For each verified ID, inspect `registrations`, then `memory_contract`
   and `replays`. The registration harness compares the runtime's live
   and peak bytes with separately tracked allocation addresses and sizes.
   It starts at the fixture's resident bytes and checks each previous
   change on the next allocator callback or at trial exit. Tracking
   records are outside the library budget and fault sequence. The same
   accounting checks apply to the instrumented import and export trials.
3. A successful baseline acquires a reference per operand occurrence,
   checks result retention and release, drops the extra operand references
   and describes the retained result. The original inputs and reference
   result remain live. The harness checks their reference counts after
   cleanup. This exercises reference balance and metadata lifetime.
   Use separate tests for payload reads after destroying the last input
   handle. Consult `oracle_receipts` for numerical evidence.
4. In the coverage build, compare `specialist-coverage.json` with the
   [implementation map](../development/coverage.md). Executed lines are
   totals for the primary source across the whole suite. They cannot
   attribute a line to one registration. Inspect the detailed gcov reports
   under `coverage/src/specialists/` for shared modules, branches and
   unexecuted paths. A source hit alone does not establish correctness.
