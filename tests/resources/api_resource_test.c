#include <mesh/formats/bounds.h>
#include <mesh/formats/discrete.h>
#include <mesh/formats/legacy.h>
#include <mesh/formats/symbolic.h>
#include <mesh/formats/simulation.h>
#include <mesh/formats/expression.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/process.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_discrete.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/structured_numeric.h>
#include <mesh/formats/tensor.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t calls;
    size_t fail_on;
    size_t bytes;
} FaultAllocator;

typedef union {
    size_t bytes;
    max_align_t alignment;
} Allocation;

static void *test_alloc(void *user, size_t bytes)
{
    FaultAllocator *allocator = user;
    if (++allocator->calls == allocator->fail_on) {
        return NULL;
    }
    assert(bytes <= SIZE_MAX - sizeof(Allocation));
    Allocation *allocation = malloc(sizeof *allocation + bytes);
    assert(allocation != NULL);
    allocation->bytes = bytes;
    allocator->bytes += bytes;
    return allocation + 1;
}

static void *test_realloc(void *user, void *memory, size_t bytes)
{
    if (memory == NULL) {
        return test_alloc(user, bytes);
    }
    FaultAllocator *allocator = user;
    if (++allocator->calls == allocator->fail_on) {
        return NULL;
    }
    assert(bytes <= SIZE_MAX - sizeof(Allocation));
    Allocation *old = (Allocation *)memory - 1;
    const size_t old_size = old->bytes;
    Allocation *updated = realloc(old, sizeof *updated + bytes);
    assert(updated != NULL);
    updated->bytes = bytes;
    allocator->bytes = allocator->bytes - old_size + bytes;
    return updated + 1;
}

static void test_free(void *user, void *memory)
{
    FaultAllocator *allocator = user;
    Allocation *allocation = (Allocation *)memory - 1;
    allocator->bytes -= allocation->bytes;
    free(allocation);
}

/* Run one host workflow normally, then inject failure at each heap request. */
static size_t run_case(size_t fail_on)
{
    FaultAllocator allocator = { .fail_on = fail_on };
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){ &allocator, test_alloc, test_realloc, test_free };
    config.budget.resident_bytes = 153;

    const MeshIntegerAffine first = { 9, 1 };
    const MeshIntegerAffine second = { 5, 5 };
    const MeshAttr width = { .key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 1000000 };
    const MeshRequest compare = { .operation_id = "map.compare", .attrs = &width, .attr_count = 1 };
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *left = NULL;
    MeshValue *right = NULL;
    MeshBlob blob = {0};
    MeshValue *outputs[3] = {0};
    MeshNodeId a, b, result;

    MeshApiStatus status = mesh_context_create(&config, &ctx);
    if (status != MESH_OK) {
        assert(ctx == NULL);
        goto end;
    }
    status = mesh_value_import(ctx, "legacy.integer_affine@1", &first, sizeof first, &left);
    if (status != MESH_OK) {
        goto end;
    }
    status = mesh_value_import(ctx, "legacy.integer_affine@1", &second, sizeof second, &right);
    if (status != MESH_OK) {
        goto end;
    }
    status = mesh_graph_create(ctx, &graph);
    if (status != MESH_OK || (status = mesh_graph_input(graph, 0, &a)) != MESH_OK ||
        (status = mesh_graph_input(graph, 1, &b)) != MESH_OK) {
        goto end;
    }
    const MeshNodeId args[] = { a, b };
    status = mesh_graph_add(graph, &compare, args, 2, &result);
    if (status != MESH_OK) {
        goto end;
    }
    const MeshNodeId roots[] = { result, a, result };
    status = mesh_graph_set_outputs(graph, roots, 3);
    if (status != MESH_OK) {
        goto end;
    }
    const MeshValue *const inputs[] = { left, right };
    status = mesh_plan_compile(ctx, graph, inputs, 2, NULL, &plan);
    if (status != MESH_OK) {
        goto end;
    }
    mesh_graph_release(graph);
    graph = NULL;
    const size_t before_run = mesh_context_usage(ctx).charged_work;
    status = mesh_plan_run(ctx, plan, inputs, 2, outputs, 3);
    if (status != MESH_OK) {
        assert(outputs[0] == NULL && outputs[1] == NULL && outputs[2] == NULL);
        assert(mesh_context_usage(ctx).charged_work > before_run);
        goto end;
    }
    assert(outputs[0] == outputs[2] && outputs[1] == left);
    status = mesh_value_export(ctx, outputs[0], "text/canonical", NULL, 0, &blob);
    if (status != MESH_OK) {
        assert(blob._owned == NULL);
        goto end;
    }
    assert(blob.size != 0 && ((const char *)blob.data)[blob.size] == '\0');
    assert(mesh_context_usage(ctx).emitted_bytes == blob.size);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);

end:
    if (fail_on == 0) {
        assert(status == MESH_OK);
    } else {
        assert(status == MESH_NOMEM);
    }
    if (ctx != NULL) {
        assert(mesh_context_usage(ctx).live_bytes == allocator.bytes + config.budget.resident_bytes);
        mesh_blob_release(ctx, &blob);
        for (size_t i = 0; i < sizeof outputs / sizeof outputs[0]; ++i) {
            mesh_value_release(outputs[i]);
        }
        mesh_plan_release(plan);
        mesh_graph_release(graph);
        mesh_value_release(right);
        mesh_value_release(left);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    assert(allocator.bytes == 0);
    return allocator.calls;
}

static size_t run_wide_bridge(size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){ &allocator, test_alloc, test_realloc, test_free };
    const uint32_t limb[] = { 7, 0, 1 };
    const uint64_t axes[] = { 0, 1 }, supports[] = { 0, 2 };
    const MeshNumberInput coefficients[] = {
        { .numerator = { 1, 3, limb } }, { .numerator = { -1, 3, limb } },
    };
    const MeshSymbolicInput description = { 2, 2, axes, supports, coefficients, MESH_DOMAIN_Z };
    const MeshRequest request = { .operation_id = "convert.cp" };
    MeshContext *ctx = NULL;
    MeshValue *poly = NULL, *cp = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &description,
                             sizeof description, &poly) == MESH_OK);
    const size_t before = allocator.calls;
    allocator.fail_on = fail_on ? before + fail_on : 0;
    const MeshValue *args[] = { poly };
    MeshApiStatus status = mesh_call(ctx, &request, args, 1, NULL, &cp);
    const size_t calls = allocator.calls - before;
    if (fail_on) {
        assert(status == MESH_NOMEM && !cp);
    } else {
        assert(status == MESH_OK && cp);
        const MeshRequest sum = { .operation_id = "function.sum" };
        const MeshValue *cp_arg[] = { cp };
        MeshValue *total = NULL;
        assert(mesh_call(ctx, &sum, cp_arg, 1, NULL, &total) == MESH_OK);
        MeshBlob canonical = {0};
        assert(mesh_value_export(ctx, total, "text/canonical", NULL, 0, &canonical) == MESH_OK);
        assert(!strcmp(canonical.data, "36893488147419103246"));
        mesh_blob_release(ctx, &canonical);
        mesh_value_release(total);
    }
    assert(mesh_context_usage(ctx).live_bytes == allocator.bytes);
    mesh_value_release(cp);
    mesh_value_release(poly);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(allocator.bytes == 0);
    return calls;
}

static size_t run_layered_solve(size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){ &allocator, test_alloc, test_realloc, test_free };
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t one = 1;
    const MeshNumberInput unit = { .numerator = { 1, 1, &one } };
    const uint64_t layers[] = { 0, 1 };
    const MeshNumberInput zero = {0};
    const MeshNumberInput forcing[] = { zero, unit };
    const MeshNilpotentEdgeInput edge = { 0, 1, 0, unit };
    const MeshNilpotentFamilyInput input = { MESH_DOMAIN_Z, 2, 1, 1, layers, forcing, &edge, 1 };
    MeshValue *family = NULL;
    assert(mesh_value_import(ctx, "system.nilpotent_family@1", &input, sizeof input, &family) == MESH_OK);
    const MeshValue *operands[] = { family };
    const MeshRequest solve = { .operation_id = "system.solve_family" };
    const size_t before = allocator.calls;
    allocator.fail_on = fail_on ? before + fail_on : 0;
    MeshValue *out = NULL;
    const MeshApiStatus status = mesh_call(ctx, &solve, operands, 1, NULL, &out);
    const size_t allocations = allocator.calls - before;
    if (fail_on) assert(status == MESH_NOMEM && out == NULL);
    else assert(status == MESH_OK && out != NULL);
    assert(mesh_context_usage(ctx).live_bytes == allocator.bytes);
    mesh_value_release(out);
    mesh_value_release(family);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(allocator.bytes == 0);
    return allocations;
}

static size_t run_reverse_derivative(size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){ &allocator, test_alloc, test_realloc, test_free };
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t one = 1;
    const MeshNumberInput unit = { .numerator = { 1, 1, &one } };
    const MeshNumericVectorInput point = { MESH_DOMAIN_Q, 1, NULL, &unit };
    const MeshExpressionNode nodes[] = {
        { .op = MESH_EXPR_INPUT, .slot = 0 }, { .op = MESH_EXPR_POWER, .left = 0, .exponent = 5 },
    };
    const MeshExpressionInput expression = { MESH_DOMAIN_Q, 1, 2, 1, NULL, nodes };
    MeshValue *program = NULL, *coordinates = NULL;
    assert(mesh_value_import(ctx, "expression.dag@1", &expression, sizeof expression, &program) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &coordinates) == MESH_OK);
    const MeshValue *operands[] = { program, coordinates };
    const MeshRequest request = { .operation_id = "calculus.gradient" };
    const size_t before = allocator.calls;
    allocator.fail_on = fail_on ? before + fail_on : 0;
    MeshValue *out = NULL;
    const MeshApiStatus status = mesh_call(ctx, &request, operands, 2, NULL, &out);
    const size_t allocations = allocator.calls - before;
    if (fail_on) assert(status == MESH_NOMEM && out == NULL);
    else assert(status == MESH_OK && out != NULL);
    assert(mesh_context_usage(ctx).live_bytes == allocator.bytes);
    mesh_value_release(out);
    mesh_value_release(coordinates);
    mesh_value_release(program);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(allocator.bytes == 0);
    return allocations;
}

static size_t run_small_system(bool woodbury, size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshWoodburyInput update = {MESH_DOMAIN_Q, 1, 1, &unit, &unit, &unit, &unit, &twice, &unit, &twice};
    const MeshRidgeDesignInput design = {MESH_DOMAIN_Q, 1, 1, 1, &unit, &unit, &twice, unit};
    MeshValue *model = NULL;
    if (woodbury)
        assert(mesh_value_import(ctx, "system.woodbury@1", &update, sizeof update, &model) == MESH_OK);
    else
        assert(mesh_value_import(ctx, "linear.design_low_rank@1", &design, sizeof design, &model) == MESH_OK);
    const MeshValue *operands[] = {model};
    const MeshRequest request = {.operation_id = woodbury ? "system.solve_updated" : "optimization.ridge_solve"};
    const MeshAccounting usage = mesh_context_usage(ctx);
    const size_t start = allocator.calls;
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = model;
    const MeshApiStatus status = mesh_call_specialist(ctx, woodbury ? "S28" : "S50", &request, operands, 1,
                                                     NULL, &result);
    const size_t allocations = allocator.calls - start;
    if (fail_on) {
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(status == MESH_NOMEM && result == model);
        assert(after.live_bytes == usage.live_bytes && after.charged_work > usage.charged_work);
    } else {
        assert(status == MESH_OK && result != model);
        /* Both one-dimensional systems give an exact unit solution. */
        const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
        const MeshRequest get = {"vector.entry", &index, 1};
        const MeshValue *entries[] = {result};
        MeshValue *value = NULL;
        int64_t answer = 0;
        assert(mesh_call(ctx, &get, entries, 1, NULL, &value) == MESH_OK);
        assert(mesh_value_get_i64(ctx, value, &answer) == MESH_OK && answer == 1);
        mesh_value_release(value);
        mesh_value_release(result);
    }
    assert(mesh_context_usage(ctx).live_bytes == allocator.bytes);
    mesh_value_release(model);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static void check_output_limit(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = 0;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const MeshIntegerAffine map = {1, 0};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &map, sizeof map, &value) == MESH_OK);
    const MeshValue *const args[] = { value, value };
    const MeshAttr exponent = { .key = "bits", .kind = MESH_ATTR_U64, .as.u64 = 1000000 };
    const MeshRequest request = { .operation_id = "map.compare", .attrs = &exponent, .attr_count = 1 };
    MeshValue *comparison = NULL;
    MeshValue *count = NULL;
    assert(mesh_call(ctx, &request, args, 2, NULL, &comparison) == MESH_OK);
    size_t children = 0;
    assert(mesh_tuple_size(comparison, &children) == MESH_OK && children == 2);
    assert(mesh_tuple_get(ctx, comparison, 1, &count) == MESH_OK);
    int64_t untouched = 73;
    assert(mesh_value_get_i64(ctx, count, &untouched) == MESH_BUDGET);
    assert(untouched == 73 && mesh_context_usage(ctx).emitted_bytes == 0);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, count, "text/canonical", NULL, 0, &blob) == MESH_BUDGET);
    assert(blob._owned == NULL);
    mesh_value_release(count);
    mesh_value_release(comparison);
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static size_t run_faulted_import(const char *selector, const void *input, size_t input_size, size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    const MeshIntegerAffine identity = {1, 0};
    MeshValue *original = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "legacy.integer_affine@1", &identity, sizeof identity, &original) == MESH_OK);
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t start = allocator.calls;
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = original;
    const MeshApiStatus status = mesh_value_import(ctx, selector, input, input_size, &result);
    const size_t allocations = allocator.calls - start;
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == allocator.bytes && after.charged_work > before.charged_work);
    if (fail_on) {
        assert(status == MESH_NOMEM && result == original && after.live_bytes == before.live_bytes);
    } else {
        if (status != MESH_OK)
            fprintf(stderr, "%s import returned %s (%s)\n", selector, mesh_status_string(status),
                    mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK && result != original);
        mesh_value_release(result);
    }
    mesh_value_release(original);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(allocator.bytes == 0);
    return allocations;
}

