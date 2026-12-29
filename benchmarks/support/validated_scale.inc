/* Supplementary capacity sweep. Keep it separate from the fixed three-scale
 * comparisons so consumers of mesh.benchmark.v1 keep exactly the same schema.
 * Use process CPU time here because a capacity run can be externally paused. */
#include <time.h>

typedef struct {
    uint32_t top, bottom;
    MeshNumberInput number;
} ScaleCell;

static void scale_set(ScaleCell *cell, int numerator, unsigned denominator)
{
    cell->top = (uint32_t)(numerator < 0 ? -numerator : numerator);
    cell->bottom = denominator;
    if (numerator)
        cell->number.numerator = (MeshIntegerInput){numerator < 0 ? -1 : 1, 1, &cell->top};
    if (denominator > 1)
        cell->number.denominator = (MeshIntegerInput){1, 1, &cell->bottom};
}

static MeshValue *scale_input(MeshContext *ctx, const ScaleCell *data, size_t n)
{
    MeshNumberInput *entries = calloc(n, sizeof *entries);
    if (!entries)
        exit(2);
    for (size_t i = 0; i < n; ++i)
        entries[i] = data[i].number;
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, n, NULL, entries};
    MeshValue *out = NULL;
    CHECK(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &out));
    free(entries);
    return out;
}

static double scale_cpu(void)
{
    clock_t ticks = clock();
    if (ticks == (clock_t)-1)
        exit(2);
    return 1e6 * (double)ticks / CLOCKS_PER_SEC;
}

/* Reject an unrepresentable fixture before allocating or indexing its cells. */
static size_t scale_product(size_t a, size_t b)
{
    if (a && b > SIZE_MAX / a)
        exit(2);
    return a * b;
}

static size_t scale_sum(size_t a, size_t b)
{
    if (b > SIZE_MAX - a)
        exit(2);
    return a + b;
}

