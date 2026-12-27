/* Bridge family-specific encoders, operations and decoders to the common execution API. Preserve
 * the format identity expected by each primitive. */
#include <mesh/core/family.h>
#include <mesh/families/calculus.h>
#include <mesh/families/dynamics.h>
#include <mesh/families/floating_point.h>
#include <mesh/families/integer_logic.h>
#include <mesh/families/linear_algebra.h>
#include <mesh/families/non_linear.h>
#include <mesh/families/probabilistics.h>

static const MeshFamily *const families[] = {
    &mesh_family_integer_logic,
    &mesh_family_floating_point,
    &mesh_family_linear_algebra,
    &mesh_family_non_linear,
    &mesh_family_probabilistics,
    &mesh_family_dynamics,
    &mesh_family_calculus,
};

size_t mesh_family_count(void)
{
    return sizeof families / sizeof families[0];
}

const MeshFamily *mesh_family_at(size_t index)
{
    if (index >= mesh_family_count()) {
        return NULL;
    }

    return families[index];
}
