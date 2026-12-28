# Choose an arithmetic guarantee

The default policy requests exact results and compact routes. Exact integer and rational operations may refuse when their checked representation or conservative bounds cannot support the request. They do not silently change to approximate arithmetic. `MESH_PRECISION_ENCLOSED` accepts an exact result or a certified interval result, subject to environment and route guards. Set `use_abs_tolerance` or `use_rel_tolerance` only when an interval of that width is acceptable. A result that fails the tolerance returns a guarantee error. `MESH_PRECISION_IEEE64` requires a matching IEEE64 guarantee and disables fusion. Its availability depends on the registered operation.

To request an absolute width limit of one millionth, pass `&policy` to the
call or to `mesh_plan_compile` after this initialization.

```c
MeshPolicy policy = mesh_policy_default();
policy.precision = MESH_PRECISION_ENCLOSED;
policy.use_abs_tolerance = true;
policy.abs_tolerance = 1e-6;
```

This policy still requires a compact route. To request an explicit dense
tile, also clear `compact_only` and enable `allow_dense`. The
[field tutorial](../tutorials/fields.md) checks the width after extraction.

## Floating-point requirements

Interval kernels require binary64 evaluation with `FLT_EVAL_METHOD == 0`, round-to-nearest (`FE_TONEAREST`), and gradual underflow. Keep subnormal flushing and fast-math transformations disabled. The GCC and Clang builds use `-fno-fast-math -ffp-contract=off -frounding-math`. CMake selects `/fp:strict` for MSVC. Check the environment on each calling thread. An unsuitable environment can rule out an enclosed route.

## Interval tolerances

Final tolerance checks cover intervals in scalar and vector results, including tuple members such as a covariance vector. If a published compact enclosure has no width validator, a tolerance request returns `MESH_GUARANTEE`. For built-in routes, to constrain the width of a sample or contraction, expose that observation as a graph output and use the compact value as an intermediate. Plans budget width validation for each output shape. A larger output structure whose validation exceeds the plan's bound returns `MESH_STALE_PLAN`.

**Enclosed extensions have a stricter rule.** Enabling either tolerance,
even at zero, rejects an enclosed extension during probing with
`MESH_GUARANTEE`. This includes intermediate nodes. The planner clears the
requested result format for internal nodes but keeps the tolerance flags.
If the application can check the bound independently, run the extension
with both flags disabled and verify the exported enclosure before use.
See [extension guarantees](extensions.md#numerical-policy).

For an interval `[l,h]`, let `m` be the minimum absolute value on the interval, zero when the interval includes zero. Mesh compares its full width against the enabled absolute tolerance plus the enabled relative tolerance times `m`. It rounds conservatively, so a mathematical equality at the threshold can fail. Enabled tolerances must be finite and nonnegative.

For `[−0.01, 0.02]`, a relative tolerance alone gives zero allowance. An absolute tolerance of 0.04 permits a width of 0.03. Tolerances test an enclosure. They do not estimate error introduced by an approximate factorization supplied by the caller.

The registered guarantee and output on an operation page describe the route. Check the actual domain and guarantee with `mesh_value_describe`. Domain-dependent routes may produce a different scalar format or enclosure.

## Exact arithmetic on bounds

[Validated calculations](../mathematics/validated.md) can return pairs of
exact rational endpoints in a numeric vector. The endpoints enclose a
mathematical quantity that may be irrational. Check the pair width before
accepting a result. The policy flags for native interval values do not
test the width of pairs stored as rational vector entries. S87 and
`contraction.point` require an exact state.

## Arithmetic and sampling confidence

For [S100](../specialists/S100.md), exact precision refers to the sample
statistics computed from the supplied tape. The sample mean can differ
from the population mean. Supply the statistical tolerance and failure
probability in the model vector. The interval width flags above cannot
replace those inputs. Read the [sampling assumptions and confidence rule](../mathematics/combinatorics.md)
before interpreting the result or reusing observations.

[Configuration fields](../reference/types/configuration.md) · [Output conversion](extracting-results.md)
