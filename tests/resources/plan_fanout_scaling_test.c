#include <mesh/formats/legacy.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    size_t compile_work, run_work, peak_bytes;
} Sample;

/* A fixed two-node graph observed at increasing numbers of output positions.
 * Duplicate roots acquire separate references to a single computed value. */
static Sample measure_fanout(size_t count)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *input = NULL;
    MeshNodeId source, result;
    MeshNodeId *roots = malloc(count * sizeof *roots);
    MeshValue **outputs = calloc(count, sizeof *outputs);
    assert(roots && outputs);
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const size_t empty_live = mesh_context_usage(ctx).live_bytes;
    const MeshIntegerAffine affine = {2, 3};
    const MeshRequest compose = {.operation_id = "map.compose"};
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &affine, sizeof affine, &input) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, &source) == MESH_OK);
    const MeshNodeId dependencies[] = {source, source};
    assert(mesh_graph_add(graph, &compose, dependencies, 2, &result) == MESH_OK);
    for (size_t i = 0; i < count; ++i)
        roots[i] = i % 2 ? source : result;
    const MeshAccounting before_roots = mesh_context_usage(ctx);
    assert(mesh_graph_set_outputs(graph, roots, count) == MESH_OK);
    free(roots);

    const MeshValue *const arguments[] = {input};
    assert(mesh_plan_compile(ctx, graph, arguments, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_plan_output_count(plan) == count);
    const MeshAccounting before_run = mesh_context_usage(ctx);
    for (size_t i = 0; i < count; ++i)
        outputs[i] = input;
    assert(mesh_plan_run(ctx, plan, arguments, 1, outputs, count - 1) == MESH_BUFFER_SMALL);
    for (size_t i = 0; i < count; ++i)
        assert(outputs[i] == input);
    const MeshAccounting refused = mesh_context_usage(ctx);
    assert(refused.live_bytes == before_run.live_bytes && refused.charged_work == before_run.charged_work);

    assert(mesh_plan_run(ctx, plan, arguments, 1, outputs, count) == MESH_OK);
    assert(outputs[0] != NULL && outputs[0] != input);
    const MeshAccounting ran = mesh_context_usage(ctx);
    assert(ran.emitted_bytes == before_run.emitted_bytes);
    for (size_t i = 0; i < count; ++i)
        assert(outputs[i] == (i % 2 ? input : outputs[0]));
    for (size_t i = 0; i < count; ++i)
        mesh_value_release(outputs[i]);
    assert(mesh_context_usage(ctx).live_bytes == before_run.live_bytes);
    mesh_plan_release(plan);
    mesh_value_release(input);
    assert(mesh_context_usage(ctx).live_bytes == empty_live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    free(outputs);
    return (Sample){before_run.charged_work - before_roots.charged_work,
                    ran.charged_work - before_run.charged_work, ran.peak_bytes - empty_live};
}

int main(void)
{
    Sample previous = {0};
    size_t previous_count = 0;
    puts("plan output positions, build work, run work, peak bytes above context");
    for (size_t count = 64; count <= 4096; count *= 4) {
        const Sample sample = measure_fanout(count);
        printf("%zu %zu %zu %zu\n", count, sample.compile_work, sample.run_work, sample.peak_bytes);
        assert(sample.compile_work > 0 && sample.run_work > 0 && sample.peak_bytes > 0);
        if (previous_count) {
            /* The builder validates each root and the runner stages each output. */
            const size_t added_outputs = count - previous_count;
            assert(sample.compile_work >= previous.compile_work + added_outputs);
            assert(sample.run_work >= previous.run_work + added_outputs);
            /* Adjacent fan-outs differ by four. Allow slack for allocation
             * granularity while distinguishing linear from quadratic growth. */
            assert(sample.compile_work <= 6 * previous.compile_work);
            assert(sample.run_work <= 6 * previous.run_work);
            assert(sample.peak_bytes <= 6 * previous.peak_bytes);
        }
        previous = sample;
        previous_count = count;
    }
}
