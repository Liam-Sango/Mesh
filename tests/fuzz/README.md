# Public input fuzz smoke

From the source root, run `make -j1 test-fuzz` or use
`ctest --test-dir build/check -L '^fuzz$' --output-on-failure --no-tests=error`
after a CMake test build in `build/check`. The smoke test exercises the same
decoder on fixed inputs. The decoder builds bounded expression DAG, circuit
and tensor-train descriptors and exercises plan and value lifecycles. It checks
exact answers for accepted inputs and verifies output ownership and resource
accounting after refusals.

For optional libFuzzer runs, use a fresh static build with a single-configuration
generator and Clang with libFuzzer, AddressSanitizer and UBSan. Instrument the
library and compile the test with `MESH_LIBFUZZER` to use libFuzzer's `main`.

```sh
cmake -S . -B build/fuzz -DBUILD_TESTING=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_C_COMPILER=clang \
  -DCMAKE_C_FLAGS='-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer'
cmake --build build/fuzz --target mesh -j1
clang -std=c11 -Iinclude -DMESH_LIBFUZZER -fsanitize=fuzzer,address,undefined \
  -fno-omit-frame-pointer tests/fuzz/public_input_fuzz_test.c build/fuzz/libmesh.a \
  -lm -o build/fuzz/public_input_fuzz
build/fuzz/public_input_fuzz -runs=10000 -max_len=10
```

See the [test guide](../README.md) for the other verification profiles. Follow
the [security policy](../../SECURITY.md) to report suspected vulnerabilities
privately.
