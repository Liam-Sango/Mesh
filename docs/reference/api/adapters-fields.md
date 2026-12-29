# mesh/adapters/fields.h

[API index](index.md) · [Status and ownership](../errors.md) · [Types](../types/index.md)

Adapters borrow inputs and policies for the call. For routed adapters, a null policy selects the library defaults. A successful result is owned and released with `mesh_value_release`, and failure leaves the output pointer unchanged. Invalid required arguments return `MESH_INVALID`. Import or execution status follows the underlying format, route, numerical policy, and budget.

[Host integration](../../guides/application-adapter.md) · [Calls and pins](../../guides/calling-operations.md)

## mesh_fields_kernel

```c
MeshApiStatus mesh_fields_kernel(MeshContext *, const MeshGridKernelInput *, MeshValue **);
```

Import `MeshGridKernelInput` as `signal.separable_kernel@1` with its local taps and boundary mode.

## mesh_fields_field

```c
MeshApiStatus mesh_fields_field(MeshContext *, const MeshSeparableFieldInput *, MeshValue **);
```

Wrap the supplied same-context CP function as `field.separable_discrete@1`. The returned field retains the function.

## mesh_fields_filter

```c
MeshApiStatus mesh_fields_filter(MeshContext *, const MeshValue *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `signal.filter` with the kernel first and the compatible field or function second.

## mesh_fields_sum

```c
MeshApiStatus mesh_fields_sum(MeshContext *, const MeshValue *, const MeshPolicy *, MeshValue **);
```

Request `function.sum` across the supplied field’s logical domain.

## mesh_fields_project

```c
MeshApiStatus mesh_fields_project(MeshContext *, const MeshValue *, const uint64_t *, size_t, const MeshPolicy *, MeshValue **);
```

Request `field.project` with the axis IDs to sum over. The returned compact function represents the retained axes.

Pass the CP or TT function directly. To project a component of `field.cp_or_tt@1`, supply its `component` label in an explicit `field.project` request.

## mesh_fields_tile

```c
MeshApiStatus mesh_fields_tile(MeshContext *, const MeshValue *, const uint64_t *, const uint64_t *, size_t, const MeshPolicy *, MeshValue **);
```

Request `field.materialize_tile` with starts and sizes in axis order. The explicit row-major result is subject to the output cap.

Pass a CP or TT function and one start and size per axis. The TT route requires `allow_dense = true` and `compact_only = false`. To tile a component of `field.cp_or_tt@1`, supply its `component` label in an explicit `field.materialize_tile` request.

## mesh_fields_box

```c
MeshApiStatus mesh_fields_box(MeshContext *ctx, const MeshBoxInput *input, MeshValue **out);
```

Import a finite box with compatible endpoint arrays and the selected exact Q or interval domain.

## mesh_fields_affine3

```c
MeshApiStatus mesh_fields_affine3(MeshContext *ctx, const MeshAffine3Input *input, MeshValue **out);
```

Import a row-major three-dimensional affine transform with a three-entry bias.

## mesh_fields_transform_box

```c
MeshApiStatus mesh_fields_transform_box(MeshContext *ctx, const MeshValue *transform, const MeshValue *box,
                                        const MeshPolicy *policy, MeshValue **out);
```

Request the axis-aligned bounding box enclosing a three-dimensional box after the supplied affine transform. Both values must use compatible arithmetic and three axes.

## mesh_fields_piecewise

```c
MeshApiStatus mesh_fields_piecewise(MeshContext *ctx, const MeshPiecewisePolynomialInput *input,
                                    MeshValue **out);
```

Import a piecewise polynomial with increasing breakpoints and one polynomial per cell.

## mesh_fields_evaluate_piecewise

```c
MeshApiStatus mesh_fields_evaluate_piecewise(MeshContext *ctx, const MeshValue *field,
                                             const MeshValue *coordinate, const MeshPolicy *policy,
                                             MeshValue **out);
```

Evaluate the piecewise field at a scalar coordinate in its declared domain. Queries must lie in the field domain.
