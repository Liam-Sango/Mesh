#include <mesh/formats/moments.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define FACT "S65.population.factorial.v1"
#define RAW "S65.population.ordinary.v1"
#define ALL "S65.population.moments.v1"
#define APPLY "S91.moments.apply.v1"
#define GET "S91.moments.get.v1"

static MeshValue *call(MeshContext *ctx, const char *pin, const MeshAttr *a,
                       const MeshValue *x, const MeshValue *y, MeshApiStatus expected)
{
    const MeshValue *inputs[] = {x, y};
    char operation[64];
    snprintf(operation, sizeof operation, "%.*s", (int)strlen(pin) - 7, pin + 4);
    const MeshRequest req = {operation, a, a ? 1 : 0};
    MeshValue *out = NULL;
    MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, inputs, y ? 2 : 1, NULL, &out);
    if (s != expected)
        fprintf(stderr, "%s: %s\n", pin, mesh_status_string(s));
    assert(s == expected && (out != NULL) == (s == MESH_OK));
    return out;
}

static void check_text(MeshContext *ctx, MeshValue *v, const char *expected)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &blob) == MESH_OK);
    if (strcmp(expected, blob.data))
        fprintf(stderr, "Expected %s, got %s\n", expected, (char *)blob.data);
    assert(!strcmp(expected, blob.data));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(v);
}

static void check(MeshContext *ctx, MeshValue *v, int num, int den)
{
    int a = num < 0 ? -num : num, b = den;
    while (b) {
        int r = a % b;
        a = b;
        b = r;
    }
    char text[64];
    if (den == a)
        snprintf(text, sizeof text, "%d", num / a);
    else
        snprintf(text, sizeof text, "%d/%d", num / a, den / a);
    check_text(ctx, v, text);
}

static int power(int x, size_t k, bool falling)
{
    int value = 1;
    while (k--) {
        value *= x;
        x -= falling;
    }
    return value;
}

/* Enumerate labelled samples from two red and three blue objects.
 * A third, empty category catches impossible per-category orders. */
static void samples(MeshContext *ctx)
{
    const uint64_t sizes[] = {2, 3, 0};
    MeshPopulationInput model = {3, 0, sizes};
    MeshAttr degree = {.key = "order", .kind = MESH_ATTR_U64, .as.u64 = 3};
    uint64_t orders[3];
    MeshAttr attr = {.key = "orders", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {orders, 3}};
    size_t checks = 0;
    for (; model.sample <= 5; ++model.sample) {
        MeshValue *p = NULL;
        assert(mesh_value_import(ctx, "population@1", &model, sizeof model, &p) == MESH_OK);
        MeshValue *m = call(ctx, ALL, &degree, p, NULL, MESH_OK);
        for (size_t a = 0; a <= 3; ++a)
            for (size_t b = 0; a + b <= 3; ++b)
                for (size_t c = 0; a + b + c <= 3; ++c) {
                    orders[0] = a;
                    orders[1] = b;
                    orders[2] = c;
                    int count = 0, raw = 0, falling = 0;
                    for (unsigned mask = 0; mask < 32; ++mask) {
                        int x = 0, y = 0;
                        for (unsigned j = 0; j < 5; ++j)
                            if (mask & (1u << j))
                                j < 2 ? ++x : ++y;
                        if ((size_t)(x + y) != model.sample)
                            continue;
                        ++count;
                        if (!c) {
                            raw += power(x, a, false) * power(y, b, false);
                            falling += power(x, a, true) * power(y, b, true);
                        }
                    }
                    check(ctx, call(ctx, FACT, &attr, p, NULL, MESH_OK), falling, count);
                    check(ctx, call(ctx, RAW, &attr, p, NULL, MESH_OK), raw, count);
                    check(ctx, call(ctx, GET, &attr, m, NULL, MESH_OK), raw, count);
                    ++checks;
                }
        orders[0] = 6;
        call(ctx, FACT, &attr, p, NULL, MESH_INVALID);
        call(ctx, RAW, &attr, p, NULL, MESH_INVALID);
        call(ctx, GET, &attr, m, NULL, MESH_INVALID);
        mesh_value_release(m);
        mesh_value_release(p);
    }
    MeshValue *p = NULL;
    assert(mesh_value_import(ctx, "population@1", &model, sizeof model, &p) == MESH_INVALID);
    int nat = MESH_DOMAIN_NAT, q = MESH_DOMAIN_Q;
    printf("registration_oracle " FACT " inputs=%d domain=%d case=labelled-samples checks=%zu\n", nat, q, checks);
    printf("registration_oracle " RAW " inputs=%d domain=%d case=ordinary-powers checks=%zu\n", nat, q, checks);
    printf("registration_oracle " ALL " inputs=%d domain=%d case=full-basis checks=%zu\n", nat, q, checks);
}

