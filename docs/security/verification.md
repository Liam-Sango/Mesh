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
