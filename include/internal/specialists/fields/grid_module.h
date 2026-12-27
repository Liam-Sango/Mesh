#ifndef MESH_INTERNAL_GRID_MODULE_H
#define MESH_INTERNAL_GRID_MODULE_H

/* Grid and filter operations share separable storage. Account for intermediate passes even when
 * the final result is compact. */

#include "core/visibility.h"
#include "api/native.h"
#include "specialists/algebra/separated.h"
#include "specialists/linear/tensor.h"

#include <mesh/formats/grid.h>
#include <string.h>

typedef struct {
    int64_t offset;
    MeshNum weight;
} Tap;

typedef struct {
    uint64_t id;
    size_t length, taps;
    MeshNum spacing;
    Tap *entries;
} GridAxis;

typedef struct {
    MeshGridBoundary boundary;
    GridAxis *axes;
} Kernel;

typedef struct {
    MeshValue *function;
} Field;

/* Private interface between the module dispatcher and its kernels. */
MESH_PRIVATE void *mesh_grid_array(MeshContext *ctx, size_t count, size_t width, MeshApiStatus *status);
MESH_PRIVATE MeshApiStatus mesh_grid_field_metadata(const MeshMetadata *cp, MeshMetadata *out);
MESH_PRIVATE MeshApiStatus mesh_grid_wrap_field(MeshContext *ctx, MeshValue *cp, MeshValue **out);
MESH_PRIVATE bool mesh_grid_neighbor(const Kernel *kernel, size_t n, size_t j, int64_t offset,
                                     bool convolution, size_t *result);
MESH_PRIVATE MeshApiStatus mesh_grid_add_to(MeshContext *ctx, MeshDomain d, MeshNum *total, const MeshNum *x);
MESH_PRIVATE MeshApiStatus mesh_grid_add_product(MeshContext *ctx, MeshDomain d, MeshNum *total,
                                                 const MeshNum *x, const MeshNum *y);
MESH_PRIVATE MeshApiStatus mesh_grid_local_action(MeshContext *ctx, const Kernel *kernel, MeshDomain d,
                                                  const GridAxis *axis, size_t j, bool convolution,
                                                  const MeshNum *factor, size_t stride, MeshNum *out);
MESH_PRIVATE bool mesh_grid_equal_axes(const Kernel *kernel, const uint64_t *ids, const uint64_t *arities,
                                       size_t n);
MESH_PRIVATE void mesh_grid_clear_nums(MeshContext *ctx, MeshNum *items, size_t count);
MESH_PRIVATE const MeshBuiltinRoute *mesh_grid_cp_route(const char *operation);
MESH_PRIVATE MeshMetadata mesh_grid_as_cp(const MeshMetadata *field);
MESH_PRIVATE bool mesh_grid_compatible(MeshDomain operation, MeshDomain argument);
MESH_PRIVATE MeshApiStatus mesh_grid_cp_apply(MeshContext *ctx, const MeshValue *operator,
                                              const MeshValue * input, const MeshMetadata *meta,
                                              MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_grid_tt_apply(MeshContext *ctx, const MeshValue *operator,
                                              const MeshValue * input, const MeshMetadata *meta,
                                              MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_grid_rayleigh(MeshContext *ctx, const MeshValue *operator,
                                              const MeshValue * input, MeshValue **out);
MESH_PRIVATE MeshApiStatus mesh_grid_to_kronecker(MeshContext *ctx, const MeshValue *operator,
                                                  const MeshMetadata * meta, MeshValue **out);

#endif
