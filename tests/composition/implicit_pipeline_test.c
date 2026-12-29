#include "../properties/property_cases.h"

#define POINT "S97.contraction.point.v1"
#define DIRECTION "S87.implicit.directional.v1"

static const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 2}};
static const MeshRequest point = {"contraction.point", &degree, 1};
static const MeshRequest directional = {"implicit.directional", &degree, 1};

enum { OUTPUT_COUNT = 3 };

typedef struct {
    size_t until_refusal;
    size_t outstanding;
} PipelineAllocator;

static bool refuse_allocation(PipelineAllocator *allocator)
{
    return allocator->until_refusal && --allocator->until_refusal == 0;
}

static void *pipeline_alloc(void *user, size_t bytes)
{
    PipelineAllocator *allocator = user;
    if (refuse_allocation(allocator))
        return NULL;
    void *storage = malloc(bytes);
    if (storage)
        ++allocator->outstanding;
    return storage;
}

static void *pipeline_realloc(void *user, void *storage, size_t bytes)
{
    if (!storage)
        return pipeline_alloc(user, bytes);
    return refuse_allocation(user) ? NULL : realloc(storage, bytes);
}

static void pipeline_free(void *user, void *storage)
{
    PipelineAllocator *allocator = user;
    if (storage)
        --allocator->outstanding;
    free(storage);
}

static void check_rollback(const PropertyCase *test, MeshContext *ctx, MeshAccounting before,
                           const PipelineAllocator *allocator, size_t outstanding)
{
    property_expect_live(test, ctx, before.live_bytes);
    property_check(test, mesh_context_usage(ctx).emitted_bytes == before.emitted_bytes,
                   "allocator refusal", "failure changed emitted bytes");
    property_check(test, !allocator->until_refusal && allocator->outstanding == outstanding,
                   "allocator refusal", "refusal was missed or storage was retained");
}

static MeshGraph *implicit_graph(const PropertyCase *test, MeshContext *ctx,
                                 MeshNodeId *root, MeshNodeId *sensitivity)
{
    MeshGraph *graph = NULL;
    MeshNodeId input[4];
    property_status(test, ctx, "mesh_graph_create", mesh_graph_create(ctx, &graph), MESH_OK);
    for (size_t i = 0; i < sizeof input / sizeof *input; ++i)
        property_status(test, ctx, "mesh_graph_input", mesh_graph_input(graph, i, input + i), MESH_OK);
    property_status(test, ctx, point.operation_id, mesh_graph_add(graph, &point, input, 2, root), MESH_OK);
    const MeshNodeId derivative[] = {input[2], *root, input[3]};
    property_status(test, ctx, directional.operation_id,
                    mesh_graph_add(graph, &directional, derivative, 3, sensitivity), MESH_OK);
    const MeshNodeId outputs[OUTPUT_COUNT] = {*root, *sensitivity, *sensitivity};
    property_status(test, ctx, "mesh_graph_set_outputs",
                    mesh_graph_set_outputs(graph, outputs, OUTPUT_COUNT), MESH_OK);
    return graph;
}

static MeshValue *rational(const PropertyCase *test, MeshContext *ctx, const int64_t *values, size_t count)
{
    return property_vector(test, ctx, MESH_DOMAIN_Q, values, NULL, count);
}

static void initial_inputs(const PropertyCase *test, MeshContext *ctx, MeshValue **v)
{
    /* Contract z^2 - 1, then differentiate z^2 - theta at the returned state. */
    v[0] = rational(test, ctx, (int64_t[]){0, 1, 2, 0, -1, 0}, 6);
    v[1] = property_vector(test, ctx, MESH_DOMAIN_Q,
                           (int64_t[]){1, 3, 1}, (uint32_t[]){2, 2, 2}, 3);
    v[2] = rational(test, ctx, (int64_t[]){0, 1, 2, 0, 0, -1, 0, 1}, 8);
    v[3] = rational(test, ctx, (int64_t[]){1, 3}, 2);
}

static void check_result(const PropertyCase *test, MeshContext *ctx, const MeshValue *root,
                         const MeshValue *sensitivity, int64_t z, int64_t direction)
{
    property_expect_exact_vector(test, root, MESH_DOMAIN_Q, 1);
    property_expect_exact_vector(test, sensitivity, MESH_DOMAIN_Q, 1);
    property_expect_entry(test, ctx, root, 0, z, 1);
    /* Direct differentiation of the closed form ±sqrt(theta). */
    property_expect_entry(test, ctx, sensitivity, 0, z < 0 ? -direction : direction, 2);
}

