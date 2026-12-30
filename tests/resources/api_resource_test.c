#include <mesh/formats/arithmetic.h>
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
#include <mesh/formats/vector.h>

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
#ifdef _MSC_VER
    long double floating;
    uint64_t integer;
    void *pointer;
    void (*function)(void);
#else
    max_align_t alignment;
#endif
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

static void check_publication_boundaries(MeshWorkPolicy policy)
{
    FaultAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.output_bytes = sizeof(int64_t);
    config.allocator = (MeshAllocator){&allocator, test_alloc, test_realloc, test_free};
    MeshContext *ctx = NULL, *foreign = NULL;
    if (policy) {
        const MeshContextConfigV2 v2 = {MESH_CONTEXT_CONFIG_V2_VERSION, config, MESH_WORK_MODEL_V2,
                                       policy, config.budget.work_units};
        assert(mesh_context_create_v2(&v2, &ctx) == MESH_OK);
    } else {
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
    }
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);

    const int64_t number = 42;
    MeshValue *value = NULL, *foreign_value = NULL;
    assert(mesh_value_import(ctx, "scalar.i64@1", &number, sizeof number, &value) == MESH_OK);
    assert(mesh_value_import(foreign, "scalar.i64@1", &number, sizeof number, &foreign_value) == MESH_OK);
    const MeshValue *const bad_inputs[] = {value, foreign_value};
    const MeshValue *const good_inputs[] = {value, value};
    const MeshRequest add = {.operation_id = "math.add"};
    const MeshAttr attr = {.key = "unused", .kind = MESH_ATTR_U64};
    const size_t impossible_count = SIZE_MAX / sizeof attr + 1;
    const MeshRequest oversized = {.operation_id = "math.add", .attrs = &attr, .attr_count = impossible_count};
    MeshValue *result = value;
    const MeshAccounting before = mesh_context_usage(ctx);
    const size_t calls = allocator.calls;
    allocator.fail_on = calls + 1;
    assert(mesh_call(ctx, &add, bad_inputs, 2, NULL, &result) == MESH_INVALID);
    assert(mesh_call_specialist(ctx, "S08", &add, bad_inputs, 2, NULL, &result) == MESH_INVALID);
    assert(mesh_call(ctx, &oversized, good_inputs, 2, NULL, &result) == MESH_INVALID);
    assert(allocator.calls == calls && result == value);
    assert(mesh_call(ctx, &add, good_inputs, 2, NULL, &result) == MESH_NOMEM);
    assert(result == value && mesh_context_usage(ctx).live_bytes == before.live_bytes);

    const MeshU64VectorInput empty_vector = {0};
    allocator.fail_on = allocator.calls + 2; /* Value header succeeds before backing allocation fails. */
    assert(mesh_value_import(ctx, "vector.u64@1", &empty_vector, sizeof empty_vector, &result) == MESH_NOMEM);
    assert(result == value && mesh_context_usage(ctx).live_bytes == before.live_bytes);
    allocator.fail_on = 0;
    MeshValue *empty = NULL;
    assert(mesh_value_import(ctx, "vector.u64@1", &empty_vector, sizeof empty_vector, &empty) == MESH_OK);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, empty, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == 0 && mesh_context_usage(ctx).emitted_bytes == 0);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(empty);

    assert(mesh_value_export(ctx, value, "array/row-major-i64", NULL, 0, &blob) == MESH_OK);
    const MeshBlob original = blob;
    assert(mesh_value_export(ctx, value, "array/row-major-i64", &attr, impossible_count, &blob) == MESH_INVALID);
    mesh_blob_release(foreign, &blob);
    assert(blob.data == original.data && blob.size == original.size && blob._owned == original._owned);
    assert(blob.size == sizeof number && (uintptr_t)blob.data % _Alignof(int64_t) == 0);
    int64_t decoded = 0;
    memcpy(&decoded, blob.data, sizeof decoded);
    assert(decoded == number);
    assert(mesh_context_usage(ctx).emitted_bytes == sizeof number);
    mesh_blob_release(ctx, &blob);
    assert(!blob.data && !blob.size && !blob._owned);
    assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
    mesh_value_release(foreign_value);
    mesh_value_release(value);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    assert(allocator.bytes == 0);
}

#include "api_resource/operation_fixtures.inc"
#include "api_resource/work_and_live.inc"
#include "api_resource/bridges.inc"
#include "api_resource/matrix.inc"
#include "api_resource/bdd_and_graph.inc"
#include "api_resource/structured_budgets.inc"

int main(void)
{
    check_publication_boundaries(0);
    check_publication_boundaries(MESH_WORK_GUARANTEED);
    check_publication_boundaries(MESH_WORK_INCREMENTAL);
    const size_t train_allocations = check_tt_operation_budgets();
    check_csr_compose_budget();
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
               grouped_allocations + train_allocations,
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
