#include <cstddef>
#include <cstring>

/* Force a real relocation for each function and data object in optimized builds. */
template<class T> static bool linked(T *symbol)
{
    T *volatile address = symbol;
    return address != nullptr;
}

#include "public_symbols.inc"
#include "public_layout.h"

int main()
{
    std::size_t length = 0;
    const auto *layout = mesh_test_c_layout(&length);
    if (length != sizeof local_layout / sizeof local_layout[0])
        return 1;
    for (std::size_t i = 0; i < length; ++i)
        if (layout[i] != local_layout[i])
            return 1;

    MeshContext *context = nullptr;
    if (!check_public_symbols() || mesh_context_create(nullptr, &context) != MESH_OK)
        return 1;
    const std::size_t count = mesh_registry_specialist_count(context);
    const bool valid = count && mesh_registry_specialist_id(context, count - 1) &&
                       !mesh_registry_specialist_id(context, count);
    const bool released = mesh_context_destroy(context) == MESH_OK;
    return valid && released && std::strcmp(mesh_version(), MESH_VERSION_STRING) == 0 ? 0 : 1;
}
