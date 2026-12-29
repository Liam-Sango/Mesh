#include <mesh/formats/separated.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

enum { workers_per_policy = 2, repetitions = 256 };

/* Zero selects the legacy context. */
static const MeshWorkPolicy work_policies[] = {0, MESH_WORK_GUARANTEED, MESH_WORK_INCREMENTAL};
enum { worker_count = workers_per_policy * (sizeof work_policies / sizeof work_policies[0]) };

#ifdef _WIN32
typedef CRITICAL_SECTION StartGate;
#else
typedef pthread_mutex_t StartGate;
#endif

typedef struct {
    StartGate *start;
    size_t worker;
} Worker;

static MeshValue *product(MeshContext *ctx, const int64_t *coefficients, const uint64_t *axes)
{
    const uint64_t arities[] = {2, 2};
    const MeshCpI64Input descriptor = {axes, arities, 2, 1, coefficients, 4};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "function.cp@1", &descriptor, sizeof descriptor, &value) == MESH_OK);
    return value;
}

static void check_reservations(MeshContext *ctx, MeshWorkPolicy policy)
{
    if (policy) {
        const MeshWorkDiagnosticV2 diagnostic = mesh_context_work_diagnostic_v2(ctx);
        assert(diagnostic.reserved_work == 0 && !diagnostic.broken_proof);
    }
}

