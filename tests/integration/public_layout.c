#include "public_layout.h"

const size_t *mesh_test_c_layout(size_t *count)
{
    *count = sizeof local_layout / sizeof local_layout[0];
    return local_layout;
}
