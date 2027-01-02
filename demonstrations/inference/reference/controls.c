/* A common cause, two paths and a ternary output form a diamond.
 * The two independent path faults apply only when the supply is up. */
#include "check.h"
#include <string.h>

static void redundant(unsigned fault)
{
    start(4, true);
    job.arity[3] = 3;
    job.input.bag_count = 2;
    job.bags[0] = (MeshInferenceBag){0, 3, job.pos};
    job.bags[1] = (MeshInferenceBag){0, 3, job.pos + 1};
    const uint32_t root[] = {3, 1}, a[] = {4-fault, fault, 0, 4}, b[] = {1, 1, 0, 2};
    const uint32_t status[] = {1,0,0, 0,1,0, 0,1,0, 0,0,1};
    factor(0, 1, job.pos, root, 4);
    factor(0, 2, job.pos, a, 4);
    factor(0, 2, (size_t[]){0,2}, b, 2);
    const size_t first = job.used;
    factor(1, 3, job.pos + 1, status, 1);
    job.scores[first+11] = 1;

    /* Independently enumerate the three latent states and derive
     * the status, without indexing the factor or using a bag order. */
    unsigned counts[12] = {0};
    for (unsigned r = 0; r < 2; ++r)
        for (unsigned x = 0; x < 2; ++x)
            for (unsigned y = 0; y < 2; ++y) {
                const unsigned paths = r ? (x && y ? 8 : 0) : 3 * (x ? fault : 4-fault);
                counts[3*(2*x+y)+x+y] += paths;
            }
    char expected[64], values[12][64];
    MeshValue *m = prepare(12);
    total(m, "1");
    marginal(m, 1, 12, values);
    for (size_t i = 0; i < 12; ++i) {
        fraction(expected, counts[i], 32);
        REQUIRE(!strcmp(values[i], expected));
    }
    statistic(m, "1", expected, expected);
    mesh_value_release(m);
    observe(3, 1, 2);
    graph_sum(expected);
    /* Enumerate the two values of A with S53. Scopes keep A, while
     * both residual bags omit that coordinate. */
    job.bags[0] = (MeshInferenceBag){0, 2, (size_t[]){0,2}};
    job.bags[1] = (MeshInferenceBag){0, 2, job.pos + 2};
    job.input.cutset_count = 1;
    job.input.cutset = job.pos + 1;
    REQUIRE(cutset(32) == units(expected, 32));
    REQUIRE(!strcmp(expected, fault == 2 ? "7/16" : "11/32"));
    printf("diamond ok states=24 path-A=%u/4 outage=%s\n", fault, expected);
}

/* A growing clique on the first k axes. All other binary axes have
 * unit weight. Each pair forbids 11, leaving at most one set bit. */
static void width(size_t k)
{
    start(10, false);
    job.input.bag_count = 11 - k;
    job.bags[0] = (MeshInferenceBag){0, k, job.pos};
    for (size_t i = k; i < 10; ++i)
        job.bags[1+i-k] = (MeshInferenceBag){0, 1, job.pos + i};
    const uint32_t edge[] = {1,1,1,0};
    for (size_t i = 0; i < k; ++i)
        for (size_t j = i+1; j < k; ++j)
            factor(0, 2, (size_t[]){i,j}, edge, 1);
    MeshValue *m = prepare((size_t)1 << k);
    char expected[64];
    fraction(expected, (k+1) << (10-k), 1);
    total(m, expected);
    mesh_value_release(m);
    printf("width ok axes=10 largest=%zu mass=%s\n", (size_t)1 << k, expected);
}

static void reject(void)
{
    /* Each factor fits, but axis 0 disappears between bags 0 and 2. */
    start(4, false);
    job.input.bag_count = 3;
    job.bags[0] = (MeshInferenceBag){0, 2, job.pos};
    job.bags[1] = (MeshInferenceBag){0, 2, job.pos + 1};
    job.bags[2] = (MeshInferenceBag){1, 2, (size_t[]){0,3}};
    const uint32_t prior[] = {1,1};
    factor(0, 1, job.pos, prior, 2);
    MeshValue *tree = NULL;
    REQUIRE(mesh_value_import(ctx, "inference.tree@1", &job.input, sizeof job.input, &tree)
            == MESH_INVALID && !tree);
    job.bags[2].parent = 0;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_terms = 3;
    MeshContext *small = NULL;
    REQUIRE(mesh_context_create(&cfg, &small) == MESH_OK);
    REQUIRE(mesh_value_import(small, "inference.input@1", &job.input, sizeof job.input, &tree)
            == MESH_BUDGET && !tree);
    REQUIRE(mesh_context_destroy(small) == MESH_OK);
    MeshValue *m = prepare(4);
    total(m, "8");
    mesh_value_release(m);
    puts("controls ok disconnected=invalid terms=budget restored=8");
}

/* Two assignments tie at maximum weight on a non-dyadic table.
 * Keep the first coordinate tuple and compare all six exact readings. */
static void tie(void)
{
    start(2, true);
    job.arity[1] = 3;
    job.input.bag_count = 1;
    job.bags[0] = (MeshInferenceBag){0, 2, job.pos};
    const uint32_t weights[] = {1,4,2,4,1,1};
    factor(0, 2, job.pos, weights, 13);
    for (size_t i = 0; i < 6; ++i)
        job.scores[i] = i < 3 ? -2 : 1;
    MeshValue *m = prepare(6);
    total(m, "1");
    char row[6][64], expected[64];
    marginal(m, 0, 6, row);
    size_t best = 0;
    for (size_t i = 0; i < 6; ++i) {
        fraction(expected, weights[i], 13);
        REQUIRE(!strcmp(row[i], expected));
        if (job.num[i] > job.num[best])
            best = i;
    }
    REQUIRE(best == 1 && !strcmp(row[best], "4/13"));
    statistic(m, "1", "-8/13", "-8/13");
    mesh_value_release(m);
    /* Soft evidence is a likelihood, so the new mass can exceed one.
     * The two first-axis masses become 5/13 and 13/13 respectively. */
    factor(0, 1, job.pos + 1, (uint32_t[]){3,0,1}, 1);
    m = prepare(6);
    total(m, "18/13");
    statistic(m, "18/13", "3/13", "1/6");
    mesh_value_release(m);
    puts("tie ok axes=2x3 mpe=01 mass=4/13 signed=-8/13 soft=1/6");
}

void other_cases(void)
{
    tie();
    redundant(2);
    redundant(1);
    for (size_t k = 2; k <= 10; k += 2)
        width(k);
    reject();
}
