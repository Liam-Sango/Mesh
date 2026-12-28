#include "dense_poly_cases.h"
#include <mesh/formats/process.h>

#define WEIGHT "S93.tree.weight.v1"
#define BEST "S93.tree.best.v1"
#define WITNESS "S93.tree.witness.v1"

static const MeshAttr two = {"states", MESH_ATTR_U64, {.u64 = 2}};
static const MeshAttr one = {"states", MESH_ATTR_U64, {.u64 = 1}};

/* Direct product for ((A,B),(B,A)) in postorder. */
static int score(const int *a, const int *x)
{
    const int *binary = a + 9;
    return a[x[6]] * a[3+x[0]] * a[6+x[1]] * a[6+x[3]] * a[3+x[4]] *
           binary[4*x[0]+2*x[1]+x[2]] * binary[4*x[3]+2*x[4]+x[5]] *
           binary[4*x[2]+2*x[5]+x[6]];
}

static void exhaustive(MeshContext *ctx)
{
    MeshValue *tree = coordinates(ctx, 7, (int[]){0,1,2,1,0,2,2}, NULL);
    for (int seed = 0; seed < 16; ++seed) {
        int a[17] = {0};
        for (int i = 0; i < 17; ++i)
            a[i] = seed ? ((i * i + seed * (i + 1)) % 13) % 7 - 3 : 0;
        a[2] = a[5] = 0;
        a[8] = 2;
        MeshValue *automaton = coordinates(ctx, 17, a, NULL);
        int sum = 0, best = 0, x[7];
        for (unsigned run = 0; run < 128; ++run) {
            for (size_t i = 0; i < 7; ++i)
                x[i] = (int)((run >> i) & 1u);
            const int value = score(a, x);
            sum += value;
            if (!run || value > best)
                best = value;
        }
        char text[32];
        snprintf(text, sizeof text, "%d", sum);
        expect_scalar(ctx, invoke(ctx, WEIGHT, "tree.weight", automaton, tree, &two, MESH_OK), text);
        snprintf(text, sizeof text, "%d", best);
        expect_scalar(ctx, invoke(ctx, BEST, "tree.best", automaton, tree, &two, MESH_OK), text);
        MeshValue *w = invoke(ctx, WITNESS, "tree.witness", automaton, tree, &two, MESH_OK);
        for (size_t i = 0; i < 7; ++i) {
            MeshValue *q = entry(ctx, w, i);
            int64_t state;
            assert(mesh_value_get_i64(ctx, q, &state) == MESH_OK);
            assert(state == 0 || state == 1);
            if (!seed)
                assert(state == 0);
            x[i] = (int)state;
            mesh_value_release(q);
        }
        assert(score(a, x) == best);
        mesh_value_release(w);
        mesh_value_release(automaton);
    }
    mesh_value_release(tree);
}

static void unary(MeshContext *ctx)
{
    const uint32_t nums[] = {1,3,2,1, 3,2,1,1, 1,3,1,2}, den = 4, unit = 1;
    MeshNumberInput weights[12] = {0}, data[15] = {0};
    for (size_t i = 0; i < 12; ++i)
        weights[i] = (MeshNumberInput){.numerator = {1,1,nums+i}, .denominator = {1,1,&den}};
    const MeshWeightedAutomatonInput dfa = {MESH_DOMAIN_Q, 2, 2, weights, weights+2, weights+4};
    MeshValue *v = NULL, *a = NULL;
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &dfa, sizeof dfa, &v) == MESH_OK);
    data[0] = weights[2];
    data[1] = weights[3];
    data[3] = weights[0];
    data[4] = weights[1];
    data[5].numerator = data[10].numerator = (MeshIntegerInput){1,1,&unit};
    memcpy(data+6, weights+4, 4*sizeof *weights);
    memcpy(data+11, weights+8, 4*sizeof *weights);
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 15, NULL, data};
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &a) == MESH_OK);
    for (size_t k = 0; k < 8; ++k) {
        uint64_t word[] = {k&1, (k>>1)&1, k>>2};
        const MeshAttr letters = {"word", MESH_ATTR_U64_LIST, {.u64_list = {word, 3}}};
        MeshValue *q = invoke(ctx, NULL, "automata.evaluate_word", v, NULL, &letters, MESH_OK);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, q, "text/canonical", NULL, 0, &blob) == MESH_OK);
        int nodes[] = {0,1+(int)word[0],1+(int)word[1],1+(int)word[2]};
        MeshValue *tree = coordinates(ctx, 4, nodes, NULL);
        expect_scalar(ctx, invoke(ctx, WEIGHT, "tree.weight", a, tree, &two, MESH_OK), blob.data);
        mesh_value_release(tree);
        mesh_blob_release(ctx, &blob);
        mesh_value_release(q);
    }
    mesh_value_release(a);
    mesh_value_release(v);
}

