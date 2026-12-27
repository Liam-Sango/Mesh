#ifndef MESH_FORMATS_GRID_H
#define MESH_FORMATS_GRID_H

#include <mesh/formats/separated.h>

/** Treat out-of-range coordinates as zero or wrap them around the axis. */
typedef enum { MESH_BOUNDARY_ZERO, MESH_BOUNDARY_PERIODIC } MeshGridBoundary;

/* For a grid stencil, an offset s applies the input at j+s. For a
 * convolution, offset s applies the input at j-s. Zero boundary pads
 * with zero; periodic boundary wraps modulo the local axis length. */
typedef struct {
    uint64_t axis_id, length;
    size_t tap_count;
    const int64_t *offsets;
    const MeshNumberInput *weights;
    MeshNumberInput spacing; /* positive for grid stencils; filter ignores it */
} MeshGridKernelAxis;

/* linear.grid_stencil@1: sum of axis-local stencils. Coefficients
 * already include any spacing-dependent physical scaling.
 * signal.separable_kernel@1: product of axis-local convolution kernels. */
typedef struct {
    MeshDomain domain;
    MeshGridBoundary boundary;
    size_t axis_count;
    const MeshGridKernelAxis *axes;
} MeshGridKernelInput;

/* field.separable_discrete@1 retains the supplied CP value. Import copies
 * schema data; the component must be in the same context, have two or
 * three axes and use Q or interval coefficients.
 *
 * linear.apply and linear.rayleigh take (stencil, function).
 * signal.filter takes (kernel, field or CP). function.sum reduces all
 * field axes, and function.evaluate accepts CP's 'indices' attribute. */
typedef struct {
    const MeshValue *function;
} MeshSeparableFieldInput;

#endif
