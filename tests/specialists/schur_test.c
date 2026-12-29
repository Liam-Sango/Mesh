#include <mesh/formats/blocks.h>
#include <mesh/formats/schur.h>
#include <mesh/formats/vector.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define REDUCE "S72.schur.condense.v1"
#define SOLVE "S72.schur.solve.v1"

static const MeshRequest reduce = {.operation_id = "linear.condense"};
static const MeshRequest solve = {.operation_id = "linear.schur_solve"};

static MeshNumberInput number(const uint32_t *x)
{
    return *x ? (MeshNumberInput){.numerator = {1, 1, x}} : (MeshNumberInput){0};
}

static MeshValue *import(MeshContext *ctx, const char *name, const void *data, size_t bytes)
{
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, name, data, bytes, &v) == MESH_OK);
    return v;
}

static MeshValue *vector(MeshContext *ctx, const uint32_t *x, size_t n, const uint64_t *ids)
{
    MeshNumberInput values[8];
    assert(n <= 8);
    for (size_t i = 0; i < n; ++i)
        values[i] = number(x + i);
    MeshNumericVectorInput data = {MESH_DOMAIN_Q, n, ids, values};
    return import(ctx, "vector.number@1", &data, sizeof data);
}

static void check(MeshContext *ctx, MeshValue *v, size_t index, const char *expected)
{
    const MeshAttr attr = {"index", MESH_ATTR_U64, {.u64 = index}};
    const MeshRequest entry = {"vector.entry", &attr, 1};
    const MeshValue *args[] = {v};
    MeshValue *cell = NULL;
    MeshBlob blob = {0};
    assert(mesh_call(ctx, &entry, args, 1, NULL, &cell) == MESH_OK);
    assert(mesh_value_export(ctx, cell, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(strcmp(blob.data, expected) == 0);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(cell);
}

static void assembled(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    /* Non-symmetric couplings and a zero leading pivot in the first block. */
    const uint32_t full[] = {5,1,1,0,0, 0,6,2,1,1, 1,2,0,2,0, 0,1,3,1,0, 1,0,0,0,2};
    const uint32_t packed[] = {5,1,0,6, 0,2,3,1, 1,2,0,1, 1,0,2,1, 2,1,0,0,1};
    const uint32_t rhs[] = {14,21,12,14,12}, expected[] = {2,1,3,4,5};
    MeshNumberInput matrix[25], blocks[21];
    for (size_t i = 0; i < 25; ++i)
        matrix[i] = number(full + i);
    for (size_t i = 0; i < 21; ++i)
        blocks[i] = number(packed + i);
    size_t sizes[] = {2,1};
    MeshSchurInput spec = {2,2,sizes,blocks,21};
    MeshBareissInput dense = {5,matrix,25};
    MeshValue *a = import(ctx, "linear.schur@1", &spec, sizeof spec);
    MeshValue *d = import(ctx, "linear.bareiss@1", &dense, sizeof dense);
    MeshValue *f = vector(ctx, rhs, 5, NULL), *all = NULL, *result = NULL;
    const MeshValue *input[] = {a,f}, *direct[] = {d,f};
    const MeshRequest linear = {.operation_id = "linear.solve"};
    assert(mesh_call(ctx, &linear, direct, 2, NULL, &all) == MESH_OK);
    assert(mesh_call_specialist(ctx, REDUCE, &reduce, input, 2, NULL, &result) == MESH_OK);
    const char *augmented[] = {"31/6","1","34/3","-2/3","5","11/3"};
    for (size_t i = 0; i < 6; ++i)
        check(ctx, result, i, augmented[i]);
    mesh_value_release(result);
    size_t offset = 0;
    for (size_t part = 0; part < 3; ++part) {
        MeshAttr block = {"block", MESH_ATTR_U64, {.u64 = part ? part - 1 : 0}};
        MeshRequest req = {"linear.schur_solve", part ? &block : NULL, part ? 1u : 0u};
        assert(mesh_call_specialist(ctx, SOLVE, &req, input, 2, NULL, &result) == MESH_OK);
        for (size_t i = 0; i < (part ? sizes[part - 1] : 2); ++i, ++offset) {
            char text[16];
            snprintf(text, sizeof text, "%u", (unsigned)expected[offset]);
            check(ctx, all, offset, text);
            check(ctx, result, i, text);
            uint32_t sum = 0;
            for (size_t j = 0; j < 5; ++j)
                sum += full[offset * 5 + j] * expected[j];
            assert(sum == rhs[offset]);
        }
        mesh_value_release(result);
    }
    mesh_value_release(all);
    mesh_value_release(f);
    mesh_value_release(d);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void failure(MeshContext *ctx, const MeshRequest *req, MeshValue *a, MeshValue *f,
                    MeshApiStatus expected)
{
    const MeshValue *args[] = {a,f};
    MeshValue *sentinel = a;
    size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call(ctx, req, args, 2, NULL, &sentinel) == expected);
    assert(sentinel == a && mesh_context_usage(ctx).live_bytes == before);
}

static void validation(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    uint32_t values[] = {3,2,1,1}, rhs[] = {3,4};
    MeshNumberInput entries[4];
    for (size_t i = 0; i < 4; ++i)
        entries[i] = number(values + i);
    size_t k = 1;
    MeshSchurInput spec = {1,1,&k,entries,3};
    MeshValue *a = NULL, *v = NULL;
    assert(mesh_value_import(ctx, "linear.schur@1", &spec, sizeof spec, &a) == MESH_INVALID);
    spec.entry_count = 4;
    k = 0;
    assert(mesh_value_import(ctx, "linear.schur@1", &spec, sizeof spec, &a) == MESH_INVALID);
    k = SIZE_MAX;
    assert(mesh_value_import(ctx, "linear.schur@1", &spec, sizeof spec, &a) == MESH_BUDGET);
    k = 1;
    entries[1] = (MeshNumberInput){0};
    a = import(ctx, "linear.schur@1", &spec, sizeof spec);
    MeshValue *f = vector(ctx, rhs, 2, NULL);
    failure(ctx, &reduce, a, f, MESH_GUARANTEE);
    mesh_value_release(a);
    entries[1] = number(values + 2);
    entries[0] = entries[1];
    a = import(ctx, "linear.schur@1", &spec, sizeof spec);
    failure(ctx, &solve, a, f, MESH_GUARANTEE);
    const MeshValue *args[] = {a,f};
    assert(mesh_call(ctx, &reduce, args, 2, NULL, &v) == MESH_OK);
    check(ctx, v, 0, "0");
    mesh_value_release(v);
    const uint64_t ids[] = {1,0};
    MeshValue *bad = vector(ctx, rhs, 2, ids);
    failure(ctx, &reduce, a, bad, MESH_INVALID);
    mesh_value_release(bad);
    mesh_value_release(a);

    /* B = 3/2, A = 1. Changing the supplied sizes after import must
     * leave the retained partition and the compiled plan unchanged. */
    entries[0] = number(values);
    entries[0].denominator = number(values + 1).numerator;
    a = import(ctx, "linear.schur@1", &spec, sizeof spec);
    MeshAttr block = {"block", MESH_ATTR_U64, {.u64 = 1}};
    MeshRequest req = {"linear.schur_solve", &block, 1};
    failure(ctx, &req, a, f, MESH_RANGE);
    block.as.u64 = 0;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshNodeId nodes[2], output;
    args[0] = a;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    assert(mesh_graph_input(graph, 0, nodes) == MESH_OK);
    assert(mesh_graph_input(graph, 1, nodes + 1) == MESH_OK);
    assert(mesh_graph_add(graph, &req, nodes, 2, &output) == MESH_OK);
    assert(mesh_graph_set_outputs(graph, &output, 1) == MESH_OK);
    assert(mesh_plan_compile(ctx, graph, args, 2, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    mesh_value_release(f);
    rhs[0] = 5;
    f = vector(ctx, rhs, 2, NULL);
    args[1] = f;
    k = 2;
    assert(mesh_plan_run(ctx, plan, args, 2, &v, 1) == MESH_OK);
    check(ctx, v, 0, "2");
    mesh_value_release(v);
    mesh_value_release(a);
    k = 1;
    a = import(ctx, "linear.schur@1", &spec, sizeof spec);
    args[0] = a;
    v = a;
    assert(mesh_plan_run(ctx, plan, args, 2, &v, 1) == MESH_STALE_PLAN && v == a);
    mesh_plan_release(plan);
    mesh_value_release(a);
    mesh_value_release(f);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide_partition(void)
{
    /* B = count + 1, A_i = C_i = D_i = 1. Every interior contributes
     * one to the Schur subtraction, leaving y = 3 and x_i = 2. */
    enum { count = 256 };
    const uint32_t values[] = {count + 1, 1, 5 * count + 3, 5};
    MeshNumberInput data[3 * count + 1], f[count + 1];
    size_t sizes[count];
    data[0] = number(values);
    f[0] = number(values + 2);
    for (size_t i = 0; i < count; ++i) {
        sizes[i] = 1;
        data[3 * i + 1] = data[3 * i + 2] = data[3 * i + 3] = number(values + 1);
        f[i + 1] = number(values + 3);
    }
    const MeshSchurInput spec = {1, count, sizes, data, 3 * count + 1};
    const MeshNumericVectorInput rhs = {MESH_DOMAIN_Q, count + 1, NULL, f};
    const MeshAttr attr = {"block", MESH_ATTR_U64, {.u64 = count - 1}};
    const MeshRequest last = {"linear.schur_solve", &attr, 1};
    for (size_t mode = 0; mode < 2; ++mode) {
        MeshConfig config = mesh_config_default();
        config.budget.work_units = mode ? SIZE_MAX : 1000000;
        MeshContext *ctx = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        MeshValue *a = import(ctx, "linear.schur@1", &spec, sizeof spec);
        MeshValue *b = import(ctx, "vector.number@1", &rhs, sizeof rhs);
        if (mode && SIZE_MAX > UINT32_MAX) {
            const MeshValue *args[] = {a, b};
            MeshValue *v = NULL;
            assert(mesh_call(ctx, &last, args, 2, NULL, &v) == MESH_OK);
            check(ctx, v, 0, "2");
            MeshValueInfo info;
            assert(mesh_value_describe(v, &info) == MESH_OK && info.coefficient_bits_upper == 2);
            mesh_value_release(v);
        } else {
            failure(ctx, &last, a, b, MESH_BUDGET);
        }
        mesh_value_release(a);
        mesh_value_release(b);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

/* The three imports store different numbers of coefficients, but none
 * represents a function on a binary axis. Exercise both sides of max_terms. */
static void matrix_limits(void)
{
    const uint32_t one = 1;
    const MeshNumberInput cells[] = {number(&one), number(&one), number(&one), number(&one)};
    const size_t offsets[] = {0, 1};
    const MeshBareissInput dense = {1, cells, 1};
    const MeshBlocksInput blocks = {1, cells, cells, cells, 1, offsets, 2};
    const MeshSchurInput arrow = {1, 1, offsets + 1, cells, 4};
    const struct {
        const char *selector;
        const void *input;
        size_t bytes, terms;
    } cases[] = {
        {"linear.bareiss@1", &dense, sizeof dense, 4},
        {"linear.blocks@1", &blocks, sizeof blocks, 7},
        {"linear.schur@1", &arrow, sizeof arrow, 4},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        for (size_t less = 0; less <= 1; ++less) {
            MeshConfig config = mesh_config_default();
            config.budget.max_terms = cases[i].terms - less;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *v = NULL;
            MeshApiStatus status = mesh_value_import(ctx, cases[i].selector, cases[i].input, cases[i].bytes, &v);
            if (less) {
                assert(status == MESH_BUDGET && !v);
            } else {
                MeshValueInfo info = {0};
                MeshAxisGroup axis;
                assert(status == MESH_OK && mesh_value_describe(v, &info) == MESH_OK);
                assert(info.logical_axis_count == 0 && info.terms_upper == cases[i].terms);
                assert(mesh_value_axis_group(v, "domain", 0, &axis) == MESH_INVALID);
            }
            mesh_value_release(v);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}

int main(void)
{
    matrix_limits();
    assembled();
    validation();
    wide_partition();
    printf("registration_oracle " REDUCE " inputs=4,4 domain=4 case=augmented-boundary checks=6\n");
    printf("registration_oracle " SOLVE " inputs=4,4 domain=4 case=full-system-residual checks=5\n");
    return 0;
}