static void direct(const PropertyCase *test, MeshContext *ctx, const MeshValue *const *v,
                   int64_t z, int64_t direction)
{
    MeshValue *root = property_call(test, ctx, POINT, &point, v, 2, NULL, MESH_OK);
    const MeshValue *args[] = {v[2], root, v[3]};
    MeshValue *sensitivity = property_call(test, ctx, DIRECTION, &directional, args, 3, NULL, MESH_OK);
    check_result(test, ctx, root, sensitivity, z, direction);
    mesh_value_release(sensitivity);
    mesh_value_release(root);
}

static void run_success(const PropertyCase *test, MeshContext *ctx, MeshPlan *plan,
                        const MeshValue *const *v, int64_t z, int64_t direction)
{
    const size_t live = mesh_context_usage(ctx).live_bytes;
    MeshValue *outputs[OUTPUT_COUNT] = {0};
    property_status(test, ctx, "mesh_plan_run",
                    mesh_plan_run(ctx, plan, v, 4, outputs, OUTPUT_COUNT), MESH_OK);
    check_result(test, ctx, outputs[0], outputs[1], z, direction);
    mesh_value_release(outputs[1]);
    check_result(test, ctx, outputs[0], outputs[2], z, direction);
    mesh_value_release(outputs[2]);
    mesh_value_release(outputs[0]);
    property_expect_live(test, ctx, live);
}

static void run_failure(const PropertyCase *test, MeshContext *ctx, MeshPlan *plan,
                        const MeshValue *const *v, size_t capacity, MeshApiStatus expected,
                        MeshNodeId node, const char *operation)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *outputs[OUTPUT_COUNT] = {(MeshValue *)v[0], (MeshValue *)v[2], (MeshValue *)v[3]};
    property_status(test, ctx, "mesh_plan_run", mesh_plan_run(ctx, plan, v, 4, outputs, capacity), expected);
    const MeshDiagnostic d = mesh_context_diagnostic(ctx);
    if (operation)
        property_check(test, d.node == node && d.operation_id && !strcmp(d.operation_id, operation),
                       "mesh_plan_run", "diagnostic identified the wrong failing stage");
    property_check(test, outputs[0] == v[0] && outputs[1] == v[2] && outputs[2] == v[3],
                   "mesh_plan_run", "a failed run changed an output slot");
    const MeshAccounting after = mesh_context_usage(ctx);
    property_check(test, before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes,
                   "mesh_plan_run", "a failed run retained storage or emitted bytes");
}

static void vector_descriptor(const PropertyCase *test, MeshContext *ctx, PipelineAllocator *allocator)
{
    uint64_t label = UINT64_MAX;
    uint32_t limb = 7;
    MeshNumberInput entry = {.numerator = {1, 1, &limb}};
    MeshNumericVectorInput descriptor = {MESH_DOMAIN_Z, 1, &label, &entry};
    MeshValue *vector = NULL;
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t outstanding = allocator->outstanding;
    allocator->until_refusal = 2; /* Refuse the payload after allocating its value handle. */
    property_status(test, ctx, "mesh_value_import",
                    mesh_value_import(ctx, "vector.number@1", &descriptor, sizeof descriptor, &vector), MESH_NOMEM);
    property_check(test, !vector, "mesh_value_import", "published a value on allocation failure");
    check_rollback(test, ctx, before, allocator, outstanding);

    vector = property_import(test, ctx, "vector.number@1", &descriptor, sizeof descriptor);
    label = 0;
    limb = 9;
    property_expect_exact_vector(test, vector, MESH_DOMAIN_Z, 1);
    MeshAxisGroup group;
    property_status(test, ctx, "mesh_value_axis_group",
                    mesh_value_axis_group(vector, "domain", 0, &group), MESH_OK);
    property_check(test, group.id_base == UINT64_MAX && group.count == 1 && group.arity == 1,
                   "mesh_value_axis_group", "lost the maximum axis label");
    property_expect_integers(test, ctx, vector, (int64_t[]){7}, 1);
    mesh_value_release(vector);
    property_expect_live(test, ctx, before.live_bytes);
}

