#include <mesh/formats/circuit.h>
#include <mesh/formats/expression.h>
#include <mesh/formats/tensor.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Each byte chooses fields in bounded, fully backed descriptors. This keeps
 * pointer lifetimes and backing storage valid during malformed-schema tests. */
typedef struct {
    const uint8_t *data;
    size_t size;
} Input;

static unsigned take(Input *input)
{
    if (input->size == 0)
        return 0;
    --input->size;
    return *input->data++;
}

static void check_usage(MeshContext *ctx, MeshAccounting before)
{
    const MeshAccounting after = mesh_context_usage(ctx);
    assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    assert(after.charged_work >= before.charged_work && after.peak_bytes >= before.peak_bytes);
}

static MeshValue *check_import(MeshContext *ctx, MeshValue *sentinel, const char *format,
                               const void *descriptor, size_t size, MeshApiStatus expected)
{
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *value = sentinel;
    const MeshApiStatus status = mesh_value_import(ctx, format, descriptor, size, &value);
    if (status != expected)
        fprintf(stderr, "%s import expected %s, got %s\n", format, mesh_status_string(expected),
                mesh_status_string(status));
    assert(status == expected);
    assert(mesh_context_diagnostic(ctx).code == expected);
    if (status == MESH_OK) {
        MeshValueInfo info = {0};
        assert(value != sentinel && mesh_value_describe(value, &info) == MESH_OK);
        assert(strcmp(info.format_id, format) == 0);
        return value;
    }
    assert(value == sentinel);
    check_usage(ctx, before);
    return NULL;
}

static void expression_case(MeshContext *ctx, MeshValue *sentinel, unsigned mode, Input *input)
{
    uint64_t axes[] = {take(input), 256 + take(input)};
    const uint32_t magnitude = 1 + take(input);
    const size_t slot = take(input) % 2;
    MeshExpressionNode nodes[] = {
        {.op = MESH_EXPR_INPUT, .slot = slot},
        {.op = MESH_EXPR_CONSTANT, .constant = {.numerator = {1, 1, &magnitude}}},
        {.op = MESH_EXPR_ADD, .left = 0, .right = 1},
    };
    MeshExpressionInput descriptor = {MESH_DOMAIN_Q, 2, 3, 2, axes, nodes};
    size_t size = sizeof descriptor;
    switch (mode) {
    case 0: break;
    case 1: --size; break;
    case 2: axes[1] = axes[0]; break;
    case 3: descriptor.root = descriptor.node_count; break;
    case 4: nodes[0].slot = descriptor.input_count; break;
    case 5: nodes[2].left = descriptor.root; break;
    case 6: nodes[2].right = SIZE_MAX; break;
    case 7: nodes[2].op = (MeshExpressionOp)255; break;
    case 8: nodes[1].constant.denominator = (MeshIntegerInput){-1, 1, &magnitude}; break;
    case 9: nodes[1].constant.numerator.limbs = NULL; break;
    case 10: descriptor.domain = MESH_DOMAIN_GF2; break;
    case 11: descriptor.nodes = NULL; break;
    }
    MeshValue *value = check_import(ctx, sentinel, "expression.dag@1", &descriptor, size,
                                    mode == 0 ? MESH_OK : MESH_INVALID);
    if (value) {
        const uint32_t coordinates[] = {1 + take(input), 257 + take(input)};
        const MeshNumberInput entries[] = {
            {.numerator = {1, 1, &coordinates[0]}},
            {.numerator = {1, 1, &coordinates[1]}},
        };
        const MeshNumericVectorInput point_spec = {MESH_DOMAIN_Q, 2, axes, entries};
        MeshValue *point = NULL, *answer = NULL;
        assert(mesh_value_import(ctx, "vector.number@1", &point_spec, sizeof point_spec, &point) == MESH_OK);
        const MeshRequest request = {.operation_id = "expression.evaluate"};
        const MeshValue *const operands[] = {value, point};
        assert(mesh_call(ctx, &request, operands, 2, NULL, &answer) == MESH_OK);
        int64_t exact = -1;
        assert(mesh_value_get_i64(ctx, answer, &exact) == MESH_OK &&
               exact == (int64_t)magnitude + coordinates[slot]);
        mesh_value_release(answer);
        mesh_value_release(point);
        mesh_value_release(value);
    }
}