static void invalid(MeshContext *ctx)
{
    int data[] = {1,1,0,2,3,1,1,2,3,4};
    MeshValue *a = coordinates(ctx, 10, data, NULL);
    const int nodes[][2] = {{0,0},{1,0},{0,2},{0,-1}};
    for (size_t i = 0; i < 4; ++i) {
        MeshValue *tree = coordinates(ctx, 2, nodes[i], NULL);
        const size_t live = mesh_context_usage(ctx).live_bytes;
        invoke(ctx, WITNESS, "tree.witness", a, tree, &two, MESH_INVALID);
        assert(mesh_context_usage(ctx).live_bytes == live);
        mesh_value_release(tree);
    }
    MeshValue *tree = coordinates(ctx, 1, nodes[0], NULL);
    invoke(ctx, WEIGHT, "tree.weight", a, tree, NULL, MESH_INVALID);
    const MeshAttr zero = {"states", MESH_ATTR_U64, {.u64 = 0}};
    invoke(ctx, BEST, "tree.best", a, tree, &zero, MESH_INVALID);
    mesh_value_release(a);
    for (size_t i = 0; i < 3; ++i) {
        data[5] = (int[]){1,-1,1000000}[i];
        a = coordinates(ctx, i ? 10 : 9, data, NULL);
        invoke(ctx, WEIGHT, "tree.weight", a, tree, &two, MESH_INVALID);
        mesh_value_release(a);
    }
    mesh_value_release(tree);
    a = coordinates(ctx, 5, data, NULL);
    tree = coordinates(ctx, 2, (int[]){0,0}, (uint64_t[]){1,0});
    invoke(ctx, BEST, "tree.best", a, tree, &two, MESH_INVALID);
    mesh_value_release(tree);
    mesh_value_release(a);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    MeshContext *ctx = NULL;
    cfg.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    exhaustive(ctx);
    unary(ctx);
    invalid(ctx);
    /* A single state allows ranks beyond the machine word width.
     * This unique run has negative weight and a multi-limb product. */
    int nodes[81] = {0};
    nodes[80] = 1;
    MeshValue *tree = coordinates(ctx, 81, nodes, NULL);
    MeshValue *a = coordinates(ctx, 5, (int[]){-1,0,2,80,1}, NULL);
    expect_scalar(ctx, invoke(ctx, BEST, "tree.best", a, tree, &one, MESH_OK),
                  "-1208925819614629174706176");
    MeshValue *w = invoke(ctx, WITNESS, "tree.witness", a, tree, &one, MESH_OK);
    expect_scalar(ctx, entry(ctx, w, 80), "0");
    mesh_value_release(w);
    mesh_value_release(tree);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    cfg.budget.work_units = 10000;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    a = coordinates(ctx, 5, (int[]){1,1,0,1,1}, NULL);
    tree = coordinates(ctx, 1, nodes, NULL);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    invoke(ctx, WEIGHT, "tree.weight", a, tree, &two, MESH_BUDGET);
    assert(mesh_context_usage(ctx).live_bytes == live);
    mesh_value_release(tree);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " WEIGHT " inputs=4,4 domain=4 case=all-runs-and-unary-words checks=24");
    puts("registration_oracle " BEST " inputs=4,4 domain=4 case=signed-products checks=17");
    puts("registration_oracle " WITNESS " inputs=4,4 domain=4 case=rescored-assignment checks=17");
    return 0;
}
