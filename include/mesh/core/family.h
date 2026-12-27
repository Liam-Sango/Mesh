#ifndef MESH_CORE_FAMILY_H
#define MESH_CORE_FAMILY_H

#include <mesh/export.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Static registry entry with a machine-readable key and a display name. */
typedef struct {
    const char *key;
    const char *name;
} MeshFamily;

/** Return the number of legacy families in the static registry. */
MESH_PUBLIC size_t mesh_family_count(void);

/** Return a borrowed static descriptor at the requested zero-based index. An out-of-range index
 * returns null. */
MESH_PUBLIC const MeshFamily *mesh_family_at(size_t index);

#ifdef __cplusplus
}
#endif
#endif