static size_t check_certificates(void)
{
    const uint64_t id = 9, shape = 2;
    const int64_t constants[] = {2, 2}, factors[] = {-1, 3}, diagonal[] = {2, 0, 0, -3};
    const MeshCertifiedConstantI64Input constant = {&id, &shape, 1, constants, 2};
    const MeshCertifiedProductI64Input product = {{&id, &shape, 1, 1, factors, 2}, factors, 2};
    const MeshCertifiedDiagonalI64Input band = {2, diagonal, 4};
    const struct {
        const char *selector;
        const void *input;
        size_t size;
    } cases[] = {{"function.dense_constant_certified@1", &constant, sizeof constant},
                 {"function.dense_product_certified@1", &product, sizeof product},
                 {"linear.dense_diagonal_certified@1", &band, sizeof band}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const size_t count = run_faulted_import(cases[i].selector, cases[i].input, cases[i].size, 0);
        assert(count > 0);
        for (size_t fault = 1; fault <= count; ++fault)
            run_faulted_import(cases[i].selector, cases[i].input, cases[i].size, fault);
        checked += count;
    }
    return checked;
}

typedef struct {
    const char *format;
    const void *data;
    size_t size;
} FaultInput;

typedef enum { NO_SECOND_OPERAND, SECOND_MATRIX, SECOND_VECTOR } FaultOperands;

typedef struct {
    const char *implementation, *operation, *result_format;
    FaultOperands operands;
    MeshDomain result_domain;
} FaultOperation;

static void check_foreign_operands(MeshContext *ctx, const FaultInput *input,
                                   const MeshNumericVectorInput *rhs, const FaultOperation *operation,
                                   const MeshRequest *request, const MeshValue *const args[2],
                                   size_t n, const MeshPolicy *policy, MeshValue *original)
{
    MeshContext *other = NULL;
    MeshValue *source = NULL, *vector = NULL;
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    assert(mesh_value_import(other, input->format, input->data, input->size, &source) == MESH_OK);
    if (operation->operands == SECOND_VECTOR)
        assert(mesh_value_import(other, "vector.number@1", rhs, sizeof *rhs, &vector) == MESH_OK);
    const MeshValue *foreign[] = {source, vector ? vector : source};
    const MeshAccounting before = mesh_context_usage(ctx);
    for (size_t i = 0; i < n; ++i) {
        const MeshValue *mixed[] = {args[0], args[1]};
        mixed[i] = foreign[i];
        MeshValue *result = original;
        assert(mesh_call_specialist(ctx, operation->implementation, request, mixed, n, policy,
                                    &result) == MESH_INVALID);
        assert(result == original);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    mesh_value_release(vector);
    mesh_value_release(source);
    assert(mesh_context_destroy(other) == MESH_OK);
}

static size_t run_pinned_operation(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                   const FaultOperation *operation, const MeshRequest *request,
                                   bool explicit_output, size_t fail_on, bool foreign_guards)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *vector = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, input->format, input->data, input->size, &source) == MESH_OK);
    if (operation->operands == SECOND_VECTOR)
        assert(mesh_value_import(ctx, "vector.number@1", rhs, sizeof *rhs, &vector) == MESH_OK);
    const MeshValue *args[] = {source, vector ? vector : source};
    const size_t n = operation->operands == NO_SECOND_OPERAND ? 1 : 2;
    MeshPolicy policy = mesh_policy_default();
    if (operation->result_domain == MESH_DOMAIN_INTERVAL)
        policy.precision = MESH_PRECISION_ENCLOSED;
    if (explicit_output) {
        policy.compact_only = false;
        policy.allow_dense = true;
    }
    const size_t start = allocator.calls;
    const MeshAccounting before = mesh_context_usage(ctx);
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = source;
    const MeshApiStatus status = mesh_call_specialist(ctx, operation->implementation, request, args, n, &policy,
                                                     &result);
    const size_t allocations = allocator.calls - start;
    if (fail_on) {
        if (status != MESH_NOMEM || result != source)
            fprintf(stderr, "%s fault %zu returned %s\n", operation->implementation, fail_on, mesh_status_string(status));
        assert(status == MESH_NOMEM && result == source && allocations >= fail_on);
    } else {
        if (status != MESH_OK)
            fprintf(stderr, "%s returned %s (%s)\n", operation->implementation, mesh_status_string(status),
                    mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK && result != source);
        MeshValueInfo info;
        assert(mesh_value_describe(result, &info) == MESH_OK);
        assert(!strcmp(info.format_id, operation->result_format) && info.domain == operation->result_domain &&
               info.guarantee == policy.precision);
        mesh_value_release(result);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes);
    if (!fail_on && explicit_output)
        assert(after.emitted_bytes > before.emitted_bytes);
    else
        assert(after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work > before.charged_work);
    if (!fail_on && foreign_guards)
        check_foreign_operands(ctx, input, rhs, operation, request, args, n, &policy, source);
    mesh_value_release(vector);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static size_t sweep_import(const FaultInput *input)
{
    const size_t allocations = run_faulted_import(input->format, input->data, input->size, 0);
    assert(allocations > 0);
    for (size_t fault = 1; fault <= allocations; ++fault)
        run_faulted_import(input->format, input->data, input->size, fault);
    return allocations;
}

static size_t sweep_pinned_request(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                   const FaultOperation *operation, const MeshRequest *request,
                                   bool explicit_output, bool foreign_guards)
{
    const size_t allocations = run_pinned_operation(input, rhs, operation, request, explicit_output, 0, foreign_guards);
    assert(allocations > 0);
    for (size_t fault = 1; fault <= allocations; ++fault)
        run_pinned_operation(input, rhs, operation, request, explicit_output, fault, false);
    return allocations;
}

static void check_pinned_operation_budgets(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                          const FaultOperation *op, const MeshRequest *request);

static size_t sweep_pinned_operations(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                      const FaultOperation *ops, size_t length, const MeshAttr *attr,
                                      bool foreign_guards)
{
    size_t checked = 0;
    for (size_t i = 0; i < length; ++i) {
        const MeshRequest request = {ops[i].operation, attr, attr ? 1 : 0};
        checked += sweep_pinned_request(input, rhs, &ops[i], &request, false, foreign_guards);
        check_pinned_operation_budgets(input, rhs, &ops[i], &request);
    }
    return checked;
}

static size_t check_grouped_allocations(void)
{
    const MeshAxisGroup groups[] = {{8, 2, 2}, {30, 1, 3}};
    const uint64_t multiplicities[] = {1, 1, 0, 1, 0};
    const MeshAttr counts = {"counts", MESH_ATTR_U64_LIST, {.u64_list = {multiplicities, 5}}};
    const uint32_t magnitudes[] = {1, 2, 0, 3, 1}, one = 1, two = 2;
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_BOOL, MESH_DOMAIN_INTERVAL};
    const char *results[] = {"scalar.bigint@1", "scalar.natural@1", "scalar.rational@1", "scalar.bool@1",
                             "scalar.interval@1"};
    size_t checked = 0, imports = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MeshDomain domain = domains[i];
        MeshNumberInput coefficients[5] = {0};
        for (size_t f = 0; f < sizeof coefficients / sizeof *coefficients; ++f) {
            const uint32_t *magnitude = domain == MESH_DOMAIN_BOOL ? &one : magnitudes + f;
            const int sign = f == 0 && (domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_Q) ? -1 : 1;
            if (magnitudes[f])
                coefficients[f].numerator = (MeshIntegerInput){sign, 1, magnitude};
            if (domain == MESH_DOMAIN_Q && magnitudes[f])
                coefficients[f].denominator = (MeshIntegerInput){1, 1, &two};
            if (domain == MESH_DOMAIN_INTERVAL)
                coefficients[f].interval = (MeshInterval){(double)magnitudes[f], (double)magnitudes[f] + 0.25};
        }
        const MeshGroupedProductInput schema = {domain, groups, 2, coefficients, 5};
        const FaultInput input = {"function.grouped_product@1", &schema, sizeof schema};
        const FaultOperation reductions[] = {
            {"S16.grouped.sum.v1", "function.sum", results[i], NO_SECOND_OPERAND, domain},
            {"S16.grouped.contract.v1", "function.contract", results[i], SECOND_MATRIX, domain},
        };
        const FaultOperation evaluate = {"S16.grouped.evaluate_counts.v1", "function.evaluate_counts",
                                         results[i], NO_SECOND_OPERAND, domain};
        imports += sweep_import(&input);
        checked += sweep_pinned_operations(&input, NULL, reductions, 2, NULL, true);
        checked += sweep_pinned_operations(&input, NULL, &evaluate, 1, &counts, true);
    }
    printf("Grouped products passed %zu import and %zu route allocation failures across 15 route and domain pairs.\n",
           imports, checked);
    return imports + checked;
}