static MeshNumberInput fraction(int sign, unsigned denominator)
{
    static const uint32_t digits[] = {0, 1, 2, 3, 4};
    MeshNumberInput n = {0};
    if (sign)
        n.numerator = (MeshIntegerInput){sign, 1, digits + 1};
    n.denominator = (MeshIntegerInput){1, 1, digits + denominator};
    return n;
}

/* Push all four points through two signed rational affine updates.
 * Coordinates are tracked as integer multiples of 1/2^step. */
static void affine(MeshContext *ctx)
{
    MeshNumberInput one = fraction(1, 1), half = fraction(1, 2);
    MeshNumberInput local[] = {one, half, half, half, one, half, half, half};
    MeshNumberInput joint[] = {one, half, half, half, fraction(1, 4), half,
                               half, fraction(1, 4), fraction(1, 4), half};
    MeshNumberInput matrix[] = {one, one, fraction(-1, 2), fraction(0, 1)};
    MeshNumberInput offset[] = {fraction(-1, 1), half};
    MeshMomentTransferInput t = {2, 3, matrix, offset};
    MeshValue *transfer = NULL;
    assert(mesh_value_import(ctx, "moments.transfer@1", &t, sizeof t, &transfer) == MESH_OK);
    size_t checks = 0;
    for (int mode = 0; mode <= 1; ++mode) {
        MeshMomentsInput input = {2, 3, mode ? 8u : 10u, mode ? local : joint, mode != 0};
        MeshValue *v = NULL;
        assert(mesh_value_import(ctx, "moments.raw@1", &input, sizeof input, &v) == MESH_OK);
        int x[] = {0, 0, 1, 1}, y[] = {0, 1, 0, 1}, den = 1;
        for (int step = 0; step <= 2; ++step) {
            if (step) {
                MeshValue *next = call(ctx, APPLY, NULL, v, transfer, MESH_OK);
                mesh_value_release(v);
                v = next;
                for (size_t i = 0; i < 4; ++i) {
                    int old = x[i];
                    x[i] = 2 * (old + y[i] - den);
                    y[i] = den - old;
                }
                den *= 2;
            }
            for (size_t a = 0; a <= 3; ++a)
                for (size_t b = 0; a + b <= 3; ++b) {
                    uint64_t orders[] = {a, b};
                    MeshAttr attr = {.key = "orders", .kind = MESH_ATTR_U64_LIST,
                                     .as.u64_list = {orders, 2}};
                    int total = 0;
                    for (size_t i = 0; i < 4; ++i)
                        total += power(x[i], a, false) * power(y[i], b, false);
                    check(ctx, call(ctx, GET, &attr, v, NULL, MESH_OK), total,
                          4 * power(den, a + b, false));
                    ++checks;
                }
        }
        mesh_value_release(v);
    }
    mesh_value_release(transfer);
    local[4] = half;
    MeshMomentsInput bad = {2, 3, 8, local, true};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "moments.raw@1", &bad, sizeof bad, &v) == MESH_INVALID);
    bad.order = SIZE_MAX;
    assert(mesh_value_import(ctx, "moments.raw@1", &bad, sizeof bad, &v) == MESH_BUDGET);
    int q = MESH_DOMAIN_Q;
    printf("registration_oracle " GET " inputs=%d domain=%d case=mixed-index checks=%zu\n", q, q, checks);
    printf("registration_oracle " APPLY " inputs=%d,%d domain=%d case=point-pushforward checks=40\n", q, q, q);
}