static void pipeline(PropertyCase *test)
{
    PipelineAllocator allocator = {.until_refusal = 2};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&allocator, pipeline_alloc, pipeline_realloc, pipeline_free};
    MeshContext *ctx = NULL;
    property_status(test, NULL, "mesh_context_create", mesh_context_create(&config, &ctx), MESH_NOMEM);
    property_check(test, !ctx && !allocator.until_refusal && !allocator.outstanding,
                   "mesh_context_create", "failure published a context or retained storage");
    property_status(test, NULL, "mesh_context_create", mesh_context_create(&config, &ctx), MESH_OK);
    const size_t empty = mesh_context_usage(ctx).live_bytes;
    vector_descriptor(test, ctx, &allocator);

    ++test->index;
    MeshValue *v[4];
    initial_inputs(test, ctx, v);
    const MeshValue *inputs[] = {v[0], v[1], v[2], v[3]};
    MeshNodeId root, sensitivity;
    MeshGraph *graph = NULL;
    MeshAccounting before = mesh_context_usage(ctx);
    size_t outstanding = allocator.outstanding;
    allocator.until_refusal = 1;
    property_status(test, ctx, "mesh_graph_create", mesh_graph_create(ctx, &graph), MESH_NOMEM);
    property_check(test, !graph, "mesh_graph_create", "published a graph on allocation failure");
    check_rollback(test, ctx, before, &allocator, outstanding);

    graph = implicit_graph(test, ctx, &root, &sensitivity);
    MeshPlan *plan = NULL;
    before = mesh_context_usage(ctx);
    outstanding = allocator.outstanding;
    allocator.until_refusal = 3; /* Refuse the outputs after allocating the plan and its nodes. */
    property_status(test, ctx, "mesh_plan_compile", mesh_plan_compile(ctx, graph, inputs, 4, NULL, &plan), MESH_NOMEM);
    property_check(test, !plan, "mesh_plan_compile", "published a plan on allocation failure");
    check_rollback(test, ctx, before, &allocator, outstanding);

    property_status(test, ctx, "mesh_plan_compile", mesh_plan_compile(ctx, graph, inputs, 4, NULL, &plan), MESH_OK);
    mesh_graph_release(graph);
    property_check(test, mesh_plan_output_count(plan) == OUTPUT_COUNT,
                   "mesh_plan_output_count", "wrong output count");
    MeshBlob explanation = {0};
    property_status(test, ctx, "mesh_plan_explain", mesh_plan_explain(ctx, plan, &explanation), MESH_OK);
    property_check(test, strstr(explanation.data, POINT) && strstr(explanation.data, DIRECTION),
                   "mesh_plan_explain", "the compiled plan does not identify both specialists");
    mesh_blob_release(ctx, &explanation);

    direct(test, ctx, inputs, 1, 3);
    before = mesh_context_usage(ctx);
    outstanding = allocator.outstanding;
    allocator.until_refusal = 3; /* Refuse the staging array after allocating the run workspace. */
    run_failure(test, ctx, plan, inputs, OUTPUT_COUNT, MESH_NOMEM, 0, NULL);
    check_rollback(test, ctx, before, &allocator, outstanding);
    run_success(test, ctx, plan, inputs, 1, 3);
    ++test->index;
    run_failure(test, ctx, plan, inputs, OUTPUT_COUNT - 1, MESH_BUFFER_SMALL, 0, NULL);

    /* This passes the plan's shape and width checks, so the first node runs.
     * With M = 3/2, the derivative of the iteration at the center is -2. */
    ++test->index;
    MeshValue *bad_box = property_vector(test, ctx, MESH_DOMAIN_Q,
                                         (int64_t[]){1, 3, 3}, (uint32_t[]){2, 2, 2}, 3);
    inputs[1] = bad_box;
    run_failure(test, ctx, plan, inputs, OUTPUT_COUNT, MESH_GUARANTEE, root, point.operation_id);
    inputs[1] = v[1];
    mesh_value_release(bad_box);

    /* S97 still finds 1. S87 rejects it for the substituted theta = -1.
     * All output positions must stay untouched when only the second node fails. */
    ++test->index;
    MeshValue *bad_parameter = rational(test, ctx, (int64_t[]){-1, 3}, 2);
    inputs[3] = bad_parameter;
    run_failure(test, ctx, plan, inputs, OUTPUT_COUNT, MESH_GUARANTEE, sensitivity, directional.operation_id);
    mesh_value_release(bad_parameter);

    /* A new box and parameter direction of the same shape reuse the plan on the other branch. */
    ++test->index;
    MeshValue *negative = property_vector(test, ctx, MESH_DOMAIN_Q,
                                          (int64_t[]){-3, -1, -1}, (uint32_t[]){2, 2, 2}, 3);
    MeshValue *new_direction = rational(test, ctx, (int64_t[]){1, 2}, 2);
    inputs[1] = negative;
    inputs[3] = new_direction;
    direct(test, ctx, inputs, -1, 2);
    run_success(test, ctx, plan, inputs, -1, 2);
    mesh_value_release(new_direction);
    mesh_value_release(negative);

    ++test->index;
    inputs[1] = v[1];
    inputs[3] = v[3];
    MeshValue *outputs[OUTPUT_COUNT] = {0};
    property_status(test, ctx, "mesh_plan_run",
                    mesh_plan_run(ctx, plan, inputs, 4, outputs, OUTPUT_COUNT), MESH_OK);
    mesh_plan_release(plan);
    for (size_t i = 0; i < sizeof v / sizeof *v; ++i)
        mesh_value_release(v[i]);

    before = mesh_context_usage(ctx);
    outstanding = allocator.outstanding;
    MeshBlob blob = {0};
    allocator.until_refusal = 2; /* Refuse the owned blob after building the exported array. */
    property_status(test, ctx, "mesh_value_export",
                    mesh_value_export(ctx, outputs[0], "array/row-major-i64", NULL, 0, &blob), MESH_NOMEM);
    property_check(test, !blob.data && !blob.size && !blob._owned,
                   "mesh_value_export", "published a blob on allocation failure");
    check_rollback(test, ctx, before, &allocator, outstanding);
    property_expect_integers(test, ctx, outputs[0], (int64_t[]){1}, 1);

    check_result(test, ctx, outputs[0], outputs[1], 1, 3);
    mesh_value_release(outputs[1]);
    check_result(test, ctx, outputs[0], outputs[2], 1, 3);
    mesh_value_release(outputs[2]);
    mesh_value_release(outputs[0]);
    property_expect_live(test, ctx, empty);
    property_destroy(test, ctx);
    property_check(test, !allocator.outstanding, "mesh_context_destroy", "allocator still owns storage");
}