static void scale_case(unsigned id, unsigned n, unsigned variant_id, size_t budget)
{
    /* Coordinates are also stored as signed fixture coefficients. */
    if (!n || n > INT_MAX || variant_id > 1)
        exit(2);
    const unsigned rank = variant_id + 1;
    size_t length[4] = {0}, count = 2;
    const char *op = NULL, *key = NULL;
    unsigned attribute = n;
    switch (id) {
    case 84:
        length[0] = scale_sum(4, scale_product(2, n));
        length[1] = 1;
        op = "chebyshev.evaluate";
        break;
    case 87:
        /* Prove the root of z^n - 1 before differentiating z^n - theta. */
        count = 4;
        length[0] = 6;
        length[1] = 3;
        length[2] = 8;
        length[3] = 2;
        op = "implicit.directional";
        key = "degree";
        break;
    case 96:
        length[0] = length[1] = scale_product(4, scale_product(n, rank));
        op = "quadrature.integrate";
        key = "dimensions";
        break;
    case 97:
        length[1] = scale_product(n, scale_sum(n, 2));
        length[0] = scale_product(2, length[1]);
        op = "contraction.enclose";
        key = "degree";
        attribute = 1;
        break;
    case 98:
        length[0] = 4;
        length[1] = 3 + variant_id;
        op = "taylor.advance";
        key = "steps";
        break;
    default:
        exit(2);
    }
    size_t total = 0, largest = 0;
    for (size_t i = 0; i < count; ++i) {
        total = scale_sum(total, length[i]);
        if (length[i] > largest)
            largest = length[i];
    }
    const size_t resident = scale_sum(scale_product(total, sizeof(ScaleCell)),
                                      scale_product(largest, sizeof(MeshNumberInput)));
    ScaleCell *a = calloc(total, sizeof *a);
    if (!a)
        exit(2);
    ScaleCell *b = a + length[0];
    if (id == 84) {
        scale_set(a + 1, 1, 1);
        scale_set(b, 1, 1);
        if (variant_id) {
            scale_set(a + 2, 1, 1);
            scale_set(a + 3, 1, 2);
        }
        for (size_t k = 0; k < n; ++k)
            scale_set(a + 4 + 2*k + variant_id, 1, 1);
    } else if (id == 87) {
        scale_set(a + 1, 1, 1);
        scale_set(a + 2, (int)n, 1);
        scale_set(a + 4, -1, 1);
        scale_set(b, (int)(2*n - variant_id), 2*n);
        scale_set(b + 1, (int)(2*n + variant_id), 2*n);
        scale_set(b + 2, 1, n);
        ScaleCell *system = b + 3;
        scale_set(system + 1, 1, 1);
        scale_set(system + 2, (int)n, 1);
        scale_set(system + 5, -1, 1);
        scale_set(system + 7, 1, 1);
        scale_set(system + 8, 1, 1);
        scale_set(system + 9, 1, 1);
    } else if (id == 96) {
        for (size_t i = 0; i < length[0] / 4; ++i) {
            scale_set(a + 4*i + 1, 1, 1);
            scale_set(b + 4*i, 1, 1);
            scale_set(b + 4*i + 2, 1, 1);
        }
    } else if (id == 97) {
        for (size_t i = 0; i < n; ++i) {
            ScaleCell *row = a + 2*i*(n+2);
            scale_set(row, (int)i, 1);
            scale_set(row + 1, 1, 1);
            scale_set(row + 2 + i, 1, 1);
            scale_set(row + n + 2, (int)i, 1);
            scale_set(row + n + 3, -1, 1);
            scale_set(b + 2*i + 1, 2, 1);
            scale_set(b + 2*n + i*n + i, 1, rank);
        }
    } else {
        scale_set(a, 1, 16);
        scale_set(a + 2, 1, 1);
        scale_set(a + 3, 4, 1);
        scale_set(b, 1, 1);
        scale_set(b + 1, 1, 1);
        if (variant_id)
            scale_set(b + 2, 1, 1);
    }

    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = budget;
    cfg.budget.resident_bytes = resident;
    MeshContext *ctx = NULL;
    CHECK(mesh_context_create(&cfg, &ctx));
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *values[4] = {0};
    const MeshValue *inputs[4];
    MeshNodeId nodes[4], output;
    double start = scale_cpu();
    CHECK(mesh_graph_create(ctx, &graph));
    size_t offset = 0;
    for (size_t i = 0; i < count; ++i) {
        inputs[i] = values[i] = scale_input(ctx, a + offset, length[i]);
        offset += length[i];
        CHECK(mesh_graph_input(graph, i, nodes + i));
    }
    const MeshAttr attr = {key, MESH_ATTR_U64, {.u64 = attribute}};
    const MeshRequest req = {op, key ? &attr : NULL, key != NULL};
    if (id == 87) {
        const MeshRequest point = {"contraction.point", &attr, 1};
        MeshNodeId root;
        CHECK(mesh_graph_add(graph, &point, nodes, 2, &root));
        const MeshNodeId args[] = {nodes[2], root, nodes[3]};
        CHECK(mesh_graph_add(graph, &req, args, 3, &output));
    } else
        CHECK(mesh_graph_add(graph, &req, nodes, count, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    MeshApiStatus status = mesh_plan_compile(ctx, graph, inputs, count, NULL, &plan);
    const double setup = scale_cpu() - start;
    mesh_graph_release(graph);
    MeshValue *result = NULL, *repeat = NULL;
    const bool admitted = status == MESH_OK;
    double cold = -1, warm = -1;
    if (admitted) {
        start = scale_cpu();
        status = mesh_plan_run(ctx, plan, inputs, count, &result, 1);
        cold = scale_cpu() - start;
    }
    MeshApiStatus second = status;
    if (status == MESH_OK) {
        start = scale_cpu();
        second = mesh_plan_run(ctx, plan, inputs, count, &repeat, 1);
        warm = scale_cpu() - start;
    }
    MeshValueInfo info = {0};
    if (status == MESH_OK)
        CHECK(mesh_value_describe(result, &info));
    MeshAccounting usage = mesh_context_usage(ctx);
    printf("S%u %u %u %zu %d %d %d %.0f %.0f %.0f %zu %zu %zu %zu %zu", id, n, variant_id,
           budget, (int)admitted, (int)status, (int)second, setup, cold, warm, usage.charged_work,
           usage.peak_bytes, cfg.budget.resident_bytes, info.stored_bytes, info.coefficient_bits_upper);
    for (size_t run = 0; run < 2; ++run) {
        MeshValue *value = run ? repeat : result;
        if (!value)
            continue;
        for (size_t j = 0; j < (id == 87 ? 1u : 2u); ++j) {
            const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = j}};
            const MeshRequest read = {"vector.entry", &index, 1};
            const MeshValue *arg = value;
            MeshValue *cell = NULL;
            CHECK(mesh_call(ctx, &read, &arg, 1, NULL, &cell));
            MeshBlob text = {0};
            CHECK(mesh_value_export(ctx, cell, "text/canonical", NULL, 0, &text));
            printf(" %s", (const char *)text.data);
            mesh_blob_release(ctx, &text);
            mesh_value_release(cell);
        }
        mesh_value_release(value);
    }
    putchar('\n');
    mesh_plan_release(plan);
    for (size_t i = 0; i < count; ++i)
        mesh_value_release(values[i]);
    CHECK(mesh_context_destroy(ctx));
    free(a);
}

static int validated_scale(void)
{
    const unsigned ids[] = {84, 87, 96, 97, 98}, maxima[] = {256, 32, 64, 16, 64};
    const size_t extended = (size_t)(UINT64_C(1) << 44);
    for (size_t i = 0; i < sizeof ids / sizeof *ids; ++i)
        for (unsigned v = 0; v <= 1; ++v)
            for (unsigned n = 1; n <= maxima[i]; n *= 2)
                for (unsigned pass = 0; pass <= 1; ++pass)
                    scale_case(ids[i], n, v, pass ? (extended ? extended : SIZE_MAX) : 100000000);
    return 0;
}