static void replay(MeshContext *ctx)
{
    const uint64_t sizes[] = {2, 1};
    MeshPopulationInput model = {2, 1, sizes};
    MeshNumberInput one = fraction(1, 1), zero = fraction(0, 1);
    MeshNumberInput matrix[] = {one, one, one, zero}, offset[] = {zero, zero};
    MeshMomentTransferInput t = {2, 2, matrix, offset};
    MeshValue *p = NULL, *transfer = NULL;
    assert(mesh_value_import(ctx, "population@1", &model, sizeof model, &p) == MESH_OK);
    assert(mesh_value_import(ctx, "moments.transfer@1", &t, sizeof t, &transfer) == MESH_OK);
    const MeshValue *inputs[] = {p, transfer};
    MeshGraph *g = NULL;
    MeshNodeId nodes[2];
    assert(mesh_graph_create(ctx, &g) == MESH_OK);
    assert(mesh_graph_input(g, 0, nodes) == MESH_OK);
    assert(mesh_graph_input(g, 1, nodes + 1) == MESH_OK);
    MeshAttr degree = {.key = "order", .kind = MESH_ATTR_U64, .as.u64 = 2};
    uint64_t orders[] = {1, 1};
    MeshAttr attr = {.key = "orders", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {orders, 2}};
    const MeshRequest init = {"population.moments", &degree, 1};
    const MeshRequest update = {"moments.apply", NULL, 0}, get = {"moments.get", &attr, 1};
    assert(mesh_graph_add(g, &init, nodes, 1, nodes) == MESH_OK);
    for (int i = 0; i < 2; ++i)
        assert(mesh_graph_add(g, &update, nodes, 2, nodes) == MESH_OK);
    assert(mesh_graph_add(g, &get, nodes, 1, nodes) == MESH_OK);
    assert(mesh_graph_set_outputs(g, nodes, 1) == MESH_OK);
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, g, inputs, 2, NULL, &plan) == MESH_OK);
    mesh_graph_release(g);
    const uint64_t swapped[] = {1, 2};
    model.sizes = swapped;
    MeshValue *other = NULL;
    assert(mesh_value_import(ctx, "population@1", &model, sizeof model, &other) == MESH_OK);
    for (int i = 0; i < 3; ++i) {
        inputs[0] = i == 1 ? other : p;
        MeshValue *out = NULL;
        assert(mesh_plan_run(ctx, plan, inputs, 2, &out, 1) == MESH_OK);
        /* (X,Y) -> (1,X) -> (1+X,1). */
        check(ctx, out, i == 1 ? 4 : 5, 3);
    }
    mesh_value_release(other);
    mesh_plan_release(plan);
    mesh_value_release(p);
    mesh_value_release(transfer);
}

