#include "dense_poly_cases.h"

#define PIN(name) "S92.parse." #name ".v1"
#define PARSE(name) PIN(name), "parse." #name

static const MeshAttr symbols = {"nonterminals", MESH_ATTR_U64, {.u64 = 1}};

static void integer(MeshContext *ctx, MeshValue *v, int expected)
{
    int64_t value = 0;
    assert(mesh_value_get_i64(ctx, v, &value) == MESH_OK);
    assert(value == expected);
    mesh_value_release(v);
}

/* Exhaust all preorder production strings, even malformed ones. The
 * grammar S -> SS | a | a has two distinct choices per leaf. */
static void forest(MeshContext *ctx, size_t n)
{
    const int weight[] = {2, -1, 3};
    const int data[] = {0,2,0,0,2, 0,1,7,0,-1, 0,1,7,0,3};
    const size_t nodes = 2*n-1;
    size_t limit = 1;
    for (size_t i = 0; i < nodes; ++i)
        limit *= 3;
    int count = 0, total = 0, minimum = 100, derivatives[3] = {0};
    for (size_t code = 0; code < limit; ++code) {
        size_t rows[7], slots = 1, j = 0, rest = code;
        int product = 1, cost = 0;
        while (slots && j < nodes) {
            size_t r = rest % 3;
            rest /= 3;
            rows[j++] = r;
            slots = slots - 1 + (r ? 0 : 2);
            product *= weight[r];
            cost += weight[r];
        }
        if (slots || j != nodes)
            continue;
        ++count;
        total += product;
        if (cost < minimum)
            minimum = cost;
        for (size_t k = 0; k < nodes; ++k) {
            int partial = 1;
            for (size_t i = 0; i < nodes; ++i)
                if (i != k)
                    partial *= weight[rows[i]];
            derivatives[rows[k]] += partial;
        }
    }

    MeshValue *g = coordinates(ctx, 15, data, NULL);
    MeshValue *w = coordinates(ctx, n, (int[]){7,7,7,7}, NULL);
    integer(ctx, invoke(ctx, PARSE(count), g, w, &symbols, MESH_OK), count);
    integer(ctx, invoke(ctx, PARSE(inside), g, w, &symbols, MESH_OK), total);
    integer(ctx, invoke(ctx, PARSE(feasible), g, w, &symbols, MESH_OK), 1);
    integer(ctx, invoke(ctx, PARSE(minimum), g, w, &symbols, MESH_OK), minimum);
    MeshValue *v = invoke(ctx, PARSE(gradient), g, w, &symbols, MESH_OK);
    for (size_t i = 0; i < 3; ++i)
        integer(ctx, entry(ctx, v, i), derivatives[i]);
    mesh_value_release(v);
    v = invoke(ctx, PARSE(traceback), g, w, &symbols, MESH_OK);
    /* The earliest split gives a right comb with the cheaper leaf. */
    for (size_t i = 0; i < nodes; ++i)
        integer(ctx, entry(ctx, v, i), i % 2 || i + 1 == nodes);
    mesh_value_release(v);
    mesh_value_release(w);
    mesh_value_release(g);
}

static void cancellation(MeshContext *ctx)
{
    /* S -> A B, A -> a | a, B -> b. Total = (1/2)(1-1)(-2). */
    const MeshAttr three = {"nonterminals", MESH_ATTR_U64, {.u64 = 3}};
    const uint32_t one = 1, two = 2;
    const int rows[] = {0,2,1,2,1, 1,1,0,0,1, 1,1,0,0,-1, 2,1,1,0,-2};
    MeshNumberInput data[20] = {0};
    for (size_t i = 0; i < 20; ++i)
        if (rows[i])
            data[i].numerator = (MeshIntegerInput){rows[i] < 0 ? -1 : 1, 1,
                                                   rows[i] == 2 || rows[i] == -2 ? &two : &one};
    data[4].denominator = (MeshIntegerInput){1,1,&two};
    const MeshNumericVectorInput grammar = {MESH_DOMAIN_Q, 20, NULL, data};
    MeshValue *g = NULL, *w = coordinates(ctx, 2, (int[]){0,1}, NULL);
    assert(mesh_value_import(ctx, "vector.number@1", &grammar, sizeof grammar, &g) == MESH_OK);
    integer(ctx, invoke(ctx, PARSE(inside), g, w, &three, MESH_OK), 0);
    integer(ctx, invoke(ctx, PARSE(feasible), g, w, &three, MESH_OK), 1);
    expect_scalar(ctx, invoke(ctx, PARSE(minimum), g, w, &three, MESH_OK), "-5/2");
    MeshValue *v = invoke(ctx, PARSE(gradient), g, w, &three, MESH_OK);
    for (size_t i = 0; i < 4; ++i)
        integer(ctx, entry(ctx, v, i), (int[]){0,-1,-1,0}[i]);
    mesh_value_release(v);
    v = invoke(ctx, PARSE(traceback), g, w, &three, MESH_OK);
    for (size_t i = 0; i < 3; ++i)
        integer(ctx, entry(ctx, v, i), (int[]){0,2,3}[i]);
    mesh_value_release(v);
    mesh_value_release(w);
    w = coordinates(ctx, 2, (int[]){1,0}, NULL);
    integer(ctx, invoke(ctx, PARSE(feasible), g, w, &three, MESH_OK), 0);
    integer(ctx, invoke(ctx, PARSE(count), g, w, &three, MESH_OK), 0);
    invoke(ctx, PARSE(minimum), g, w, &three, MESH_GUARANTEE);
    invoke(ctx, PARSE(traceback), g, w, &three, MESH_GUARANTEE);
    mesh_value_release(w);
    mesh_value_release(g);
}

