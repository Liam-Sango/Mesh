#ifndef MESH_TEST_PUBLIC_LAYOUT_H
#define MESH_TEST_PUBLIC_LAYOUT_H

#include <mesh/mesh.h>
#include <mesh/mesh_extension.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" const size_t *mesh_test_c_layout(size_t *count);
#define MESH_TEST_ALIGNOF alignof
#else
const size_t *mesh_test_c_layout(size_t *count);
#define MESH_TEST_ALIGNOF _Alignof
#endif

/* Build this table independently with both compilers. Compare values on
 * the same target so pointer size and natural alignment may vary by ABI. */
#define LAYOUT(type, field) sizeof(type), MESH_TEST_ALIGNOF(type), offsetof(type, field)
static const size_t local_layout[] = {
    sizeof(MeshApiStatus), sizeof(MeshPrecision), sizeof(MeshDomain),
    LAYOUT(MeshConfig, budget), offsetof(MeshConfig, allocator),
    LAYOUT(MeshBudget, max_plan_states), LAYOUT(MeshAllocator, alloc),
    LAYOUT(MeshPolicy, abs_tolerance), offsetof(MeshPolicy, result_format),
    LAYOUT(MeshAccounting, work_model), LAYOUT(MeshInterval, upper),
    LAYOUT(MeshValueInfo, logical_axis_count), offsetof(MeshValueInfo, bounds_known),
    LAYOUT(MeshBlob, size), LAYOUT(MeshCpI64Input, coefficients),
    LAYOUT(MeshContextConfigV2, work_limit), LAYOUT(MeshWorkDiagnosticV2, requested),
    LAYOUT(MeshFormatRegistration, import_probe), LAYOUT(MeshOperationRegistration, run),
    LAYOUT(MeshCallbackContractV2, probe_limit)
};
#undef LAYOUT
#undef MESH_TEST_ALIGNOF

#endif