static void reuse_plan(size_t worker)
{
    const MeshWorkPolicy work_policy = work_policies[worker / workers_per_policy];
    const size_t bytes_per_run = 2 * sizeof(int64_t);
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = bytes_per_run * repetitions;
    MeshContext *ctx = NULL;
    if (work_policy) {
        const MeshContextConfigV2 v2 = {
            .version = MESH_CONTEXT_CONFIG_V2_VERSION,
            .config = config,
            .work_model = MESH_WORK_MODEL_V2,
            .work_policy = work_policy,
            .work_limit = config.budget.work_units,
        };
        assert(mesh_context_create_v2(&v2, &ctx) == MESH_OK);
    } else {
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
    }
    const size_t empty_live = mesh_context_usage(ctx).live_bytes;
    const uint64_t axes[] = {5, 21};
    const uint64_t reversed_axes[] = {21, 5};
    const int64_t coefficients[] = {16, 16, 16, 16};
    MeshValue *original = product(ctx, coefficients, axes);
    MeshValue *incompatible = product(ctx, coefficients, reversed_axes);

    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId source, sum, square, square_sum;
    const MeshRequest total = {.operation_id = "function.sum"};
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    assert(mesh_graph_add(graph, &total, &source, 1, &sum) == MESH_OK);
    const MeshNodeId square_inputs[] = {source, source};
    assert(mesh_graph_add(graph, &multiply, square_inputs, 2, &square) == MESH_OK);
    assert(mesh_graph_add(graph, &total, &square, 1, &square_sum) == MESH_OK);
    const MeshNodeId roots[] = {sum, source, sum, square_sum};
    assert(mesh_graph_set_outputs(graph, roots, 4) == MESH_OK);
    const MeshValue *arguments[] = {original};
    MeshPolicy plan_policy = mesh_policy_default();
    plan_policy.disable_fusion = true;
    assert(mesh_plan_compile(ctx, graph, arguments, 1, &plan_policy, &plan) == MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_plan_output_count(plan) == 4);
    const size_t plan_live = mesh_context_usage(ctx).live_bytes;

    for (size_t i = 0; i < repetitions; ++i) {
        /* Keep coefficient widths and labels fixed while changing numerical values. */
        const int64_t a = 16 + (int64_t)((i + worker) % 16);
        const int64_t b = 16 + (int64_t)((3 * i + worker) % 16);
        const int64_t c = 16 + (int64_t)((5 * i + worker) % 16);
        const int64_t d = 16 + (int64_t)((7 * i + worker) % 16);
        const int64_t factors[] = {a, b, c, d};
        MeshValue *source_value = product(ctx, factors, axes);
        MeshValue *outputs[] = {original, incompatible, original, incompatible};
        arguments[0] = source_value;
        const MeshAccounting before = mesh_context_usage(ctx);
        if (i % 7 == 0) {
            assert(mesh_plan_run(ctx, plan, arguments, 1, outputs, 3) == MESH_BUFFER_SMALL);
            check_reservations(ctx, work_policy);
            assert(outputs[0] == original && outputs[1] == incompatible &&
                   outputs[2] == original && outputs[3] == incompatible);
        }
        if (i % 11 == 0) {
            arguments[0] = incompatible;
            assert(mesh_plan_run(ctx, plan, arguments, 1, outputs, 4) == MESH_STALE_PLAN);
            check_reservations(ctx, work_policy);
            assert(outputs[0] == original && outputs[1] == incompatible &&
                   outputs[2] == original && outputs[3] == incompatible);
            arguments[0] = source_value;
        }
        assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
        assert(mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes);
        assert(mesh_plan_run(ctx, plan, arguments, 1, outputs, 4) == MESH_OK);
        assert(outputs[0] == outputs[2] && outputs[1] == source_value);
        assert(mesh_context_usage(ctx).charged_work > before.charged_work);
        check_reservations(ctx, work_policy);

        mesh_value_release(source_value);
        mesh_value_release(outputs[0]);
        MeshValueInfo info;
        assert(mesh_value_describe(outputs[1], &info) == MESH_OK && info.logical_axis_count == 2);
        int64_t exact = -1;
        assert(mesh_value_get_i64(ctx, outputs[2], &exact) == MESH_OK && exact == (a + b) * (c + d));
        assert(mesh_value_get_i64(ctx, outputs[3], &exact) == MESH_OK &&
               exact == (a * a + b * b) * (c * c + d * d));
        if (i == repetitions - 1) {
            const MeshAccounting full = mesh_context_usage(ctx);
            assert(full.emitted_bytes == config.budget.output_bytes);
            int64_t untouched = -1;
            assert(mesh_value_get_i64(ctx, outputs[2], &untouched) == MESH_BUDGET && untouched == -1);
            assert(mesh_context_usage(ctx).emitted_bytes == full.emitted_bytes);
        }
        mesh_value_release(outputs[1]);
        mesh_value_release(outputs[2]);
        mesh_value_release(outputs[3]);
        assert(mesh_context_usage(ctx).live_bytes == plan_live);
        assert(mesh_context_usage(ctx).emitted_bytes == (i + 1) * bytes_per_run);
    }
    mesh_plan_release(plan);
    mesh_value_release(incompatible);
    mesh_value_release(original);
    assert(mesh_context_usage(ctx).live_bytes == empty_live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

#ifdef _WIN32
static DWORD WINAPI run_worker(LPVOID data)
{
    const Worker *worker = data;
    EnterCriticalSection(worker->start);
    LeaveCriticalSection(worker->start);
    reuse_plan(worker->worker);
    return 0;
}
#else
static void *run_worker(void *data)
{
    const Worker *worker = data;
    assert(pthread_mutex_lock(worker->start) == 0);
    assert(pthread_mutex_unlock(worker->start) == 0);
    reuse_plan(worker->worker);
    return NULL;
}
#endif

int main(void)
{
    StartGate start;
    Worker workers[worker_count];
#ifdef _WIN32
    HANDLE threads[worker_count];
    InitializeCriticalSection(&start);
    EnterCriticalSection(&start);
    for (size_t i = 0; i < worker_count; ++i) {
        workers[i] = (Worker){&start, i};
        threads[i] = CreateThread(NULL, 0, run_worker, &workers[i], 0, NULL);
        assert(threads[i] != NULL);
    }
    LeaveCriticalSection(&start);
    assert(WaitForMultipleObjects(worker_count, threads, TRUE, INFINITE) == WAIT_OBJECT_0);
    for (size_t i = 0; i < worker_count; ++i)
        assert(CloseHandle(threads[i]) != 0);
    DeleteCriticalSection(&start);
#else
    pthread_t threads[worker_count];
    assert(pthread_mutex_init(&start, NULL) == 0);
    assert(pthread_mutex_lock(&start) == 0);
    for (size_t i = 0; i < worker_count; ++i) {
        workers[i] = (Worker){&start, i};
        assert(pthread_create(&threads[i], NULL, run_worker, &workers[i]) == 0);
    }
    assert(pthread_mutex_unlock(&start) == 0);
    for (size_t i = 0; i < worker_count; ++i)
        assert(pthread_join(threads[i], NULL) == 0);
    assert(pthread_mutex_destroy(&start) == 0);
#endif
    printf("Reused independent plans for %d executions across %d workers under v1 and both v2 policies.\n",
           worker_count * repetitions, worker_count);
}
