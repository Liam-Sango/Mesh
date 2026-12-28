#ifndef MESH_TEST_CHECK_H
#define MESH_TEST_CHECK_H

#include <mesh/mesh.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

/* Evaluate the call once, even in a build with NDEBUG. Do not inspect a
 * context after a successful destroy or a failed constructor. */
static inline void test_require_status(const char *file, int line, const char *case_name,
                                       const char *call, MeshApiStatus actual, MeshApiStatus expected)
{
    if (actual != expected) {
        fprintf(stderr, "%s:%d [%s] %s returned %s, expected %s\n", file, line, case_name,
                call, mesh_status_string(actual), mesh_status_string(expected));
        abort();
    }
}

#define TEST_STATUS(name, call, expected) \
    test_require_status(__FILE__, __LINE__, (name), #call, (call), (expected))

static inline void test_vector_length(const char *name, const MeshValue *vector, size_t expected)
{
    MeshValueInfo info;
    TEST_STATUS(name, mesh_value_describe(vector, &info), MESH_OK);
    if (!info.logical_axis_count_known || info.logical_axis_count != expected) {
        fprintf(stderr, "[%s] expected %zu entries, got %" PRIu64 " (known=%d)\n",
                name, expected, info.logical_axis_count, (int)info.logical_axis_count_known);
        abort();
    }
}

#endif
