# Frequently asked questions

## Can I give Mesh a dense array and let it find a factorization?

Some formats accept explicit arrays and some imports verify a claimed structure. A general-purpose decomposition of arbitrary dense input is outside the current API. See [how Mesh represents a calculation](concepts/structured-computation.md).

## Why does an imported value have a different format ID?

An import selector tells Mesh how to read the supplied C descriptor. The
stored format identifies what the resulting value can do. For example,
`linear.dense_diagonal_certified@1` checks the off-diagonal entries and
stores the diagonal as a banded operator. Look up both IDs in the
[typed import table](reference/formats/imports.md).

## Can I use Mesh with a C++ application?

The installed public headers support C++ clients through the C interface. Compile the library as C and link the exported CMake target. The test build checks header compatibility when a C++ compiler is available. C11 examples can use syntax that needs adaptation in C++.

## Does an exact calculation fit a fixed-width integer?

Exactness and range are different. Inspect the output format and choose a supported accessor or export. A symbolic count can represent an answer too wide for `int64_t`.

## Can I change values without rebuilding the plan?

Often, when metadata and dynamic guards remain compatible. Keep the original graph if you expect to recompile. See [plan reuse](guides/graphs-and-plans.md).

## Why did a smaller problem fail after a larger one succeeded?

Check cumulative work and output on that context, retained handles, numerical guards and the new representation. Similar dimensions can conceal different rank or coefficient bounds.

## How do I see which implementation ran?

Call `mesh_plan_explain` on the plan you run. Read the returned blob by byte length, then release it with `mesh_blob_release`. A one-shot `mesh_call` releases its temporary plan. To inspect the choice, build the equivalent graph and compile it with the same inputs and policy. See [inspecting plans](guides/graphs-and-plans.md).

## Is Mesh already open source?

The private prerelease is covered by the [current notice](../LICENSE). An open-source release is planned after license selection.
