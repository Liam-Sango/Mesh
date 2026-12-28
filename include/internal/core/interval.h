#ifndef MESH_INTERNAL_INTERVAL_H
#define MESH_INTERNAL_INTERVAL_H

/* Endpoints must enclose the mathematical result. Preserve outward rounding and the sign
 * restrictions on specialized arithmetic paths. */

#include <mesh/core/interval.h>
#include <mesh/core/core.h>
#include <stdbool.h>
#include <stdint.h>

bool mesh_interval_supports_rounding(void);
MeshFpInterval mesh_interval_point(double value);
bool mesh_interval_is_finite(MeshFpInterval interval);
MeshFpInterval mesh_interval_add(MeshFpInterval left, MeshFpInterval right);
MeshFpInterval mesh_interval_multiply(MeshFpInterval left, MeshFpInterval right);
MeshFpInterval mesh_interval_multiply_nonnegative(MeshFpInterval left, MeshFpInterval right);
MeshFpInterval mesh_interval_divide_positive(MeshFpInterval numerator, MeshFpInterval denominator);
MeshFpInterval mesh_interval_from_count(uint64_t count);

MeshStatus mesh_interval_metered_support(const void *meter, bool *result);
MeshStatus mesh_interval_metered_finite(const void *meter, MeshFpInterval x, bool *result);
MeshStatus mesh_interval_metered_add(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                    MeshFpInterval *result);
MeshStatus mesh_interval_metered_multiply(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                         MeshFpInterval *result);
MeshStatus mesh_interval_metered_nonnegative(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                            MeshFpInterval *result);
MeshStatus mesh_interval_metered_divide(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                       MeshFpInterval *result);
MeshStatus mesh_interval_metered_count(const void *meter, uint64_t count, MeshFpInterval *result);

#endif