static void circuit_case(MeshContext *ctx, MeshValue *sentinel, unsigned mode, Input *input)
{
    uint64_t axes[] = {take(input), 256 + take(input)};
    size_t arities[] = {2, 2 + take(input) % 3};
    size_t children[] = {take(input) % 2, take(input) % 2};
    MeshCircuitNode nodes[] = {
        {.op = MESH_CIRCUIT_FALSE}, {.op = MESH_CIRCUIT_TRUE},
        {MESH_CIRCUIT_DECISION, 0, 2, children},
    };
    MeshCircuitInput descriptor = {2, axes, arities, NULL, 3, nodes};
    size_t size = sizeof descriptor;
    switch (mode) {
    case 0: break;
    case 1: --size; break;
    case 2: axes[1] = axes[0]; break;
    case 3: arities[1] = 0; break;
    case 4: nodes[2].axis = descriptor.axis_count; break;
    case 5: nodes[2].count = 1; break;
    case 6: children[1] = 2; break;
    case 7: children[0] = SIZE_MAX; break;
    case 8: nodes[2].children = NULL; break;
    case 9: nodes[2].op = (MeshCircuitOp)255; break;
    case 10: nodes[0].count = 1; nodes[0].children = children; break;
    case 11: descriptor.arities = NULL; break;
    }
    MeshValue *value = check_import(ctx, sentinel, "circuit@1", &descriptor, size,
                                    mode == 0 ? MESH_OK : MESH_INVALID);
    if (value) {
        MeshValue *answer = NULL;
        const MeshRequest request = {.operation_id = "circuit.total"};
        const MeshValue *const operands[] = {value};
        assert(mesh_call_specialist(ctx, "S56.circuit.total.v1", &request, operands, 1, NULL, &answer) == MESH_OK);
        int64_t exact = -1;
        assert(mesh_value_get_i64(ctx, answer, &exact) == MESH_OK &&
               exact == (int64_t)((children[0] + children[1]) * arities[1]));
        mesh_value_release(answer);
        mesh_value_release(value);
    }
}

static void train_case(MeshContext *ctx, MeshValue *sentinel, unsigned mode, Input *input)
{
    uint64_t axes[] = {take(input), 256 + take(input)};
    uint64_t arities[] = {2, 2};
    uint64_t ranks[] = {1, 1, 1};
    int64_t cells[5] = {0};
    for (size_t i = 0; i < 4; ++i)
        cells[i] = (int64_t)take(input) - 128;
    MeshTtI64Input descriptor = {axes, arities, ranks, 2, cells, 4};
    size_t size = sizeof descriptor;
    MeshApiStatus expected = MESH_INVALID;
    switch (mode) {
    case 0: expected = MESH_OK; break;
    case 1: --size; break;
    case 2: axes[1] = axes[0]; break;
    case 3: arities[0] = 0; break;
    case 4: ranks[0] = 2; break;
    case 5: ranks[1] = 0; break;
    case 6: ranks[1] = 2; break;
    case 7: ++descriptor.coefficient_count; break;
    case 8: descriptor.coefficients = NULL; break;
    case 9: descriptor.axis_ids = NULL; break;
    case 10: descriptor.ranks = NULL; break;
    case 11: arities[1] = SIZE_MAX; expected = MESH_RANGE; break;
    }
    MeshValue *value = check_import(ctx, sentinel, "function.tt@1", &descriptor, size, expected);
    if (value) {
        MeshValue *answer = NULL;
        const MeshRequest request = {.operation_id = "function.sum"};
        const MeshValue *const operands[] = {value};
        assert(mesh_call_specialist(ctx, "S18.tt.sum.v1", &request, operands, 1, NULL, &answer) == MESH_OK);
        int64_t exact = 0;
        assert(mesh_value_get_i64(ctx, answer, &exact) == MESH_OK &&
               exact == (cells[0] + cells[1]) * (cells[2] + cells[3]));
        mesh_value_release(answer);
        mesh_value_release(value);
    }
}