static size_t check_scalar_promotion_allocations(void)
{
    const uint32_t magnitude[] = {9, 1, 1, 1}, divisor[] = {3, 0, 1};
    const MeshNumberInput integer = {.numerator = {-1, 4, magnitude}};
    const MeshNumberInput natural = {.numerator = {1, 4, magnitude}};
    const MeshNumberInput rational = {.numerator = {-1, 4, magnitude}, .denominator = {1, 3, divisor}};
    const int64_t small = INT64_MIN;
    const FaultInput inputs[] = {{"scalar.bigint@1", &integer, sizeof integer},
                                  {"scalar.natural@1", &natural, sizeof natural},
                                  {"scalar.i64@1", &small, sizeof small},
                                  {"scalar.rational@1", &rational, sizeof rational}};
    const FaultOperation exact[] = {
        {"S08.rational.bigint.v1", "convert.rational", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
        {"S08.rational.natural.v1", "convert.rational", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
        {"S08.rational.i64.v1", "convert.rational", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
    };
    const FaultOperation enclosed[] = {
        {"S08.interval.bigint.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
        {"S08.interval.natural.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
        {"S08.interval.i64.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
        {"S08.interval.rational.v1", "convert.interval", "scalar.interval@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        checked += sweep_import(&inputs[i]);
        checked += sweep_pinned_operations(&inputs[i], NULL, &enclosed[i], 1, NULL, true);
    }
    for (size_t i = 0; i < sizeof exact / sizeof *exact; ++i)
        checked += sweep_pinned_operations(&inputs[i], NULL, &exact[i], 1, NULL, true);
    return checked;
}

static size_t check_small_system_allocations(void)
{
    const uint32_t one = 1, two = 2, three = 3, limbs[] = {1, 0, 1}, doubled[] = {2, 0, 2};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput big = {.numerator = {1, 3, limbs}}, big2 = {.numerator = {1, 3, doubled}};
    const MeshNumberInput a0[] = {zero, twice, unit, zero}, u[] = {twice, zero}, v[] = {unit, unit};
    const MeshNumberInput w[] = {zero, unit}, x0[] = {unit, big}, f[] = {big2, unit};
    const MeshWoodburyInput wood = {MESH_DOMAIN_Q, 2, 1, a0, u, v, &unit, f, w, x0};
    const MeshNumberInput third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumberInput observation[] = {third, big};
    const MeshNumericVectorInput q_observer = {MESH_DOMAIN_Q, 2, NULL, observation};
    const MeshNumberInput enclosed_observation[] = {{.interval = {0.25, 0.5}}, {.interval = {-1.25, -1}}};
    const MeshNumericVectorInput i_observer = {MESH_DOMAIN_INTERVAL, 2, NULL, enclosed_observation};
    const MeshNumberInput design_u[] = {unit, twice}, design_v[] = {unit, {.numerator = {-1, 1, &one}}, twice};
    const MeshNumberInput responses[] = {{.numerator = {1, 3, limbs}, .denominator = {1, 1, &three}},
                                         {.numerator = {1, 3, doubled}, .denominator = {1, 1, &three}}};
    const MeshRidgeDesignInput ridge_q = {MESH_DOMAIN_Q, 2, 3, 1, design_u, design_v, responses, unit};
    const MeshNumberInput rational_weights[] = {responses[0], {.numerator = {-1, 3, limbs}}, responses[1]};
    const MeshNumericVectorInput q_weights = {MESH_DOMAIN_Q, 3, NULL, rational_weights};
    const MeshNumberInput iu[] = {{.interval = {1, 1.125}}, {.interval = {2, 2.125}}};
    const MeshNumberInput iv[] = {{.interval = {1, 1}}, {.interval = {-1, -1}}, {.interval = {2, 2}}};
    const MeshRidgeDesignInput ridge_interval = {MESH_DOMAIN_INTERVAL, 2, 3, 1, iu, iv, iu,
                                                  {.interval = {0.5, 0.75}}};
    const MeshNumberInput fixed[] = {{.interval = {0.375, 0.5}}, {.interval = {-0.5, -0.375}}, {.interval = {1, 1}}};
    const MeshNumericVectorInput i_weights = {MESH_DOMAIN_INTERVAL, 3, NULL, fixed};
    const struct {
        FaultInput model;
        const MeshNumericVectorInput *rhs;
        FaultOperation ops[2];
    } cases[] = {
        {{"system.woodbury@1", &wood, sizeof wood}, &q_observer,
         {{"S28.solve.v1", "system.solve_updated", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
          {"S28.observe.v1", "system.observe", "scalar.rational@1", SECOND_VECTOR, MESH_DOMAIN_Q}}},
        {{"system.woodbury@1/enclosed-input", &wood, sizeof wood}, &i_observer,
         {{"S28.solve.v1", "system.solve_updated", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
          {"S28.observe.interval.v1", "system.observe", "scalar.interval@1", SECOND_VECTOR, MESH_DOMAIN_INTERVAL}}},
        {{"linear.design_low_rank@1", &ridge_q, sizeof ridge_q}, &q_weights,
         {{"S50.ridge.v1", "optimization.ridge_solve", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
          {"S50.loss.v1", "optimization.loss", "scalar.rational@1", SECOND_VECTOR, MESH_DOMAIN_Q}}},
        {{"linear.design_low_rank@1", &ridge_interval, sizeof ridge_interval}, &i_weights,
         {{"S50.ridge.v1", "optimization.ridge_solve", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_INTERVAL},
          {"S50.loss.interval.v1", "optimization.loss", "scalar.interval@1", SECOND_VECTOR, MESH_DOMAIN_INTERVAL}}},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        checked += sweep_import(&cases[i].model);
        const FaultInput vector = {"vector.number@1", cases[i].rhs, sizeof *cases[i].rhs};
        checked += sweep_import(&vector);
        checked += sweep_pinned_operations(&cases[i].model, cases[i].rhs, cases[i].ops, 2, NULL, true);
    }
    return checked;
}

typedef enum { PUBLIC_DIRECT, PUBLIC_SUMMARY, PUBLIC_ALIAS } PublicBehavior;

typedef struct {
    const char *implementation, *result_format;
    const FaultInput *inputs[3];
    MeshRequest request;
    MeshPrecision precision;
    PublicBehavior behavior;
} PublicFaultCase;

static MeshApiStatus import_public_operand(MeshContext *ctx, const FaultInput *input, bool summarize,
                                           MeshValue **out)
{
    if (!summarize)
        return mesh_value_import(ctx, input->format, input->data, input->size, out);
    MeshValue *value = NULL;
    MeshApiStatus status = mesh_value_import(ctx, input->format, input->data, input->size, &value);
    if (status != MESH_OK)
        return status;
    const MeshRequest request = {.operation_id = "dynamics.summarize"};
    const MeshValue *args[] = {value};
    status = mesh_call_specialist(ctx, "S06.summarize.v1", &request, args, 1, NULL, out);
    mesh_value_release(value);
    return status;
}

static MeshValue *public_fault_operand(MeshContext *ctx, const FaultInput *input, bool summarize)
{
    MeshValue *value = NULL;
    assert(import_public_operand(ctx, input, summarize, &value) == MESH_OK);
    return value;
}

static size_t run_public_fault(const PublicFaultCase *test, size_t fail_on, size_t work_limit,
                               MeshApiStatus expected, size_t *total_work)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    config.budget.work_units = work_limit ? work_limit : SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *inputs[3] = {0};
    const MeshValue *args[3] = {0};
    size_t n = 0;
    for (; n < 3 && test->inputs[n]; ++n) {
        inputs[n] = public_fault_operand(ctx, test->inputs[n], n == 0 && test->behavior == PUBLIC_SUMMARY);
        args[n] = inputs[n];
    }
    MeshValue *left = inputs[0];
    MeshPolicy policy = mesh_policy_default();
    policy.precision = test->precision;
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t start = allocator.calls;
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = left;
    const MeshApiStatus status = mesh_call_specialist(ctx, test->implementation, &test->request, args, n,
                                                     &policy, &result);
    const size_t allocations = allocator.calls - start;
    if (status != expected)
        fprintf(stderr, "%s at fault %zu, work %zu returned %s (%s)\n", test->implementation, fail_on, work_limit,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == expected);
    if (status == MESH_OK) {
        MeshValueInfo info;
        assert((result == left) == (test->behavior == PUBLIC_ALIAS));
        assert(mesh_value_describe(result, &info) == MESH_OK);
        assert(!strcmp(info.format_id, test->result_format) && info.guarantee == test->precision);
        mesh_value_release(result);
    } else {
        assert(result == left);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes);
    assert(after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
    if (total_work) {
        *total_work = after.charged_work;
        MeshContext *other = NULL;
        MeshConfig other_config = mesh_config_default();
        other_config.budget.work_units = SIZE_MAX;
        assert(mesh_context_create(&other_config, &other) == MESH_OK);
        for (size_t i = 0; i < n; ++i) {
            MeshValue *foreign = public_fault_operand(other, test->inputs[i], i == 0 && test->behavior == PUBLIC_SUMMARY);
            const MeshValue *mixed[] = {args[0], args[1], args[2]};
            mixed[i] = foreign;
            result = left;
            assert(mesh_call_specialist(ctx, test->implementation, &test->request, mixed, n, &policy,
                                        &result) == MESH_INVALID);
            assert(result == left && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(foreign);
        }
        assert(mesh_context_destroy(other) == MESH_OK);
    }
    for (size_t i = 0; i < n; ++i) mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

typedef enum { PUBLIC_LIVE, PUBLIC_WORK } PublicBudgetKind;

static MeshApiStatus public_budget_trial(const PublicFaultCase *test, PublicBudgetKind kind, size_t limit,
                                        bool *reached_call)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    config.budget.work_units = kind == PUBLIC_WORK ? limit : SIZE_MAX;
    if (kind == PUBLIC_LIVE)
        config.budget.live_bytes = limit;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *inputs[3] = {0};
    const MeshValue *args[3] = {0};
    MeshApiStatus status = MESH_OK;
    size_t count = 0;
    for (; count < 3 && test->inputs[count]; ++count) {
        const MeshAccounting before = mesh_context_usage(ctx);
        status = import_public_operand(ctx, test->inputs[count], count == 0 && test->behavior == PUBLIC_SUMMARY,
                                       &inputs[count]);
        if (status != MESH_OK) {
            assert(inputs[count] == NULL && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            break;
        }
        args[count] = inputs[count];
    }
    if (reached_call)
        *reached_call = status == MESH_OK;
    if (status == MESH_OK) {
        MeshPolicy policy = mesh_policy_default();
        policy.precision = test->precision;
        MeshValue *out = inputs[0];
        const MeshAccounting before = mesh_context_usage(ctx);
        status = mesh_call_specialist(ctx, test->implementation, &test->request, args, count, &policy, &out);
        if (status == MESH_OK) {
            MeshValueInfo info;
            assert((out == inputs[0]) == (test->behavior == PUBLIC_ALIAS));
            assert(mesh_value_describe(out, &info) == MESH_OK);
            assert(!strcmp(info.format_id, test->result_format) && info.guarantee == test->precision);
            mesh_value_release(out);
        } else {
            assert(out == inputs[0] && mesh_context_usage(ctx).charged_work >= before.charged_work);
        }
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    if (status != MESH_OK && status != MESH_BUDGET)
        fprintf(stderr, "%s at %s cap %zu returned %s (%s)\n", test->implementation,
                kind == PUBLIC_LIVE ? "live" : "work", limit,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK || status == MESH_BUDGET);
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.peak_bytes <= config.budget.live_bytes && after.charged_work <= config.budget.work_units &&
           after.live_bytes == allocator.bytes);
    for (size_t i = 0; i < count; ++i)
        mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return status;
}

static size_t public_live_boundaries, public_live_call_refusals, public_work_boundaries, public_work_call_refusals;

static void check_public_budget_boundary(const PublicFaultCase *test, PublicBudgetKind kind)
{
    size_t low = 0, high = kind == PUBLIC_LIVE ? mesh_config_default().budget.live_bytes : SIZE_MAX;
    while (high - low > 1) {
        const size_t mid = low + (high - low) / 2;
        if (public_budget_trial(test, kind, mid, NULL) == MESH_OK)
            high = mid;
        else
            low = mid;
    }
    bool reached_call = false;
    assert(high > 1 && public_budget_trial(test, kind, high, NULL) == MESH_OK);
    assert(public_budget_trial(test, kind, high - 1, &reached_call) == MESH_BUDGET);
    if (kind == PUBLIC_LIVE) {
        ++public_live_boundaries;
        if (reached_call)
            ++public_live_call_refusals;
    } else {
        ++public_work_boundaries;
        if (reached_call)
            ++public_work_call_refusals;
    }
    if (!reached_call)
        printf("%s %s cap is set by fixture preparation (%zu).\n", test->implementation,
               kind == PUBLIC_LIVE ? "live-byte" : "work", high);
}

static void check_pinned_operation_budgets(const FaultInput *input, const MeshNumericVectorInput *rhs,
                                          const FaultOperation *op, const MeshRequest *request)
{
    const FaultInput vector = {"vector.number@1", rhs, sizeof *rhs};
    const FaultInput *second = op->operands == SECOND_VECTOR ? &vector :
                               op->operands == SECOND_MATRIX ? input : NULL;
    const PublicFaultCase test = {
        op->implementation, op->result_format, {input, second, NULL}, *request,
        op->result_domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT,
        PUBLIC_DIRECT,
    };
    check_public_budget_boundary(&test, PUBLIC_LIVE);
    check_public_budget_boundary(&test, PUBLIC_WORK);
}

static size_t sweep_public_faults(const FaultInput *input, size_t import_count,
                                  const PublicFaultCase *cases, size_t call_count)
{
    size_t checked = 0;
    for (size_t i = 0; i < import_count; ++i)
        checked += sweep_import(&input[i]);
    for (size_t i = 0; i < call_count; ++i) {
        size_t work;
        const size_t count = run_public_fault(&cases[i], 0, 0, MESH_OK, &work);
        assert(count > 0 && work > 1);
        for (size_t fault = 1; fault <= count; ++fault)
            run_public_fault(&cases[i], fault, 0, MESH_NOMEM, NULL);
        run_public_fault(&cases[i], 0, work, MESH_OK, NULL);
        run_public_fault(&cases[i], 0, work - 1, MESH_BUDGET, NULL);
        check_public_budget_boundary(&cases[i], PUBLIC_LIVE);
        checked += count;
    }
    return checked;
}

static size_t check_legacy_allocations(void)
{
    const MeshIntegerAffine left = {-3, 7}, right = {5, -2};
    const MeshModularAffineInput left_mod = {8, &left, 1}, right_mod = {8, &right, 1};
    const MeshGroupedBernoulli groups[] = {{2, -3, 0.25}, {2, 2, 0.75}};
    const MeshGroupedBernoulliInput moments = {0.125, groups, 2};
    const MeshLinearAxisGroup axes[] = {{2, {1, -2}, {6, 2}, -1}, {1, {-3, 1}, {-3, 5}, 2}};
    const MeshLinearModel rayleigh = {axes, 2};
    const MeshNonlinearMap xor1 = {{1, 2}}, xor2 = {{3, 4}};
    const MeshProbabilityGroup trials[] = {{2, 0.25}, {2, 0.75}};
    const MeshProbabilityModel parity = {trials, 2};
    const MeshDynamicsInput dynamics = {65, {1, 2, 3, 4, 5, 6, 7, 0}, 1};
    const MeshCalculusGroup factors[] = {{2, 2, 4}, {3, 3, -3}};
    const MeshCalculusModel sensitivity = {factors, 2};
    const FaultInput input[] = {
        {"legacy.integer_affine@1", &left, sizeof left}, {"legacy.integer_affine@1", &right, sizeof right},
        {"map.modular_affine@1", &left_mod, sizeof left_mod}, {"map.modular_affine@1", &right_mod, sizeof right_mod},
        {"legacy.fp_groups@1", &moments, sizeof moments}, {"legacy.linear_groups@1", &rayleigh, sizeof rayleigh},
        {"legacy.nonlinear_map@1", &xor1, sizeof xor1}, {"legacy.nonlinear_map@1", &xor2, sizeof xor2},
        {"legacy.parity_groups@1", &parity, sizeof parity}, {"legacy.dynamics@1", &dynamics, sizeof dynamics},
        {"legacy.calculus_groups@1", &sensitivity, sizeof sensitivity},
    };
    const MeshAttr bits = {"bits", MESH_ATTR_U64, {.u64 = 8}}, horizon = {"horizon", MESH_ATTR_U64, {.u64 = 8}};
    const PublicFaultCase cases[] = {
        {"S01.affine.compose.v1", "legacy.integer_affine@1", {&input[0], &input[1], NULL},
         {"map.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S01.affine.compare.v1", "tuple@1", {&input[0], &input[1], NULL},
         {"map.compare", &bits, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S01.modular.compose.v1", "map.modular_affine@1", {&input[2], &input[3], NULL},
         {"map.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S01.modular.compare.v1", "tuple@1", {&input[2], &input[3], NULL},
         {"map.compare", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S02.moments.v1", "tuple@1", {&input[4], NULL, NULL}, {"distribution.moments12", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S03.rayleigh.v1", "scalar.interval@1", {&input[5], NULL, NULL}, {"linear.rayleigh", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S04.xor.compose.v1", "legacy.nonlinear_map@1", {&input[6], &input[7], NULL},
         {"map.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S04.xor.compare.v1", "tuple@1", {&input[6], &input[7], NULL},
         {"map.compare", &bits, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S05.parity.v1", "scalar.interval@1", {&input[8], NULL, NULL}, {"distribution.parity_odd", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S06.summarize.v1", "legacy.dynamics_summary@1", {&input[9], NULL, NULL}, {"dynamics.summarize", NULL, 0},
         MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S06.event_count.v1", "count.dyadic_sparse@1", {&input[9], NULL, NULL}, {"dynamics.event_count", &horizon, 1},
         MESH_PRECISION_EXACT, PUBLIC_SUMMARY},
        {"S07.sensitivity.v1", "scalar.interval@1", {&input[10], NULL, NULL}, {"calculus.log_derivative_at_zero", NULL, 0},
         MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_piecewise_allocations(void)
{
    const uint32_t one = 1, three = 3, wide[] = {1, 0, 1};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput rational = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumberInput q_breaks[] = {zero, unit};
    const MeshPolynomialTermInput q_terms[] = {{1, rational}};
    const MeshUnivariateInput q_cell = {MESH_DOMAIN_Q, 1, q_terms};
    const MeshPiecewisePolynomialInput q_field = {MESH_DOMAIN_Q, 1, q_breaks, &q_cell};
    const MeshNumberInput interval_breaks[] = {{.interval = {-1, -1}}, {.interval = {0, 0}}, {.interval = {1, 1}}};
    const MeshPolynomialTermInput i_terms[] = {{1, {.interval = {2, 2}}}, {2, {.interval = {0.25, 0.5}}}};
    const MeshUnivariateInput i_cells[] = {{MESH_DOMAIN_INTERVAL, 2, i_terms}, {MESH_DOMAIN_INTERVAL, 1, i_terms}};
    const MeshPiecewisePolynomialInput i_field = {MESH_DOMAIN_INTERVAL, 2, interval_breaks, i_cells};
    const FaultInput input[] = {
        {"field.piecewise_polynomial@1", &q_field, sizeof q_field},
        {"scalar.rational@1", &zero, sizeof zero}, {"scalar.rational@1", &unit, sizeof unit},
        {"field.piecewise_polynomial@1", &i_field, sizeof i_field},
        {"scalar.interval@1", &interval_breaks[0].interval, sizeof(MeshInterval)},
        {"scalar.interval@1", &interval_breaks[2].interval, sizeof(MeshInterval)},
    };
    const PublicFaultCase cases[] = {
        {"S42.piecewise.evaluate.q.v1", "scalar.rational@1", {&input[0], &input[2], NULL},
         {"function.evaluate", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S42.piecewise.integral.q.v1", "scalar.rational@1", {&input[0], &input[1], &input[2]},
         {"calculus.definite_integral", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S42.piecewise.partial.v1", "field.piecewise_polynomial@1", {&input[0], NULL, NULL},
         {"calculus.partial", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S42.piecewise.evaluate.interval.v1", "scalar.interval@1", {&input[3], &input[4], NULL},
         {"function.evaluate", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S42.piecewise.integral.interval.v1", "scalar.interval@1", {&input[3], &input[4], &input[5]},
         {"calculus.definite_integral", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S42.piecewise.partial.v1", "field.piecewise_polynomial@1", {&input[3], NULL, NULL},
         {"calculus.partial", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_bounds_allocations(void)
{
    const uint32_t wide[] = {1, 0, 1}, doubled[] = {2, 0, 2}, three = 3, two = 2;
    const MeshNumberInput w = {.numerator = {1, 3, wide}}, tw = {.numerator = {1, 3, doubled}};
    const MeshNumberInput minus_w = {.numerator = {-1, 3, wide}}, minus_tw = {.numerator = {-1, 3, doubled}};
    const MeshNumberInput slope = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshBoxInput q_a = {MESH_DOMAIN_Q, 1, &minus_tw, &w}, q_b = {MESH_DOMAIN_Q, 1, &minus_w, &tw};
    const MeshAffineBoundsInput q_map = {MESH_DOMAIN_Q, 1, 1, &slope, &w, 1, 1};
    const MeshNumberInput p[] = {{.interval = {-1.5, -1.5}}, {.interval = {-0.5, -0.5}}, {.interval = {0.5, 0.5}},
                                 {.interval = {1.5, 1.5}}, {.interval = {-2, -2}}};
    const MeshBoxInput i_a = {MESH_DOMAIN_INTERVAL, 1, &p[0], &p[2]}, i_b = {MESH_DOMAIN_INTERVAL, 1, &p[1], &p[3]};
    const MeshAffineBoundsInput i_map = {MESH_DOMAIN_INTERVAL, 1, 1, &p[4], &p[1], 1, 1};
    const FaultInput input[] = {
        {"bounds.box@1", &q_a, sizeof q_a}, {"bounds.box@1", &q_b, sizeof q_b},
        {"bounds.affine_map@1", &q_map, sizeof q_map},
        {"bounds.box@1", &i_a, sizeof i_a}, {"bounds.box@1", &i_b, sizeof i_b},
        {"bounds.affine_map@1", &i_map, sizeof i_map},
    };
    const MeshAttr endpoint[] = {{"axis", MESH_ATTR_U64, {.u64 = 0}}, {"upper", MESH_ATTR_BOOL, {.boolean = true}}};
    const PublicFaultCase cases[] = {
        {"S43.box.intersect.v1", "bounds.box@1", {&input[0], &input[1], NULL},
         {"bounds.intersect", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.dot.v1", "bounds.box@1", {&input[0], &input[1], NULL},
         {"bounds.dot", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.affine.v1", "bounds.box@1", {&input[2], &input[0], NULL},
         {"bounds.affine", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.endpoint.v1", "scalar.rational@1", {&input[0], NULL, NULL},
         {"bounds.endpoint", endpoint, 2}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.empty.v1", "scalar.bool@1", {&input[0], NULL, NULL},
         {"bounds.is_empty", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S43.box.intersect.v1", "bounds.box@1", {&input[3], &input[4], NULL},
         {"bounds.intersect", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.dot.v1", "bounds.box@1", {&input[3], &input[4], NULL},
         {"bounds.dot", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.affine.v1", "bounds.box@1", {&input[5], &input[3], NULL},
         {"bounds.affine", NULL, 0}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.endpoint.v1", "scalar.interval@1", {&input[3], NULL, NULL},
         {"bounds.endpoint", endpoint, 2}, MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        {"S43.box.empty.v1", "scalar.bool@1", {&input[3], NULL, NULL},
         {"bounds.is_empty", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_relation_allocations(void)
{
    const uint64_t label = 17;
    const uint32_t one = 1, three = 3, five = 5, wide[] = {1, 0, 1};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, five_units = {.numerator = {1, 1, &five}};
    const MeshNumberInput fraction = {.numerator = {1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumberInput cost = {.numerator = {-1, 3, wide}, .denominator = {1, 1, &three}};
    const MeshNumberInput infinity = {.positive_infinity = true};
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const MeshNumberInput *left[] = {&unit, &five_units, &fraction, &cost};
    const MeshNumberInput *right[] = {&unit, &unit, &unit, &infinity};
    const char *formats[] = {"scalar.bool@1", "scalar.natural@1", "scalar.rational@1", "scalar.minplus@1"};
    const MeshAttr exponent = {"power", MESH_ATTR_U64, {.u64 = 2}};
    const MeshAttr position[] = {{"row", MESH_ATTR_U64, {.u64 = 0}}, {"col", MESH_ATTR_U64, {.u64 = 0}}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MeshRelationInput a = {domains[i], 1, 1, &label, &label, left[i]};
        const MeshRelationInput b = {domains[i], 1, 1, &label, &label, right[i]};
        const FaultInput input[] = {{"relation.chain@1", &a, sizeof a}, {"relation.chain@1", &b, sizeof b}};
        const PublicFaultCase cases[] = {
            {"S14.relation.compose.v1", "relation.chain@1", {&input[0], &input[1], NULL},
             {"relation.compose", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S14.relation.power.v1", "relation.chain@1", {&input[0], NULL, NULL},
             {"relation.power", &exponent, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S14.relation.endpoint.v1", formats[i], {&input[0], NULL, NULL},
             {"relation.endpoint", position, 2}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S14.relation.endpoint.v1", "relation.chain@1", {&input[0], NULL, NULL},
             {"relation.endpoint", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_ALIAS},
        };
        checked += sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t check_tropical_allocations(void)
{
    const uint64_t axes[] = {7, 33}, shape[] = {2, 2}, point[] = {0, 1};
    const int64_t integers[] = {2, 3, 1, -1, 0, 2, 0, -2};
    const bool flags[] = {false, false, false, false, true, false, false, false};
    const uint32_t one = 1, two = 2, three = 3, magnitude[] = {3, 0, 1};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput wide = {.numerator = {-1, 3, magnitude}, .denominator = {1, 1, &three}};
    const MeshNumberInput infinity = {.positive_infinity = true};
    const MeshNumberInput rationals[] = {wide, half, unit, wide, infinity, zero, half, wide};
    const MeshTropicalI64Input i_model = {{axes, shape, 2, 2, integers, 8}, flags, 8};
    const MeshCpInput q_model = {MESH_DOMAIN_MINPLUS, axes, shape, 2, 2, rationals, 8};
    const FaultInput inputs[] = {{"function.cp_tropical@1", &i_model, sizeof i_model},
                                  {"function.cp_tropical@1", &q_model, sizeof q_model}};
    const MeshAttr indices = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point, 2}}};
    const MeshAttr minimum = {"mode", MESH_ATTR_STRING, {.string = "min"}},
                   witness = {"mode", MESH_ATTR_STRING, {.string = "min_with_witness"}};
    const MeshAttr select[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {axes + 1, 1}}},
                               {"indices", MESH_ATTR_U64_LIST, {.u64_list = {point + 1, 1}}}};
    const MeshAttr identity[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {NULL, 0}}},
                                  {"indices", MESH_ATTR_U64_LIST, {.u64_list = {NULL, 0}}}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
        const PublicFaultCase cases[] = {
            {"S34.tropical.evaluate.v1", "scalar.minplus@1", {&inputs[i], NULL, NULL},
             {"function.evaluate", &indices, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.extrema.v1", "scalar.minplus@1", {&inputs[i], NULL, NULL},
             {"function.extrema", &minimum, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.extrema.v1", "tuple@1", {&inputs[i], NULL, NULL},
             {"function.extrema", &witness, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.condition.v1", "function.cp_tropical@1", {&inputs[i], NULL, NULL},
             {"function.condition", select, 2}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
            {"S34.tropical.condition.v1", "function.cp_tropical@1", {&inputs[i], NULL, NULL},
             {"function.condition", identity, 2}, MESH_PRECISION_EXACT, PUBLIC_ALIAS},
        };
        checked += sweep_public_faults(&inputs[i], 1, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

typedef struct {
    FaultInput input;
    const char *target;
    const MeshAttr *attrs;
    size_t attr_count, bytes;
} ExportFaultCase;

static size_t run_export_fault(const ExportFaultCase *test, size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    MeshValue *source = NULL, *marker = NULL;
    MeshBlob original = {0};
    const int64_t value = -109;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, test->input.format, test->input.data, test->input.size, &source) == MESH_OK);
    assert(mesh_value_import(ctx, "scalar.i64@1", &value, sizeof value, &marker) == MESH_OK);
    assert(mesh_value_export(ctx, marker, "array/row-major-i64", NULL, 0, &original) == MESH_OK);
    mesh_value_release(marker);
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t start = allocator.calls;
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshBlob result = original;
    const MeshApiStatus status = mesh_value_export(ctx, source, test->target, test->attrs, test->attr_count, &result);
    const size_t allocations = allocator.calls - start;
    if (fail_on) {
        if (status != MESH_NOMEM)
            fprintf(stderr, "%s %s fault %zu returned %s\n", test->input.format, test->target, fail_on,
                    mesh_status_string(status));
        assert(status == MESH_NOMEM && allocations >= fail_on);
        assert(result.data == original.data && result.size == original.size && result._owned == original._owned);
    } else {
        if (status != MESH_OK)
            fprintf(stderr, "%s %s export returned %s\n", test->input.format, test->target, mesh_status_string(status));
        assert(status == MESH_OK && result.data != original.data && result.size == test->bytes);
        mesh_blob_release(ctx, &result);
        MeshContext *foreign = NULL;
        assert(mesh_context_create(NULL, &foreign) == MESH_OK);
        result = original;
        assert(mesh_value_export(foreign, source, test->target, test->attrs, test->attr_count, &result) == MESH_INVALID);
        assert(result.data == original.data && result.size == original.size && result._owned == original._owned);
        assert(mesh_context_destroy(foreign) == MESH_OK);
    }
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes);
    assert(after.emitted_bytes == before.emitted_bytes + (fail_on ? 0 : test->bytes));
    assert(after.charged_work > before.charged_work);
    mesh_blob_release(ctx, &original);
    mesh_value_release(source);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static size_t check_bounded_output_allocations(void)
{
    const uint32_t one = 1, two = 2, magnitude[] = {9, 1, 1}, denominator[] = {13, 0, 1};
    const MeshNumberInput half = {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput wide = {.numerator = {-1, 3, magnitude}, .denominator = {1, 3, denominator}};
    const MeshNumberInput rationals[] = {wide, half};
    const MeshNumberInput integers[] = {{.numerator = {-1, 1, &one}}, {.numerator = {1, 1, &two}}};
    const MeshNumericVectorInput q_vector = {MESH_DOMAIN_Q, 2, NULL, rationals};
    const MeshNumericVectorInput z_vector = {MESH_DOMAIN_Z, 2, NULL, integers};
    const uint64_t ids[] = {31, 2}, dims[] = {2, 3}, ranks[] = {1, 2, 1};
    const int64_t factors[] = {2, -1, 3, 4, -2, 1, 2, 0, -3, 5};
    const int64_t cores[] = {1, 0, 0, 1, 6, 5, 1, -3, -10, 12};
    const MeshCpI64Input cp = {ids, dims, 2, 2, factors, 10};
    const MeshTtI64Input tt = {ids, dims, ranks, 2, cores, 10};
    const MeshCpInput q_cp = {MESH_DOMAIN_Q, ids, dims, 1, 1, rationals, 2};
    const int64_t scalar = -16;
    const MeshAttr rounding = {"rounding", MESH_ATTR_STRING, {.string = "nearest-even"}};
    const MeshAttr block_i64[] = {{"offset", MESH_ATTR_U64, {.u64 = 2}}, {"length", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshAttr block_f64[] = {{"offset", MESH_ATTR_U64, {.u64 = 0}}, {"length", MESH_ATTR_U64, {.u64 = 2}}, rounding};
    const ExportFaultCase exports[] = {
        {{"scalar.i64@1", &scalar, sizeof scalar}, "array/row-major-i64", NULL, 0, sizeof(int64_t)},
        {{"scalar.rational@1", &wide, sizeof wide}, "array/row-major-f64", &rounding, 1, sizeof(double)},
        {{"vector.number@1", &z_vector, sizeof z_vector}, "array/row-major-i64", NULL, 0, 2 * sizeof(int64_t)},
        {{"vector.number@1", &q_vector, sizeof q_vector}, "array/row-major-f64", &rounding, 1, 2 * sizeof(double)},
        {{"function.cp@1", &cp, sizeof cp}, "array/row-major-i64", block_i64, 2, 3 * sizeof(int64_t)},
        {{"function.cp@1", &q_cp, sizeof q_cp}, "array/row-major-f64", block_f64, 3, 2 * sizeof(double)},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof exports / sizeof *exports; ++i) {
        const size_t count = run_export_fault(&exports[i], 0);
        assert(count > 0);
        for (size_t fault = 1; fault <= count; ++fault)
            run_export_fault(&exports[i], fault);
        checked += count;
    }
    const uint64_t starts[] = {0, 1}, sizes[] = {2, 2}, points[] = {1, 2, 0, 1, 0, 1};
    const MeshAttr tile[] = {{"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts, 2}}},
                             {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {sizes, 2}}}};
    const MeshAttr projected_tile[] = {{"axes", MESH_ATTR_U64_LIST, {.u64_list = {ids, 1}}},
                                       {"starts", MESH_ATTR_U64_LIST, {.u64_list = {starts + 1, 1}}},
                                       {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {sizes, 1}}}};
    const MeshAttr sampling[] = {{"points", MESH_ATTR_U64_LIST, {.u64_list = {points, 6}}},
                                 {"count", MESH_ATTR_U64, {.u64 = 3}}};
    const MeshRequest requests[] = {{"field.materialize_tile", tile, 2},
                                    {"field.materialize_projected_tile", projected_tile, 3},
                                    {"field.sample_points", sampling, 2}};
    const FaultInput fields[] = {{"function.cp@1", &cp, sizeof cp}, {"function.tt@1", &tt, sizeof tt}};
    const char *pins[][3] = {{"S49.field.cp.tile.v1", "S49.field.cp.projected_tile.v1", "S49.field.cp.sample_points.v1"},
                             {"S49.field.tt.tile.v1", "S49.field.tt.projected_tile.v1", "S49.field.tt.sample.v1"}};
    for (size_t i = 0; i < sizeof fields / sizeof *fields; ++i)
        for (size_t j = 0; j < sizeof requests / sizeof *requests; ++j) {
            const FaultOperation op = {pins[i][j], requests[j].operation_id, "vector.number@1",
                                       NO_SECOND_OPERAND, MESH_DOMAIN_Z};
            checked += sweep_pinned_request(&fields[i], NULL, &op, &requests[j], true, true);
        }
    return checked;
}

static size_t check_tensor_bridge_allocations(void)
{
    const uint64_t ids[] = {7, 33, 12}, dual[] = {101, 4, 5};
    const uint64_t dims[] = {2, 2, 2}, rows[] = {1, 1, 1};
    const uint32_t one = 1, two = 2, three = 3, magnitude[] = {5, 0, 1};
    const MeshNumberInput half = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}};
    const MeshNumberInput wide = {.numerator = {1, 3, magnitude}, .denominator = {1, 1, &three}};
    const MeshNumberInput entries[] = {wide, half, half, wide, wide, half, half, wide, wide, half, half, wide};
    const MeshCpInput cp[] = {{MESH_DOMAIN_Q, ids, dims, 3, 2, entries, 12},
                              {MESH_DOMAIN_Q, ids, dims, 1, 2, entries, 4}};
    const MeshKroneckerInput kron[] = {{MESH_DOMAIN_Q, dual, ids, rows, dims, 3, 2, entries, 12},
                                       {MESH_DOMAIN_Q, dual, ids, rows, dims, 1, 2, entries, 4}};
    const FaultOperation b05 = {"B05.cp_to_tt.v1", "convert.tt", "function.tt@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q};
    const FaultOperation b06 = {"B06.kronecker_to_mpo.v1", "convert.mpo", "linear.mpo@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q};
    size_t checked = 0;
    for (size_t i = 0; i < 2; ++i) {
        const FaultInput cp_input = {"function.cp@1", &cp[i], sizeof cp[i]};
        const FaultInput kron_input = {"linear.kronecker_sum@1", &kron[i], sizeof kron[i]};
        checked += sweep_import(&cp_input);
        checked += sweep_import(&kron_input);
        checked += sweep_pinned_operations(&cp_input, NULL, &b05, 1, NULL, true);
        checked += sweep_pinned_operations(&kron_input, NULL, &b06, 1, NULL, true);
    }
    return checked;
}

static size_t check_discrete_bridge_allocations(void)
{
    const MeshIntegerAffine stages[] = {{-2, 3}, {3, 1}, {-1, 0}};
    const MeshModularAffineInput pipeline = {65, stages, 3};
    const MeshNonlinearMap legacy = {{5, 1, 7, 10, 3, 0, 2, 4, 8, 6, 15, 11, 12, 13, 9, 14}};
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 65}};
    const MeshAttr packed_control = {"bits", MESH_ATTR_U64, {.u64 = 129}};
    uint64_t labels[129];
    uint8_t tables[129];
    for (size_t i = 0; i < 129; ++i) {
        labels[i] = 1009 - 3 * i;
        tables[i] = (uint8_t)(i % 4);
    }
    const MeshUnaryInput unary = {129, labels, tables}, empty_unary = {0, NULL, NULL};
    const uint64_t arities[] = {3, 4, 2, 1, 5};
    const size_t offsets[] = {0, 2, 6, 7, 8, 10}, empty_offsets[] = {0, 2, 2, 2, 2, 2};
    const uint64_t members[] = {0, 2, 0, 1, 2, 3, 1, 0, 1, 4};
    const MeshProductSetInput product = {5, labels, arities, offsets, members};
    const MeshProductSetInput empty_factor = {5, labels, arities, empty_offsets, members};
    const MeshProductSetInput unit_product = {0, NULL, NULL, offsets, NULL};
    const FaultOperation ops[] = {
        {"B01.affine.modular.v1", "convert.modular_affine", "map.modular_affine@1", NO_SECOND_OPERAND, MESH_DOMAIN_MODULAR},
        {"B02.legacy.control.v1", "convert.control_xor", "bool.control_xor@1", NO_SECOND_OPERAND, MESH_DOMAIN_GF2},
        {"B03.unary.affine.v1", "convert.affine", "bool.affine@1", NO_SECOND_OPERAND, MESH_DOMAIN_GF2},
        {"B04.product.indicator.v1", "convert.indicator", "function.cp@1", NO_SECOND_OPERAND, MESH_DOMAIN_BOOL},
    };
    const struct {
        FaultInput source;
        const FaultOperation *operation;
        const MeshAttr *attr;
    } cases[] = {
        {{"legacy.integer_affine@1", &stages[0], sizeof stages[0]}, &ops[0], &width},
        {{"legacy.nonlinear_map@1", &legacy, sizeof legacy}, &ops[1], &packed_control},
        {{"bool.unary_product@1", &unary, sizeof unary}, &ops[2], NULL},
        {{"bool.unary_product@1", &empty_unary, sizeof empty_unary}, &ops[2], NULL},
        {{"set.product@1", &product, sizeof product}, &ops[3], NULL},
        {{"set.product@1", &empty_factor, sizeof empty_factor}, &ops[3], NULL},
        {{"set.product@1", &unit_product, sizeof unit_product}, &ops[3], NULL},
    };
    const FaultInput direct = {"map.modular_affine@1", &pipeline, sizeof pipeline};
    size_t checked = sweep_import(&direct);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        checked += sweep_import(&cases[i].source);
        checked += sweep_pinned_operations(&cases[i].source, NULL, cases[i].operation, 1, cases[i].attr, true);
    }
    return checked;
}

static size_t check_control_allocations(void)
{
    const uint64_t axes[] = {3, 8, 17, 21, 35}, ids[] = {55};
    const uint64_t control[] = {17, 18}, masks_a[] = {2, 5, 0, 8}, masks_b[] = {0, 16, 4, 1};
    const uint64_t row_a[] = {4}, row_b[] = {20}, rhs_a[] = {1}, rhs_b[] = {0};
    const MeshControlXorInput a = {5, 2, axes, control, masks_a}, b = {5, 2, axes, control, masks_b};
    const MeshConstraintsInput x = {1, 5, axes, ids, row_a, rhs_a}, y = {1, 5, axes, ids, row_b, rhs_b};
    const FaultInput input[] = {{"bool.control_xor@1", &a, sizeof a}, {"bool.control_xor@1", &b, sizeof b},
                                {"bool.constraints@1", &x, sizeof x}, {"bool.constraints@1", &y, sizeof y}};
    const uint64_t point[] = {1, 0, 1, 1, 0};
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 5}};
    const PublicFaultCase cases[] = {
        {"S12.control.evaluate.v1", "vector.u64@1", {&input[0]},
         {"map.evaluate", &query, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S12.control.compose.v1", "bool.control_xor@1", {&input[0], &input[1]},
         {.operation_id = "map.compose"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S12.control.compare.v1", "tuple@1", {&input[0], &input[1]},
         {.operation_id = "map.compare"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"F04.control.compare_composed.v1", "tuple@1", {&input[0], &input[1], &input[0]},
         {.operation_id = "map.compare_composed"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S12.control.count_constraints.v1", "scalar.natural@1", {&input[0], &input[2], &input[3]},
         {.operation_id = "map.count_constraints"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_product_allocations(void)
{
    const uint64_t axes[] = {3, 8, 17}, arities[] = {UINT64_MAX, 6, UINT64_MAX};
    const uint64_t values_a[] = {2, UINT64_MAX - 1, 1, 5, 0, UINT64_MAX - 3};
    const uint64_t values_b[] = {UINT64_MAX - 1, 0, 1, UINT64_MAX - 3};
    const size_t offsets_a[] = {0, 2, 4, 6}, offsets_b[] = {0, 1, 3, 4};
    const MeshProductSetInput a = {3, axes, arities, offsets_a, values_a}, b = {3, axes, arities, offsets_b, values_b};
    const FaultInput input[] = {{"set.product@1", &a, sizeof a}, {"set.product@1", &b, sizeof b}};
    const uint64_t point[] = {UINT64_MAX - 1, 1, UINT64_MAX - 3};
    const uint64_t images[] = {UINT64_MAX - 2, UINT64_MAX - 2, 3, 3, 1, UINT64_MAX - 1};
    const MeshAttr query = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
    const MeshAttr replacements = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, 6}};
    const PublicFaultCase cases[] = {
        {"S13.product.contains.v1", "scalar.bool@1", {&input[0]},
         {"set.contains", &query, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S13.product.count.v1", "scalar.natural@1", {&input[0]},
         {.operation_id = "set.count"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S13.product.intersect.v1", "set.product@1", {&input[0], &input[1]},
         {.operation_id = "set.intersect"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S13.product.map.v1", "set.product@1", {&input[0]},
         {"set.map_coordinatewise", &replacements, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_pgf_allocations(void)
{
    const MeshBernoulliGroup mixed[] = {{2, 1, 3}, {2, 1, 1}, {7, 0, 1}};
    const MeshBernoulliGroup certain = {UINT64_MAX, 1, 1};
    const MeshBernoulliPgfInput pgf[] = {{3, mixed}, {1, &certain}};
    const MeshAttr cutoff = {"k", MESH_ATTR_U64, {.u64 = 3}};
    const FaultOperation ops[] = {
        {"S38.pgf.cdf_prefix.v1", "distribution.cdf_prefix", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
        {"S38.pgf.prefix_pmf.v1", "distribution.prefix_pmf", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof pgf / sizeof *pgf; ++i) {
        const FaultInput input = {"distribution.bernoulli_pgf@1", &pgf[i], sizeof pgf[i]};
        checked += sweep_import(&input);
        checked += sweep_pinned_operations(&input, NULL, ops, sizeof ops / sizeof *ops, &cutoff, true);
    }
    return checked;
}

static size_t check_markov_allocations(void)
{
    const uint64_t initial[] = {3, 4, 0}, iden[] = {7, 7, 1};
    const uint64_t transition[] = {1, 2, 0, 1, 3, 1, 0, 0, 1}, tden[] = {3, 3, 1, 5, 5, 5, 1, 1, 1};
    const MeshMarkovRationalInput process = {3, initial, iden, transition, tden};
    const FaultInput input[] = {{"distribution.markov@1", &process, sizeof process},
                                 {"distribution.markov@1/enclosed-input", &process, sizeof process}};
    const uint64_t select[] = {2, 0}, reward[] = {UINT64_MAX, 4, 3}, denominators[] = {3, 5, 2}, negative[] = {1, 0, 0};
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 3}};
    const MeshAttr condition[] = {steps, {"indices", MESH_ATTR_U64_LIST, {.u64_list = {select, 2}}}};
    const MeshAttr expectation[] = {steps, {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {reward, 3}}},
                                      {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, 3}}},
                                      {"negative", MESH_ATTR_U64_LIST, {.u64_list = {negative, 3}}}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof input / sizeof *input; ++i) {
        const MeshPrecision precision = i ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        const PublicFaultCase cases[] = {
            {"S37.markov.evolve.v1", "vector.number@1", {&input[i], NULL, NULL},
             {"distribution.evolve", &steps, 1}, precision, PUBLIC_DIRECT},
            {"S37.markov.expectation.v1", i ? "scalar.interval@1" : "scalar.rational@1", {&input[i], NULL, NULL},
             {"distribution.expectation", expectation, 4}, precision, PUBLIC_DIRECT},
            {"S37.markov.condition.v1", "vector.number@1", {&input[i], NULL, NULL},
             {"distribution.condition", condition, 2}, precision, PUBLIC_DIRECT},
        };
        checked += sweep_public_faults(&input[i], 1, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t check_pgf_interval_and_moments_allocations(void)
{
    const MeshBernoulliGroup huge[] = {{UINT64_MAX, 2, 3}, {UINT64_MAX, 1, 1}, {5, 0, 1}};
    const MeshBernoulliPgfInput q = {3, huge};
    const MeshBernoulliIntervalGroup mixture[] = {{2, {0.25, 0.5}}, {1, {0.5, 0.75}}, {1, {1, 1}}};
    const MeshBernoulliIntervalGroup certain = {UINT64_MAX, {1, 1}};
    const MeshBernoulliIntervalPgfInput enclosed[] = {{3, mixture}, {1, &certain}};
    const FaultInput input[] = {{"distribution.bernoulli_pgf@1", &q, sizeof q},
                                 {"distribution.bernoulli_pgf@1/interval-input", &enclosed[0], sizeof enclosed[0]},
                                 {"distribution.bernoulli_pgf@1/interval-input", &enclosed[1], sizeof enclosed[1]}};
    const PublicFaultCase exact = {"S38.pgf.moments12.v1", "tuple@1", {&input[0], NULL, NULL},
                                   {"distribution.moments12", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT};
    const MeshAttr cutoff = {"k", MESH_ATTR_U64, {.u64 = 3}};
    size_t checked = sweep_public_faults(&input[0], 1, &exact, 1);
    for (size_t i = 1; i < sizeof input / sizeof *input; ++i) {
        const PublicFaultCase cases[] = {
            {"S38.pgf.prefix_pmf.v1", "vector.number@1", {&input[i], NULL, NULL}, {"distribution.prefix_pmf", &cutoff, 1},
             MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
            {"S38.pgf.cdf_prefix.v1", "scalar.interval@1", {&input[i], NULL, NULL}, {"distribution.cdf_prefix", &cutoff, 1},
             MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
            {"S38.pgf.moments12.v1", "tuple@1", {&input[i], NULL, NULL}, {"distribution.moments12", NULL, 0},
             MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        };
        checked += sweep_public_faults(&input[i], 1, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t check_stats_allocations(void)
{
    const int64_t rows[] = {3, -2, 1, 4, -5, 1, 0, -3};
    const uint64_t weights[] = {1, 3, 2, 1}, repeats[] = {2, 1, 3, 2}, large_repeats = UINT64_MAX;
    const MeshStatsInput z_a = {2, 2, rows, weights, repeats}, z_b = {2, 2, rows + 4, weights + 2, repeats + 2};
    const uint32_t one = 1, three = 3, wide[] = {1, 0, 1};
    const MeshNumberInput positive = {.numerator = {1, 3, wide}}, negative = {.numerator = {-1, 3, wide}};
    const MeshNumberInput third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumericStatsInput q_a = {MESH_DOMAIN_Q, 1, 1, &positive, &third, &large_repeats};
    const MeshNumericStatsInput q_b = {MESH_DOMAIN_Q, 1, 1, &negative, &third, &large_repeats};
    const MeshNumberInput ir[] = {{.interval = {-1.5, -1}}, {.interval = {2, 2.25}}, {.interval = {3, 3.5}},
                                  {.interval = {-3, -2.5}}, {.interval = {0.5, 0.75}}, {.interval = {1, 1.25}},
                                  {.interval = {-1, -0.75}}, {.interval = {3, 3}}};
    const MeshNumberInput iw[] = {{.interval = {1, 1.125}}, {.interval = {3, 3.25}}, {.interval = {2, 2.125}},
                                  {.interval = {1, 1}}};
    const MeshNumericStatsInput i_a = {MESH_DOMAIN_INTERVAL, 2, 2, ir, iw, repeats};
    const MeshNumericStatsInput i_b = {MESH_DOMAIN_INTERVAL, 2, 2, ir + 4, iw + 2, repeats + 2};
    const char *plain = "stats.weighted_summary@1", *numeric = "stats.weighted_summary@1/numeric-input";
    const FaultInput input[][2] = {
        {{plain, &z_a, sizeof z_a}, {plain, &z_b, sizeof z_b}},
        {{numeric, &q_a, sizeof q_a}, {numeric, &q_b, sizeof q_b}},
        {{numeric, &i_a, sizeof i_a}, {numeric, &i_b, sizeof i_b}},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof input / sizeof *input; ++i) {
        const MeshPrecision precision = i == 2 ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        const PublicFaultCase cases[] = {
            {"S39.stats.summarize.v1", plain, {&input[i][0], NULL, NULL},
             {"stats.summarize", NULL, 0}, precision, PUBLIC_ALIAS},
            {"S39.stats.merge.v1", plain, {&input[i][0], &input[i][1], NULL},
             {"stats.merge", NULL, 0}, precision, PUBLIC_DIRECT},
            {"S39.stats.moments12.v1", "tuple@1", {&input[i][0], NULL, NULL},
             {"distribution.moments12", NULL, 0}, precision, PUBLIC_DIRECT},
        };
        checked += sweep_public_faults(input[i], 2, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t sweep_matrix_operations(const FaultInput *inputs, const MeshNumericVectorInput *rhs, bool foreign)
{
    const MeshDomain domain = rhs->domain;
    const char *scalar = domain == MESH_DOMAIN_INTERVAL ? "scalar.interval@1" :
                         domain == MESH_DOMAIN_Z ? "scalar.bigint@1" : "scalar.rational@1";
    const FaultOperation rank_ops[] = {
        {"S20.low_rank.apply.v1", "linear.apply", "vector.number@1", SECOND_VECTOR, domain},
        {"S20.low_rank.transpose.v1", "linear.transpose", "linear.low_rank@1", NO_SECOND_OPERAND, domain},
        {"S20.low_rank.add.v1", "linear.add", "linear.low_rank@1", SECOND_MATRIX, domain},
        {"S20.low_rank.compose.v1", "linear.compose", "linear.low_rank@1", SECOND_MATRIX, domain},
        {"S20.low_rank.trace.v1", "linear.trace", scalar, NO_SECOND_OPERAND, domain},
    };
    const FaultOperation csr_ops[] = {
        {"S21.csr.apply.v1", "linear.apply", "vector.number@1", SECOND_VECTOR, domain},
        {"S21.csr.transpose.v1", "linear.transpose", "linear.csr@1", NO_SECOND_OPERAND, domain},
        {"S21.csr.add.v1", "linear.add", "linear.csr@1", SECOND_MATRIX, domain},
        {"S21.csr.compose.v1", "linear.compose", "linear.csr@1", SECOND_MATRIX, domain},
    };
    const FaultOperation band_ops[] = {
        {"S22.banded.apply.v1", "linear.apply", "vector.number@1", SECOND_VECTOR, domain},
        {"S22.banded.transpose.v1", "linear.transpose", "linear.banded@1", NO_SECOND_OPERAND, domain},
        {"S22.banded.compose.v1", "linear.compose", "linear.banded@1", SECOND_MATRIX, domain},
        {"S22.banded.solve.v1", "linear.solve_tridiagonal", "vector.number@1", SECOND_VECTOR, domain},
    };
    size_t checked = sweep_pinned_operations(&inputs[1], rhs, csr_ops, sizeof csr_ops / sizeof *csr_ops,
                                              NULL, foreign);
    if (domain != MESH_DOMAIN_GF2) {
        const size_t band_count = sizeof band_ops / sizeof *band_ops - (domain == MESH_DOMAIN_Z ? 1 : 0);
        checked += sweep_pinned_operations(&inputs[0], rhs, rank_ops, sizeof rank_ops / sizeof *rank_ops,
                                           NULL, foreign);
        checked += sweep_pinned_operations(&inputs[2], rhs, band_ops, band_count, NULL, foreign);
    }
    return checked;
}

enum { CHAIN_LOW_RANK, CHAIN_CSR, CHAIN_BANDED, CHAIN_POINT, CHAIN_INPUTS };

static const int matrix_chain_data[CHAIN_INPUTS][4] = {
    {2, -1, 3, 1}, {1, 2, -2, 1}, {2, 1, -1, 3}, {3, -2, 0, 0},
};
static const size_t matrix_chain_uncertain[] = {0, 2, 1, 1};

static MeshValue *matrix_chain_input(MeshContext *ctx, MeshDomain domain, size_t item)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput interval_unit = {.interval = {1, 1}};
    uint32_t magnitude[4];
    MeshNumberInput entries[4] = {0};
    for (size_t i = 0; i < 4; ++i) {
        const int value = matrix_chain_data[item][i];
        if (domain == MESH_DOMAIN_INTERVAL) {
            const double lower = (double)value / 2;
            entries[i].interval = (MeshInterval){lower, lower + (i == matrix_chain_uncertain[item] ? 0.5 : 0)};
        } else if (domain == MESH_DOMAIN_GF2) {
            if ((unsigned)value & 1u)
                entries[i] = unit;
        } else if (value) {
            magnitude[i] = (uint32_t)(value < 0 ? -value : value);
            entries[i].numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, magnitude + i};
            if (domain == MESH_DOMAIN_Q)
                entries[i].denominator = (MeshIntegerInput){1, 1, &two};
        }
    }

    MeshValue *value = NULL;
    if (item == CHAIN_POINT) {
        const MeshNumericVectorInput point = {domain, 2, NULL, entries};
        assert(mesh_value_import(ctx, "vector.number@1", &point, sizeof point, &value) == MESH_OK);
    } else if (item == CHAIN_CSR || domain == MESH_DOMAIN_GF2) {
        size_t rows[3] = {0}, columns[4], count = 0;
        MeshNumberInput stored[4];
        for (size_t row = 0; row < 2; ++row) {
            for (size_t col = 0; col < 2; ++col) {
                const MeshNumberInput *entry = &entries[row * 2 + col];
                if (domain != MESH_DOMAIN_GF2 || entry->numerator.sign) {
                    columns[count] = col;
                    stored[count++] = *entry;
                }
            }
            rows[row + 1] = count;
        }
        const MeshCsrInput matrix = {domain, 2, 2, count, rows, columns, 3, count, stored, count};
        assert(mesh_value_import(ctx, "linear.csr@1", &matrix, sizeof matrix, &value) == MESH_OK);
    } else if (item == CHAIN_LOW_RANK) {
        const MeshNumberInput diagonal = domain == MESH_DOMAIN_INTERVAL ? interval_unit : unit;
        const MeshNumberInput identity[] = {diagonal, zero, zero, diagonal};
        const MeshLowRankInput matrix = {domain, 2, 2, 2, entries, identity, 4, 4};
        assert(mesh_value_import(ctx, "linear.low_rank@1", &matrix, sizeof matrix, &value) == MESH_OK);
    } else {
        const MeshNumberInput band[] = {zero, entries[0], entries[1], entries[2], entries[3], zero};
        const MeshBandedInput matrix = {domain, 2, 1, 1, band, 6};
        assert(mesh_value_import(ctx, "linear.banded@1", &matrix, sizeof matrix, &value) == MESH_OK);
    }
    return value;
}

static MeshGraph *matrix_chain_graph(MeshContext *ctx)
{
    MeshGraph *graph = NULL;
    MeshNodeId slots[CHAIN_INPUTS], applied, middle, transposed, branch, outputs[3];
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshRequest transpose = {.operation_id = "linear.transpose"};
    const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = 0};
    const MeshRequest entry = {"vector.entry", &index, 1};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    for (size_t i = 0; i < CHAIN_INPUTS; ++i)
        assert(mesh_graph_input(graph, i, slots + i) == MESH_OK);
    const MeshNodeId b_args[] = {slots[CHAIN_CSR], slots[CHAIN_POINT]};
    assert(mesh_graph_add(graph, &apply, b_args, 2, &applied) == MESH_OK);
    const MeshNodeId a_args[] = {slots[CHAIN_LOW_RANK], applied};
    assert(mesh_graph_add(graph, &apply, a_args, 2, &middle) == MESH_OK);
    const MeshNodeId c_args[] = {slots[CHAIN_BANDED], middle};
    assert(mesh_graph_add(graph, &apply, c_args, 2, &outputs[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &transpose, slots + CHAIN_LOW_RANK, 1, &transposed) == MESH_OK);
    const MeshNodeId branch_args[] = {transposed, applied};
    assert(mesh_graph_add(graph, &apply, branch_args, 2, &branch) == MESH_OK);
    assert(mesh_graph_add(graph, &entry, &branch, 1, &outputs[1]) == MESH_OK);
    outputs[2] = applied;
    assert(mesh_graph_set_outputs(graph, outputs, 3) == MESH_OK);
    return graph;
}

static void matrix_chain_mul(const double a[4], const double x[2], double out[2])
{
    out[0] = a[0] * x[0] + a[1] * x[1];
    out[1] = a[2] * x[0] + a[3] * x[1];
}

static void matrix_chain_expected(MeshDomain domain, MeshInterval ranges[5])
{
    const unsigned corners = domain == MESH_DOMAIN_INTERVAL ? 1u << CHAIN_INPUTS : 1u;
    const double scale = domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_GF2 ? 1 : 2;
    for (size_t i = 0; i < 5; ++i)
        ranges[i] = (MeshInterval){INFINITY, -INFINITY};
    for (unsigned mask = 0; mask < corners; ++mask) {
        double inputs[CHAIN_INPUTS][4];
        for (size_t i = 0; i < CHAIN_INPUTS; ++i)
            for (size_t j = 0; j < 4; ++j) {
                const int original = matrix_chain_data[i][j];
                const int shift = j == matrix_chain_uncertain[i] ? (int)((mask >> i) & 1u) : 0;
                inputs[i][j] = domain == MESH_DOMAIN_GF2 ? (double)((unsigned)original & 1u)
                                                         : (double)(original + shift) / scale;
            }
        double result[5], after_a[2];
        const double *a = inputs[CHAIN_LOW_RANK];
        matrix_chain_mul(inputs[CHAIN_CSR], inputs[CHAIN_POINT], result + 3);
        matrix_chain_mul(a, result + 3, after_a);
        matrix_chain_mul(inputs[CHAIN_BANDED], after_a, result);
        result[2] = a[0] * result[3] + a[2] * result[4];
        for (size_t j = 0; j < 5; ++j) {
            const double x = domain == MESH_DOMAIN_GF2 ? (double)((unsigned)(int)result[j] & 1u) : result[j];
            if (x < ranges[j].lower)
                ranges[j].lower = x;
            if (x > ranges[j].upper)
                ranges[j].upper = x;
        }
    }
}

static void check_matrix_chain_scalar(MeshContext *ctx, const MeshValue *out,
                                      MeshDomain domain, MeshInterval expected)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshInterval actual;
        assert(mesh_value_get_interval(ctx, out, &actual) == MESH_OK);
        assert(isfinite(actual.lower) && isfinite(actual.upper) &&
               actual.lower <= expected.lower && actual.upper >= expected.upper);
    } else if (domain == MESH_DOMAIN_Q) {
        int numerator = (int)(16 * expected.lower), divisor = 16;
        assert(expected.lower == expected.upper && (double)numerator / divisor == expected.lower);
        while (divisor > 1 && numerator % 2 == 0) {
            numerator /= 2;
            divisor /= 2;
        }
        char expected_text[40];
        if (divisor == 1)
            snprintf(expected_text, sizeof expected_text, "%d", numerator);
        else
            snprintf(expected_text, sizeof expected_text, "%d/%d", numerator, divisor);
        MeshBlob text = {0};
        assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &text) == MESH_OK);
        assert(!strcmp(text.data, expected_text));
        mesh_blob_release(ctx, &text);
    } else {
        int64_t actual;
        assert(mesh_value_get_i64(ctx, out, &actual) == MESH_OK && (double)actual == expected.lower);
    }
}

static void check_matrix_chain_results(MeshContext *ctx, MeshValue *const outputs[3], MeshDomain domain,
                                        const MeshPolicy *policy)
{
    MeshInterval expected[5];
    matrix_chain_expected(domain, expected);
    check_matrix_chain_scalar(ctx, outputs[1], domain, expected[2]);
    for (size_t i = 0; i < 2; ++i) {
        const MeshValue *source = outputs[i ? 2 : 0];
        const MeshValue *args[] = {source};
        for (size_t j = 0; j < 2; ++j) {
            const MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = j};
            const MeshRequest entry = {"vector.entry", &index, 1};
            MeshValue *value = NULL;
            assert(mesh_call(ctx, &entry, args, 1, policy, &value) == MESH_OK);
            check_matrix_chain_scalar(ctx, value, domain, expected[(i ? 3 : 0) + j]);
            mesh_value_release(value);
        }
    }
}

typedef struct { size_t planning, running; } MatrixChainAllocations;

static MatrixChainAllocations matrix_chain_trial(MeshDomain domain, size_t compile_fault, size_t run_fault)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    config.budget.work_units = SIZE_MAX;
    MeshPolicy policy = mesh_policy_default();
    if (domain == MESH_DOMAIN_INTERVAL) {
        config.budget.max_coefficient_bits = 64;
        policy.precision = MESH_PRECISION_ENCLOSED;
    }
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *inputs[CHAIN_INPUTS];
    const MeshValue *args[CHAIN_INPUTS];
    for (size_t i = 0; i < CHAIN_INPUTS; ++i) {
        inputs[i] = matrix_chain_input(ctx, domain, i);
        args[i] = inputs[i];
    }
    MeshGraph *graph = matrix_chain_graph(ctx);
    MeshPlan *plan = NULL;
    MeshAccounting before = mesh_context_usage(ctx);
    size_t start = allocator.calls;
    allocator.fail_on = compile_fault ? start + compile_fault : 0;
    MeshApiStatus status = mesh_plan_compile(ctx, graph, args, CHAIN_INPUTS, &policy, &plan);
    const size_t planning = allocator.calls - start;
    if (compile_fault) {
        assert(status == MESH_NOMEM && plan == NULL && planning >= compile_fault);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        allocator.fail_on = 0;
        status = mesh_plan_compile(ctx, graph, args, CHAIN_INPUTS, &policy, &plan);
    }
    if (status != MESH_OK)
        fprintf(stderr, "matrix chain (%d) compile: %s (%s)\n", (int)domain,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_plan_output_count(plan) == 3);
    if (!compile_fault && !run_fault) {
        MeshBlob description = {0};
        assert(mesh_plan_explain(ctx, plan, &description) == MESH_OK);
        assert(strstr(description.data, "S21.csr.apply.v1") && strstr(description.data, "mesh.vector.entry.v1"));
        if (domain != MESH_DOMAIN_GF2) {
            assert(strstr(description.data, "S20.low_rank.transpose.v1") &&
                   strstr(description.data, "S20.low_rank.apply.v1") &&
                   strstr(description.data, "S22.banded.apply.v1"));
        }
        mesh_blob_release(ctx, &description);
    }

    MeshValue *outputs[] = {inputs[0], inputs[1], inputs[2]};
    before = mesh_context_usage(ctx);
    start = allocator.calls;
    allocator.fail_on = run_fault ? start + run_fault : 0;
    status = mesh_plan_run(ctx, plan, args, CHAIN_INPUTS, outputs, 3);
    const size_t running = allocator.calls - start;
    if (run_fault) {
        assert(status == MESH_NOMEM && running >= run_fault);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.live_bytes == allocator.bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        for (size_t i = 0; i < 3; ++i)
            assert(outputs[i] == inputs[i]);
        allocator.fail_on = 0;
        status = mesh_plan_run(ctx, plan, args, CHAIN_INPUTS, outputs, 3);
    }
    if (status != MESH_OK)
        fprintf(stderr, "matrix chain (%d) run: %s (%s)\n", (int)domain,
                mesh_status_string(status), mesh_context_diagnostic(ctx).message);
    assert(status == MESH_OK);
    check_matrix_chain_results(ctx, outputs, domain, &policy);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(outputs[i]);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    mesh_plan_release(plan);
    for (size_t i = 0; i < CHAIN_INPUTS; ++i)
        mesh_value_release(inputs[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return (MatrixChainAllocations){planning, running};
}

static size_t check_matrix_chain_allocations(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL, MESH_DOMAIN_GF2};
    size_t planning = 0, running = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MatrixChainAllocations base = matrix_chain_trial(domains[i], 0, 0);
        assert(base.planning && base.running);
        for (size_t fault = 1; fault <= base.planning; ++fault)
            matrix_chain_trial(domains[i], fault, 0);
        for (size_t fault = 1; fault <= base.running; ++fault)
            matrix_chain_trial(domains[i], 0, fault);
        planning += base.planning;
        running += base.running;
    }
    printf("Matrix chain allocation faults passed (%zu compile, %zu run).\n", planning, running);
    return planning + running;
}

static size_t sweep_matrix_domain(MeshDomain domain, const MeshNumberInput *data,
                                  MeshNumberInput unit, MeshNumberInput zero)
{
    const size_t offsets[] = {0, 2, 4}, indices[] = {0, 1, 0, 1};
    const MeshNumberInput transposed[] = {data[0], data[2], data[1], data[3]},
                          eye[] = {unit, zero, zero, unit},
                          band[] = {zero, data[0], data[1], data[2], data[3], zero},
                          rhs_entries[] = {unit, data[1]};
    const MeshLowRankInput low_rank = {domain, 2, 2, 2, data, eye, 4, 4};
    const MeshCsrInput csr = {domain, 2, 2, 4, offsets, indices, 3, 4, data, 4};
    const MeshCscInput csc = {domain, 2, 2, 4, offsets, indices, 3, 4, transposed, 4};
    const MeshBandedInput banded = {domain, 2, 1, 1, band, 6};
    const MeshNumericVectorInput rhs = {domain, 2, NULL, rhs_entries};
    const FaultInput inputs[] = {{"linear.low_rank@1", &low_rank, sizeof low_rank},
                                 {"linear.csr@1", &csr, sizeof csr},
                                 {"linear.banded@1", &banded, sizeof banded},
                                 {"linear.csc@1", &csc, sizeof csc}};
    size_t checked = sweep_import(&inputs[1]) + sweep_import(&inputs[3]);
    if (domain != MESH_DOMAIN_GF2)
        checked += sweep_import(&inputs[0]) + sweep_import(&inputs[2]);
    return checked + sweep_matrix_operations(inputs, &rhs, true);
}

static size_t check_matrix_allocations(void)
{
    const uint32_t one = 1, two = 2, three = 3, wide_magnitude[] = {3, 0, 1};
    const MeshNumberInput zero = {0}, unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}};
    const MeshNumberInput negative_half = {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
                          three_halves = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}},
                          wide = {.numerator = {1, 3, wide_magnitude}, .denominator = {1, 1, &three}};
    const size_t row_offsets[] = {0, 2, 4}, indices[] = {0, 1, 0, 1}, wide_offsets[] = {0, 1}, first = 0;
    const MeshNumberInput row_major[] = {twice, negative_half, three_halves, twice},
                          column_major[] = {twice, three_halves, negative_half, twice},
                          eye[] = {unit, zero, zero, unit}, band[] = {zero, twice, negative_half, three_halves, twice, zero},
                          rhs_entries[] = {unit, twice};
    const MeshLowRankInput low_rank = {MESH_DOMAIN_Q, 2, 2, 2, row_major, eye, 4, 4},
                           wide_rank = {MESH_DOMAIN_Q, 1, 1, 1, &wide, &unit, 1, 1};
    const MeshCsrInput csr = {MESH_DOMAIN_Q, 2, 2, 4, row_offsets, indices, 3, 4, row_major, 4},
                       wide_csr = {MESH_DOMAIN_Q, 1, 1, 1, wide_offsets, &first, 2, 1, &wide, 1};
    const MeshCscInput csc = {MESH_DOMAIN_Q, 2, 2, 4, row_offsets, indices, 3, 4, column_major, 4},
                       wide_csc = {MESH_DOMAIN_Q, 1, 1, 1, wide_offsets, &first, 2, 1, &wide, 1};
    const MeshBandedInput banded = {MESH_DOMAIN_Q, 2, 1, 1, band, 6},
                          wide_band = {MESH_DOMAIN_Q, 1, 0, 0, &wide, 1};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, 2, NULL, rhs_entries}, single_rhs = {MESH_DOMAIN_Q, 1, NULL, &unit};
    const FaultInput normal[] = {{"linear.low_rank@1", &low_rank, sizeof low_rank},
                                  {"linear.csr@1", &csr, sizeof csr},
                                  {"linear.banded@1", &banded, sizeof banded},
                                  {"linear.csc@1", &csc, sizeof csc}};
    const FaultInput large_coefficients[] = {{"linear.low_rank@1", &wide_rank, sizeof wide_rank},
                                              {"linear.csr@1", &wide_csr, sizeof wide_csr},
                                              {"linear.banded@1", &wide_band, sizeof wide_band},
                                              {"linear.csc@1", &wide_csc, sizeof wide_csc}};
    size_t imports = 0;
    for (size_t i = 0; i < sizeof normal / sizeof *normal; ++i) {
        imports += sweep_import(&normal[i]);
        imports += sweep_import(&large_coefficients[i]);
    }
    const size_t small_operations = sweep_matrix_operations(normal, &rhs, true);
    const size_t wide_operations = sweep_matrix_operations(large_coefficients, &single_rhs, false);
    const MeshNumberInput signed_entries[] = {{.numerator = {1, 3, wide_magnitude}},
                                              {.numerator = {-1, 1, &one}}, twice,
                                              {.numerator = {-1, 3, wide_magnitude}}};
    const MeshNumberInput interval_entries[] = {{.interval = {2, 2.125}}, {.interval = {-0.625, -0.5}},
                                                {.interval = {1, 1.25}}, {.interval = {2, 2.25}}};
    const MeshNumberInput interval_unit = {.interval = {1, 1}};
    const MeshNumberInput gf2_entries[] = {unit, unit, unit, unit};
    const size_t integer_paths = sweep_matrix_domain(MESH_DOMAIN_Z, signed_entries, unit, zero);
    const size_t interval_paths = sweep_matrix_domain(MESH_DOMAIN_INTERVAL, interval_entries, interval_unit, zero);
    const size_t gf2_paths = sweep_matrix_domain(MESH_DOMAIN_GF2, gf2_entries, unit, zero);
    printf("Matrix allocation faults passed (%zu Q imports, %zu compact Q routes, %zu wide Q routes, "
           "%zu Z, %zu interval, %zu GF(2)).\n",
           imports, small_operations, wide_operations, integer_paths, interval_paths, gf2_paths);
    return imports + small_operations + wide_operations + integer_paths + interval_paths + gf2_paths;
}

static const uint64_t bdd_axes[] = {5, 8};
static const MeshBddNode bdd_nodes[] = {{1, 0, 1}, {0, 2, 1}};
static const MeshBddInput bdd_input = {2, 2, 3, bdd_axes, bdd_nodes};

static size_t run_bdd_operation(const MeshRequest *request, size_t operands, size_t fail_on)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL;
    MeshValue *value = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.robdd@1", &bdd_input, sizeof bdd_input, &value) == MESH_OK);
    const MeshValue *args[] = {value, value};
    const size_t start = allocator.calls;
    const MeshAccounting before = mesh_context_usage(ctx);
    allocator.fail_on = fail_on ? start + fail_on : 0;
    MeshValue *result = value;
    const MeshApiStatus status = mesh_call_specialist(ctx, "S32", request, args, operands, NULL, &result);
    const size_t allocations = allocator.calls - start;
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == allocator.bytes && after.charged_work > before.charged_work);
    if (fail_on) {
        assert(status == MESH_NOMEM && result == value && after.live_bytes == before.live_bytes);
    } else {
        assert(status == MESH_OK && result != value);
        mesh_value_release(result);
    }
    mesh_value_release(value);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.bytes == 0);
    return allocations;
}

static size_t check_bdd_allocations(void)
{
    const uint64_t point[] = {0, 1};
    const MeshAttr eval = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 2}};
    const MeshAttr cond[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 8},
                             {.key = "value", .kind = MESH_ATTR_BOOL, .as.boolean = true}};
    const MeshRequest requests[] = {
        {"predicate.and", NULL, 0}, {"predicate.or", NULL, 0}, {"predicate.not", NULL, 0},
        {"function.condition", cond, 2}, {"function.evaluate", &eval, 1},
        {"constraints.count", NULL, 0}, {"constraints.witness", NULL, 0},
    };
    size_t checked = run_faulted_import("bool.robdd@1", &bdd_input, sizeof bdd_input, 0);
    assert(checked > 0);
    for (size_t fault = 1; fault <= checked; ++fault)
        run_faulted_import("bool.robdd@1", &bdd_input, sizeof bdd_input, fault);
    for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
        const size_t operands = i < 2 ? 2 : 1;
        const size_t count = run_bdd_operation(&requests[i], operands, 0);
        assert(count > 0);
        for (size_t fault = 1; fault <= count; ++fault)
            run_bdd_operation(&requests[i], operands, fault);
        checked += count;
    }
    return checked;
}

static void check_registry(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const size_t count = mesh_registry_specialist_count(ctx);
#define CASE(id, pin, run) id,
    static const char *const expected[] = {
#include "../fixtures/specialists.def"
    };
#undef CASE
    assert(count == sizeof expected / sizeof expected[0]);
    for (size_t i = 0; i < count; ++i)
        assert(!strcmp(mesh_registry_specialist_id(ctx, i), expected[i]));
    assert(strcmp(mesh_registry_specialist_id(ctx, 7), "S08") == 0);
    assert(strcmp(mesh_registry_specialist_id(ctx, 0), "S01") == 0);
    assert(mesh_registry_specialist_id(ctx, count) == NULL);
    MeshBlob description = {0};
    assert(mesh_registry_describe(ctx, "S01", &description) == MESH_OK);
    assert(strstr(description.data, "map.compose") != NULL);
    assert(strstr(description.data, "map.compare") != NULL);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);
    mesh_blob_release(ctx, &description);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

/* Check both sides of a capacity change. A failed growth must leave the
 * slot reusable, the caller's output untouched and every live byte owned. */
static void graph_growth(void)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.allocator = (MeshAllocator){ &allocator, test_alloc, test_realloc, test_free };
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    size_t halfway = 0, peak = 0;
    for (size_t i = 0; i < 4096; ++i) {
        MeshNodeId id = UINT32_MAX;
        if (i == 2048) {
            MeshAccounting before = mesh_context_usage(ctx);
            halfway = before.charged_work;
            allocator.fail_on = allocator.calls + 1;
            assert(mesh_graph_input(graph, i, &id) == MESH_NOMEM);
            assert(id == UINT32_MAX && mesh_context_usage(ctx).live_bytes == before.live_bytes);
            allocator.fail_on = 0;
        }
        assert(mesh_graph_input(graph, i, &id) == MESH_OK && id == i);
    }
    assert(mesh_context_usage(ctx).charged_work <= 3 * halfway);
    peak = mesh_context_usage(ctx).peak_bytes;
    mesh_graph_release(graph);
    assert(mesh_context_usage(ctx).live_bytes == initial);
    assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.bytes);

    /* One byte below the measured peak must fail when the old and new
     * buffers would coexist. Retain the old prefix for cleanup. */
    config.budget.live_bytes = peak - 1;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId last = 0;
    for (size_t i = 0; i < 2048; ++i)
        assert(mesh_graph_input(graph, i, &last) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_graph_input(graph, 2048, &last) == MESH_BUDGET && last == 2047);
    assert(mesh_context_usage(ctx).live_bytes == live);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.bytes);

    config.budget.live_bytes = peak;
    config.budget.work_units = halfway;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId id = 0;
    for (size_t i = 0; i < 2048; ++i)
        assert(mesh_graph_input(graph, i, &id) == MESH_OK);
    assert(mesh_graph_input(graph, 2048, &id) == MESH_BUDGET && id == 2047);
    mesh_graph_release(graph);
    assert(mesh_context_destroy(ctx) == MESH_OK && !allocator.bytes);
}

int main(void)
{
    graph_growth();
    const size_t allocation_count = run_case(0);
    for (size_t i = 1; i <= allocation_count; ++i) {
        run_case(i);
    }
    const size_t bridge_allocations = run_wide_bridge(0);
    for (size_t i = 1; i <= bridge_allocations; ++i) run_wide_bridge(i);
    const size_t layered_allocations = run_layered_solve(0);
    for (size_t i = 1; i <= layered_allocations; ++i) run_layered_solve(i);
    const size_t derivative_allocations = run_reverse_derivative(0);
    for (size_t i = 1; i <= derivative_allocations; ++i) run_reverse_derivative(i);
    const size_t woodbury_allocations = run_small_system(true, 0);
    for (size_t i = 1; i <= woodbury_allocations; ++i) run_small_system(true, i);
    const size_t ridge_allocations = run_small_system(false, 0);
    for (size_t i = 1; i <= ridge_allocations; ++i) run_small_system(false, i);
    const size_t certificate_allocations = check_certificates();
    const size_t matrix_allocations = check_matrix_allocations();
    const size_t matrix_chain_allocations = check_matrix_chain_allocations();
    const size_t bdd_allocations = check_bdd_allocations();
    const size_t tensor_bridge_allocations = check_tensor_bridge_allocations();
    const size_t discrete_bridge_allocations = check_discrete_bridge_allocations();
    const size_t scalar_promotion_allocations = check_scalar_promotion_allocations();
    const size_t bounded_output_allocations = check_bounded_output_allocations();
    const size_t system_allocations = check_small_system_allocations();
    const size_t legacy_allocations = check_legacy_allocations();
    const size_t piecewise_allocations = check_piecewise_allocations();
    const size_t bounds_allocations = check_bounds_allocations();
    const size_t relation_allocations = check_relation_allocations();
    const size_t tropical_allocations = check_tropical_allocations();
    const size_t control_allocations = check_control_allocations();
    const size_t product_allocations = check_product_allocations();
    const size_t pgf_allocations = check_pgf_allocations();
    const size_t markov_allocations = check_markov_allocations();
    const size_t pgf_extra_allocations = check_pgf_interval_and_moments_allocations();
    const size_t stats_allocations = check_stats_allocations();
    const size_t grouped_allocations = check_grouped_allocations();
    check_output_limit();
    check_registry();
    printf("API resource tests passed (%zu allocation failures including %zu for B01-B04, %zu for B05/B06, "
           "%zu for B12/B13, %zu for B15, %zu for S01-S07, %zu for S28/S50, %zu for S38, "
           "%zu for S42, %zu for S43, %zu for S14, %zu for S34, %zu for S12, %zu for S13, "
           "%zu for S37 and %zu for S39).\n",
           allocation_count + bridge_allocations + layered_allocations + derivative_allocations +
               woodbury_allocations + ridge_allocations + certificate_allocations + matrix_allocations +
               matrix_chain_allocations + bdd_allocations +
               tensor_bridge_allocations + discrete_bridge_allocations + scalar_promotion_allocations +
               bounded_output_allocations + system_allocations + legacy_allocations + pgf_allocations +
               piecewise_allocations + bounds_allocations + relation_allocations + tropical_allocations +
               control_allocations + product_allocations + markov_allocations + pgf_extra_allocations + stats_allocations +
               grouped_allocations,
           discrete_bridge_allocations, tensor_bridge_allocations, scalar_promotion_allocations,
           bounded_output_allocations, legacy_allocations, system_allocations, pgf_allocations + pgf_extra_allocations,
           piecewise_allocations, bounds_allocations, relation_allocations, tropical_allocations,
           control_allocations, product_allocations, markov_allocations, stats_allocations);
    printf("Adjacent live budgets passed for %zu public fixtures (%zu refused during the call, %zu during preparation).\n",
           public_live_boundaries, public_live_call_refusals, public_live_boundaries - public_live_call_refusals);
    printf("Adjacent work budgets passed for %zu additional public fixtures (%zu refused during the call, "
           "%zu during preparation).\n", public_work_boundaries, public_work_call_refusals,
           public_work_boundaries - public_work_call_refusals);
    return 0;
}