static void boundaries(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.max_terms = 16;
    config.budget.max_coefficient_bits = 32;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    const uint64_t sizes[] = {0, 0};
    MeshPopulationInput model = {2, 0, sizes};
    MeshValue *p = NULL, *t = NULL;
    assert(mesh_value_import(ctx, "population@1", &model, sizeof model, &p) == MESH_OK);
    uint64_t orders[] = {0, 0};
    MeshAttr attr = {.key = "orders", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {orders, 2}};
    check(ctx, call(ctx, FACT, &attr, p, NULL, MESH_OK), 1, 1);
    check(ctx, call(ctx, RAW, &attr, p, NULL, MESH_OK), 1, 1);
    MeshAttr degree = {.key = "order", .kind = MESH_ATTR_U64, .as.u64 = 0};
    MeshValue *m = call(ctx, ALL, &degree, p, NULL, MESH_OK);
    MeshNumberInput one = fraction(1, 1), zero = fraction(0, 1);
    MeshNumberInput matrix[] = {one, zero, zero, one}, offset[] = {zero, zero};
    MeshMomentTransferInput transfer = {2, 1, matrix, offset};
    assert(mesh_value_import(ctx, "moments.transfer@1", &transfer, sizeof transfer, &t) == MESH_OK);
    call(ctx, APPLY, NULL, m, t, MESH_INVALID);
    mesh_value_release(t);
    mesh_value_release(m);
    mesh_value_release(p);
    size_t before = mesh_context_usage(ctx).live_bytes;
    transfer.order = 2;
    t = NULL;
    assert(mesh_value_import(ctx, "moments.transfer@1", &transfer, sizeof transfer, &t) == MESH_BUDGET);
    transfer.dimensions = 1;
    const uint32_t big = 1u << 20;
    matrix[0].numerator.limbs = &big;
    assert(mesh_value_import(ctx, "moments.transfer@1", &transfer, sizeof transfer, &t) == MESH_BUDGET);
    assert(!t && mesh_context_usage(ctx).live_bytes == before);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void wide(MeshContext *ctx)
{
    /* Independently of population size limits, test a 2^80 transfer
     * coefficient followed by a second application, producing 2^160. */
    const uint32_t limbs[] = {0, 256};
    MeshNumberInput matrix = {.numerator = {1, 2, limbs}}, zero = {0};
    MeshMomentTransferInput transfer = {1, 2, &matrix, &zero};
    MeshNumberInput one = fraction(1, 1), joint[] = {one, one, one};
    MeshMomentsInput model_x = {1, 2, 3, joint, false};
    MeshValue *x = NULL, *t = NULL;
    assert(mesh_value_import(ctx, "moments.raw@1", &model_x, sizeof model_x, &x) == MESH_OK);
    assert(mesh_value_import(ctx, "moments.transfer@1", &transfer, sizeof transfer, &t) == MESH_OK);
    MeshValue *y = call(ctx, APPLY, NULL, x, t, MESH_OK);
    MeshValue *z = call(ctx, APPLY, NULL, y, t, MESH_OK);
    uint64_t order = 2;
    MeshAttr attr = {.key = "orders", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&order, 1}};
    check_text(ctx, call(ctx, GET, &attr, z, NULL, MESH_OK),
               "1461501637330902918203684832716283019655932542976");
    mesh_value_release(z);
    mesh_value_release(y);
    mesh_value_release(x);
    mesh_value_release(t);
    if (SIZE_MAX < (UINT64_C(1) << 40))
        return;
    const uint64_t size = UINT64_C(1) << 40;
    MeshPopulationInput model = {1, size, &size};
    MeshValue *p = NULL;
    assert(mesh_value_import(ctx, "population@1", &model, sizeof model, &p) == MESH_OK);
    check_text(ctx, call(ctx, RAW, &attr, p, NULL, MESH_OK), "1208925819614629174706176");
    check_text(ctx, call(ctx, FACT, &attr, p, NULL, MESH_OK), "1208925819613529663078400");
    mesh_value_release(p);
}

int main(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    size_t before = mesh_context_usage(ctx).live_bytes;
    /* The registration harness fails each allocation on the first import
     * per selector. Start with the wide transfer so building its quadratic
     * row allocates limbs after partially populating the expansion. */
    wide(ctx);
    samples(ctx);
    affine(ctx);
    replay(ctx);
    boundaries();
    assert(mesh_context_usage(ctx).live_bytes == before);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return 0;
}