static void lifecycle_case(MeshContext *ctx, MeshValue *value, unsigned mode, Input *input)
{
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId node = UINT32_MAX, result = UINT32_MAX;
    char operation[] = "vector.entry";
    char key[] = "index";
    const uint64_t index = take(input) % 2;
    MeshAttr attrs[] = {{key, MESH_ATTR_U64, {.u64 = index}}, {key, MESH_ATTR_U64, {.u64 = 0}}};
    MeshRequest request = {operation, attrs, 1};
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    const MeshAccounting empty = mesh_context_usage(ctx);
    assert(mesh_graph_input(graph, 1, &node) == MESH_INVALID && node == UINT32_MAX);
    check_usage(ctx, empty);
    assert(mesh_graph_input(graph, 0, &node) == MESH_OK);
    MeshNodeId operand = node;
    switch (mode) {
    case 1: request.attr_count = 2; break;
    case 2: request.attrs = NULL; break;
    case 3: key[0] = '\0'; break;
    case 4: operation[0] = '\0'; break;
    case 5: attrs[0].kind = (MeshAttrKind)255; break;
    case 6: operand = UINT32_MAX; break;
    }
    if (mode >= 1 && mode <= 6) {
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(mesh_graph_add(graph, &request, &operand, 1, &result) == MESH_INVALID && result == UINT32_MAX);
        check_usage(ctx, before);
    }
    operation[0] = 'v';
    key[0] = 'i';
    attrs[0].kind = MESH_ATTR_U64;
    request = (MeshRequest){operation, attrs, 1};
    assert(mesh_graph_add(graph, &request, &node, 1, &result) == MESH_OK);
    operation[0] = key[0] = '\0';
    attrs[0].as.u64 = UINT64_MAX;
    MeshNodeId roots[] = {result, node, result};
    assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_OK);
    roots[2] = UINT32_MAX;
    const MeshAccounting before_invalid_root = mesh_context_usage(ctx);
    assert(mesh_graph_set_outputs(graph, roots, 3) == MESH_INVALID);
    check_usage(ctx, before_invalid_root);

    const MeshValue *args[] = {value};
    assert(mesh_plan_compile(ctx, graph, args, 1, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    assert(mesh_plan_output_count(plan) == 3);
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *outputs[] = {value, value, value, value};
    MeshContext *other = NULL;
    MeshValue *foreign = NULL;
    const MeshNumberInput entries[2] = {0};
    const MeshNumericVectorInput descriptor = {MESH_DOMAIN_Z, 2, NULL, entries};
    if (mode == 7) {
        assert(mesh_plan_run(ctx, plan, args, 1, outputs, take(input) % 3) == MESH_BUFFER_SMALL);
    } else if (mode == 8) {
        assert(mesh_plan_run(ctx, plan, args, 0, outputs, 4) == MESH_INVALID);
    } else if (mode == 9) {
        assert(mesh_context_create(NULL, &other) == MESH_OK);
        assert(mesh_plan_run(other, plan, args, 1, outputs, 4) == MESH_INVALID);
    } else if (mode == 10) {
        args[0] = NULL;
        assert(mesh_plan_run(ctx, plan, args, 1, outputs, 4) == MESH_STALE_PLAN);
    } else if (mode == 11) {
        assert(mesh_context_create(NULL, &other) == MESH_OK);
        assert(mesh_value_import(other, "vector.number@1", &descriptor, sizeof descriptor, &foreign) == MESH_OK);
        args[0] = foreign;
        assert(mesh_plan_run(ctx, plan, args, 1, outputs, 4) == MESH_STALE_PLAN);
    }
    for (size_t i = 0; i < 4; ++i)
        assert(outputs[i] == value);
    check_usage(ctx, before);
    if (other) {
        mesh_value_release(foreign);
        assert(mesh_context_destroy(other) == MESH_OK);
    }
    args[0] = value;
    assert(mesh_plan_run(ctx, plan, args, 1, outputs, 4) == MESH_OK);
    assert(outputs[0] != value && outputs[1] == value && outputs[0] == outputs[2] && outputs[3] == value);
    int64_t exact = -1;
    assert(mesh_value_get_i64(ctx, outputs[0], &exact) == MESH_OK && exact == (int64_t)index + 1);
    assert(mesh_context_destroy(ctx) == MESH_INVALID);
    for (size_t i = 0; i < 3; ++i)
        mesh_value_release(outputs[i]);
    mesh_plan_release(plan);
}

/* The default executable exercises every mutation, and libFuzzer can invoke
 * this same bounded decoder with tests compiled under MESH_LIBFUZZER. */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    Input input = {data, size};
    const unsigned family = take(&input) % 4;
    const unsigned mode = take(&input) % 12;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    const size_t initial_live = mesh_context_usage(ctx).live_bytes;
    const uint32_t limbs[] = {1, 2};
    const MeshNumberInput entries[] = {{.numerator = {1, 1, limbs}}, {.numerator = {1, 1, limbs + 1}}};
    const MeshNumericVectorInput descriptor = {MESH_DOMAIN_Z, 2, NULL, entries};
    MeshValue *sentinel = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &descriptor, sizeof descriptor, &sentinel) == MESH_OK);
    const size_t ready_live = mesh_context_usage(ctx).live_bytes;
    switch (family) {
    case 0: expression_case(ctx, sentinel, mode, &input); break;
    case 1: circuit_case(ctx, sentinel, mode, &input); break;
    case 2: train_case(ctx, sentinel, mode, &input); break;
    case 3: lifecycle_case(ctx, sentinel, mode, &input); break;
    }
    assert(mesh_context_usage(ctx).live_bytes == ready_live);
    mesh_value_release(sentinel);
    assert(mesh_context_usage(ctx).live_bytes == initial_live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}

#ifndef MESH_LIBFUZZER
int main(void)
{
    uint32_t state = UINT32_C(0x41e5bd91);
    for (unsigned pass = 0; pass < 8; ++pass) {
        for (uint8_t family = 0; family < 4; ++family) {
            for (uint8_t mode = 0; mode < 12; ++mode) {
                uint8_t data[10] = {family, mode};
                for (size_t i = 2; i < sizeof data; ++i) {
                    state = state * UINT32_C(1664525) + UINT32_C(1013904223);
                    data[i] = (uint8_t)(state >> 24);
                }
                LLVMFuzzerTestOneInput(data, pass == 0 ? 2 : sizeof data);
            }
        }
    }
    LLVMFuzzerTestOneInput(NULL, 0);
}
#endif
