/* Each worker owns its context, values and output. Only the immutable
 * coefficient array is shared while the second thread is active. */
#include "../common/example.h"
#include <mesh/adapters/vector.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct {
    const int64_t *entries;
    int64_t norm_squared;
    int result;
} Job;

static void compute(Job *job)
{
    const uint64_t axis = 0, arity = 2;
    const MeshCpI64Input v = {&axis, &arity, 1, 1, job->entries, 2};
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *output = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_vector_factors(ctx, &v, &input));
    EX_TRY(mesh_vector_dot(ctx, input, input, NULL, &output));
    EX_TRY(mesh_value_get_i64(ctx, output, &job->norm_squared));
cleanup:
    mesh_value_release(output);
    mesh_value_release(input);
    job->result = example_finish(ctx, status);
}

#ifdef _WIN32
static DWORD WINAPI worker(void *data)
{
    compute(data);
    return 0;
}
#else
static void *worker(void *data)
{
    compute(data);
    return NULL;
}
#endif

int main(void)
{
    static const int64_t entries[] = {3, 4, 5};
    Job left = {.entries = entries}, right = {.entries = entries + 1};
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, worker, &right, 0, NULL);
    if (!thread)
        return EXIT_FAILURE;
    compute(&left);
    DWORD waited = WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    if (waited != WAIT_OBJECT_0)
        return EXIT_FAILURE;
#else
    pthread_t thread;
    if (pthread_create(&thread, NULL, worker, &right))
        return EXIT_FAILURE;
    compute(&left);
    if (pthread_join(thread, NULL))
        return EXIT_FAILURE;
#endif
    if (left.result || right.result || left.norm_squared != 25 || right.norm_squared != 41)
        return EXIT_FAILURE;
    puts("Independent contexts produced squared norms 25 and 41.");
    return EXIT_SUCCESS;
}
