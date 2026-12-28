# Public input fuzz smoke

`make test-fuzz` or `ctest --test-dir build/check -L fuzz` runs the same
decoder on fixed seeds. The decoder builds bounded expression DAG, circuit,
tensor-train and graph descriptors from byte inputs. It checks exact answers for
accepted descriptors and verifies output ownership and accounting after refusals.

To run the same entry point with Clang's libFuzzer, instrument the library and
compile the test with `MESH_LIBFUZZER` to use libFuzzer's `main`.

```sh
cmake -S . -B build/fuzz -DBUILD_TESTING=OFF -DCMAKE_C_COMPILER=clang \
  -DCMAKE_C_FLAGS='-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer'
cmake --build build/fuzz --target mesh -j1
clang -std=c11 -Iinclude -DMESH_LIBFUZZER -fsanitize=fuzzer,address,undefined \
  -fno-omit-frame-pointer tests/fuzz/public_input_fuzz_test.c build/fuzz/libmesh.a \
  -lm -o build/fuzz/public_input_fuzz
build/fuzz/public_input_fuzz -runs=10000 -max_len=10
```
