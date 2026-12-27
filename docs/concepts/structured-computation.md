# How Mesh represents a calculation

Consider a grid of 8,192 × 8,192 × 2,048 samples. Its 137,438,953,472 binary64 values would occupy 1 TiB. If the sample at `(i,j,k)` equals `a[i] b[j] c[k]`, three arrays with 18,432 coefficients describe the same field. This equality is an input assumption. A general volume does not satisfy it.

The application decides how to obtain those factors. Mesh validates a typed description, stores it as an immutable value and looks for registered operations that understand its format. It can insert supported conversions. It cannot infer a cheap exact decomposition of arbitrary dense data.

## What an import establishes

A [CP descriptor](../specialists/S15.md) supplies the factor arrays
directly. Mesh checks their layout and axis metadata. It has no separate
measurement of the original volume against which to check those factors.
If a dense signed integer table and a proposed single product are both
available, `function.dense_product_certified@1` verifies every entry before
keeping the factors. This check takes work proportional to the number of
table entries for fixed dimension.

## Choose an observation

A sum over the entire product equals `sum(a) × sum(b) × sum(c)`. A point query reads one entry per factor. A dense export of the original field must produce every requested entry. The same input admits very different costs depending on the question.

The [field program](../tutorials/fields.md) demonstrates an intermediate case. Filter the factors, sum one axis and extract a two-by-two tile. The host only needs four results. Keeping the other values internal gives the planner more options.

## From the application to the result

| Step | Application supplies | Mesh checks or produces |
| --- | --- | --- |
| Context | Allocator and resource limits | Ownership and accounting scope |
| Import | Versioned selector and typed descriptor | Validated value with shape, domain and bounds |
| Request | Operation ID, ordered operands and attributes | Eligible routes and result metadata |
| Planning | Precision, format and materialization policy | Bounded search, conversions, possible fusion and cost estimates |
| Execution | Compatible values from the same context | Owned results or a refusal |
| Observation | Accessor or export target | Scalar, child value or bounded buffer |

A **specialist** groups related algorithms. An **operation** names a mathematical action. A **route** implements that action for particular input formats. For example, [function.contract](../reference/operations/function.contract.md) has different routes for separated factors and tensor trains. An **adapter** is a C function that constructs a request or import for the caller.

Continue with [representation selection](../guides/choosing-representations.md) and [limits](limitations.md).
