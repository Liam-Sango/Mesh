#include "vector_adapter.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    const uint64_t axes[] = {0, 1}, arities[] = {2, 2};
    const int64_t left_factors[] = {1, 2, 3, 4}, right_factors[] = {1, 1, 1, 1};
    const AppFactoredVector left = {axes, arities, 2, 1, left_factors, 4};
    const AppFactoredVector right = {axes, arities, 2, 1, right_factors, 4};
    MeshContext *context = NULL;
    int64_t dot = 0;
    MeshApiStatus status = mesh_context_create(NULL, &context);
    if (status == MESH_OK)
        status = app_vector_dot(context, &left, &right, &dot);
    if (context) {
        const MeshApiStatus cleanup = mesh_context_destroy(context);
        if (status == MESH_OK)
            status = cleanup;
    }
    if (status == MESH_OK)
        printf("dot = %" PRId64 "\n", dot);
    else
        fprintf(stderr, "Mesh: %s\n", mesh_status_string(status));
    /* Expanding the two factors of the left vector gives [3,4,6,8].
     * The right vector is all ones, so its dot product sums those entries. */
    return status == MESH_OK && dot == 3 + 4 + 6 + 8 ? EXIT_SUCCESS : EXIT_FAILURE;
}