static void wide(MeshContext *ctx)
{
    const uint32_t high[] = {0,0,1}, one = 1, two = 2, three = 3;
    MeshNumberInput data[10] = {0};
    data[1].numerator = (MeshIntegerInput){1,1,&two};
    data[6].numerator = (MeshIntegerInput){1,1,&one};
    data[9].numerator = (MeshIntegerInput){1,3,high};
    data[9].denominator = (MeshIntegerInput){1,1,&three};
    const MeshNumericVectorInput grammar = {MESH_DOMAIN_Q, 10, NULL, data};
    MeshValue *g = NULL, *w = coordinates(ctx, 2, (int[]){0,0}, NULL);
    assert(mesh_value_import(ctx, "vector.number@1", &grammar, sizeof grammar, &g) == MESH_OK);
    /* The zero-weight binary rule still has a derivative of (2^64/3)^2. */
    MeshValue *v = invoke(ctx, PARSE(gradient), g, w, &symbols, MESH_OK);
    expect_scalar(ctx, entry(ctx, v, 0), "340282366920938463463374607431768211456/9");
    integer(ctx, entry(ctx, v, 1), 0);
    mesh_value_release(v);
    mesh_value_release(g);
    data[4].numerator = (MeshIntegerInput){1,1,&one};
    assert(mesh_value_import(ctx, "vector.number@1", &grammar, sizeof grammar, &g) == MESH_OK);
    expect_scalar(ctx, invoke(ctx, NULL, "parse.inside", g, w, &symbols, MESH_OK),
                  "340282366920938463463374607431768211456/9");
    mesh_value_release(g);
    mesh_value_release(w);
}

static void malformed(MeshContext *ctx)
{
    MeshValue *w = coordinates(ctx, 1, (int[]){0}, NULL);
    const int bad[][5] = {{0,0,0,0,0}, {0,3,0,0,1}, {0,2,0,1,0},
                          {1,1,0,0,1}, {0,1,-1,0,1}, {0,1,0,1,1}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        MeshValue *g = coordinates(ctx, 5, bad[i], NULL);
        const size_t live = mesh_context_usage(ctx).live_bytes;
        invoke(ctx, PARSE(count), g, w, &symbols, MESH_INVALID);
        assert(mesh_context_usage(ctx).live_bytes == live);
        mesh_value_release(g);
    }
    MeshValue *g = coordinates(ctx, 5, (int[]){0,1,0,0,1}, (uint64_t[]){0,1,2,4,3});
    invoke(ctx, PARSE(count), g, w, &symbols, MESH_INVALID);
    invoke(ctx, PARSE(count), g, w, NULL, MESH_INVALID);
    invoke(ctx, PARSE(count), w, w, &symbols, MESH_INVALID);
    mesh_value_release(g);
    mesh_value_release(w);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    /* The harness replays the first success per pin. Include splits. */
    for (size_t n = 4; n; --n)
        forest(ctx, n);
    cancellation(ctx);
    wide(ctx);
    malformed(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    cfg.budget.work_units = 10000;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    MeshValue *g = coordinates(ctx, 5, (int[]){0,1,0,0,1}, NULL);
    MeshValue *w = coordinates(ctx, 1, (int[]){0}, NULL);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    invoke(ctx, PARSE(gradient), g, w, &symbols, MESH_BUDGET);
    assert(mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(g);
    mesh_value_release(w);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " PIN(count) " inputs=4,4 domain=4 case=ordered-trees checks=5");
    puts("registration_oracle " PIN(inside) " inputs=4,4 domain=4 case=tree-products checks=5");
    puts("registration_oracle " PIN(feasible) " inputs=4,4 domain=4 case=zero-and-absent checks=6");
    puts("registration_oracle " PIN(minimum) " inputs=4,4 domain=4 case=tree-costs checks=5");
    puts("registration_oracle " PIN(traceback) " inputs=4,4 domain=4 case=preorder-witness checks=5");
    puts("registration_oracle " PIN(gradient) " inputs=4,4 domain=4 case=marked-occurrences checks=6");
    return 0;
}