static void low_budget(PropertyCase *test)
{
    const MeshConfig default_config = mesh_config_default();
    MeshContext *ctx = property_context(test, default_config.budget.work_units);
    const size_t empty = mesh_context_usage(ctx).live_bytes;
    MeshValue *v[4];
    initial_inputs(test, ctx, v);
    const MeshValue *inputs[] = {v[0], v[1], v[2], v[3]};
    MeshNodeId root, sensitivity;
    MeshGraph *graph = implicit_graph(test, ctx, &root, &sensitivity);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshPlan *plan = NULL;
    property_status(test, ctx, "mesh_plan_compile", mesh_plan_compile(ctx, graph, inputs, 4, NULL, &plan), MESH_BUDGET);
    property_check(test, !plan, "mesh_plan_compile", "published a plan on budget failure");
    const MeshAccounting after = mesh_context_usage(ctx);
    property_check(test, before.live_bytes == after.live_bytes && before.emitted_bytes == after.emitted_bytes,
                   "mesh_plan_compile", "budget failure retained storage or emitted bytes");
    mesh_graph_release(graph);
    for (size_t i = 0; i < sizeof v / sizeof *v; ++i)
        mesh_value_release(v[i]);
    property_expect_live(test, ctx, empty);
    property_destroy(test, ctx);
}

int main(void)
{
    PropertyCase test = {.name = "contraction to implicit derivative"};
    pipeline(&test);
    ++test.index;
    low_budget(&test);
    puts("registration_oracle " POINT " inputs=4,4 domain=4 case=pipeline-branch-state checks=2");
    puts("registration_oracle " DIRECTION " inputs=4,4,4 domain=4 case=pipeline-closed-form checks=2");
    puts("S97 to S87: reused plan, duplicate outputs, retained payload and refusal cleanup");
    return 0;
}
