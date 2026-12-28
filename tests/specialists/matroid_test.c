/* Compare against subset enumeration using reachability and Gram determinants. */
#include "dense_poly_cases.h"
#include <limits.h>

#define GI "S95.matroid.graphic_independent.v1"
#define GB "S95.matroid.graphic_basis.v1"
#define LI "S95.matroid.linear_independent.v1"
#define LB "S95.matroid.linear_basis.v1"

static const char *const pins[] = {GI, GB, LI, LB};
static const char *const names[] = {"matroid.graphic_independent", "matroid.graphic_basis",
                                   "matroid.linear_independent", "matroid.linear_basis"};
static const int graph[] = {6, 0,1, 1,2, 2,0, 1,0, 2,2, 2,3};
static const int matrix[] = {0,2,3, 1,0,1, 1,2,4, 0,4,6, 0,0,0, 3,2,1};

static unsigned solve(MeshContext *ctx, unsigned mode, MeshValue *a, MeshValue *w,
                      unsigned m, uint64_t rank, MeshApiStatus status)
{
    const MeshAttr attr = {"rank", MESH_ATTR_U64, {.u64 = rank}};
    const size_t before = mesh_context_usage(ctx).live_bytes;
    MeshValue *v = invoke(ctx, pins[mode], names[mode], a, w, &attr, status);
    unsigned mask = 0;
    if (v) {
        for (unsigned i = 0; i < m; ++i) {
            MeshValue *cell = entry(ctx, v, i);
            int64_t bit;
            assert(mesh_value_get_i64(ctx, cell, &bit) == MESH_OK && (bit == 0 || bit == 1));
            mask |= (unsigned)bit << i;
            expect_scalar(ctx, cell, bit ? "1" : "0");
        }
        mesh_value_release(v);
    }
    assert(mesh_context_usage(ctx).live_bytes == before);
    return mask;
}

static bool acyclic(unsigned mask)
{
    bool connected[6][6] = {0};
    for (int i = 0; i < 6; ++i)
        connected[i][i] = true;
    for (int i = 0; i < 6; ++i) {
        if (!(mask & (1u << i)))
            continue;
        int a = graph[2*i+1], b = graph[2*i+2];
        if (connected[a][b])
            return false;
        connected[a][b] = connected[b][a] = true;
        for (int k = 0; k < 6; ++k)
            for (int u = 0; u < 6; ++u)
                for (int v = 0; v < 6; ++v)
                    connected[u][v] |= connected[u][k] && connected[k][v];
    }
    return true;
}

static bool full_rank(unsigned mask)
{
    int indices[3], count = 0;
    for (int i = 0; i < 6; ++i)
        if (mask & (1u << i)) {
            if (count == 3)
                return false;
            indices[count++] = i;
        }
    int g[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    for (int i = 0; i < count; ++i)
        for (int j = 0; j < count; ++j) {
            int dot = 0;
            for (int k = 0; k < 3; ++k)
                dot += matrix[3*indices[i]+k] * matrix[3*indices[j]+k];
            g[i][j] = dot;
        }
    return g[0][0]*(g[1][1]*g[2][2]-g[1][2]*g[2][1])
         - g[0][1]*(g[1][0]*g[2][2]-g[1][2]*g[2][0])
         + g[0][2]*(g[1][0]*g[2][1]-g[1][1]*g[2][0]) > 0;
}

static void exhaustive(MeshContext *ctx, unsigned mode)
{
    MeshValue *a = mode < 2 ? coordinates(ctx, 13, graph, NULL) : coordinates(ctx, 18, matrix, NULL);
    for (unsigned seed = 0; seed < 67; ++seed) {
        int costs[6];
        for (int i = 0; i < 6; ++i)
            costs[i] = seed < 3 ? (int)seed - 1 : (seed & (1u << i)) ? i + 1 : -i - 1;
        MeshValue *w = coordinates(ctx, 6, costs, NULL);
        unsigned chosen = solve(ctx, mode, a, w, 6, 3, MESH_OK);
        int best = INT_MIN, actual = INT_MIN;
        for (unsigned mask = 0; mask < 64; ++mask) {
            if (!(mode < 2 ? acyclic(mask) : full_rank(mask)))
                continue;
            int count = 0, value = 0;
            for (int i = 0; i < 6; ++i)
                if (mask & (1u << i)) {
                    ++count;
                    value += costs[i];
                }
            if ((mode & 1) && count != 3)
                continue;
            if (value > best)
                best = value;
            if (mask == chosen)
                actual = value;
        }
        assert(actual == best);
        if (seed < 3)
            assert(chosen == (!(mode & 1) && !seed ? 0u : 35u));
        if (!seed) {
            solve(ctx, mode, a, w, 6, 2, MESH_GUARANTEE);
            solve(ctx, mode, a, w, 6, 4, mode < 2 ? MESH_GUARANTEE : MESH_INVALID);
            solve(ctx, mode, a, w, 6, UINT64_MAX, MESH_INVALID);
            invoke(ctx, pins[mode], names[mode], a, w, NULL, MESH_INVALID);
        }
        mesh_value_release(w);
    }
    mesh_value_release(a);
}

static void fractions(MeshContext *ctx)
{
    const uint32_t huge[] = {1,0,1}, one = 1, two = 2;
    const MeshNumberInput small = {.numerator={1,1,&one}, .denominator={1,3,huge}};
    const MeshNumberInput large = {.numerator={1,1,&two}, .denominator={1,3,huge}};
    const MeshNumberInput columns[] = {small,large, large,{.numerator={0}}, small,large};
    const MeshNumberInput weights[] = {small,{.numerator={0}},large};
    const MeshNumericVectorInput data = {MESH_DOMAIN_Q, 6, NULL, columns};
    const MeshNumericVectorInput cost = {MESH_DOMAIN_Q, 3, NULL, weights};
    MeshValue *a = NULL, *w = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &data, sizeof data, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "vector.number@1", &cost, sizeof cost, &w) == MESH_OK);
    assert(solve(ctx, 2, a, w, 3, 2, MESH_OK) == 6);
    assert(solve(ctx, 3, a, w, 3, 2, MESH_OK) == 6);
    mesh_value_release(a);
    mesh_value_release(w);
}

int main(void)
{
    MeshContext *ctx = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    for (unsigned mode = 0; mode < 4; ++mode)
        exhaustive(ctx, mode);
    fractions(ctx);
    MeshValue *w = coordinates(ctx, 2, (int[]){1,-1}, NULL);
    const int bad[][5] = {{2,0,1,0,2}, {2,0,1,-1,1}, {-1,0,1,0,1}};
    for (size_t i = 0; i < 3; ++i) {
        MeshValue *a = coordinates(ctx, 5, bad[i], NULL);
        solve(ctx, 0, a, w, 2, 1, MESH_INVALID);
        solve(ctx, 2, a, w, 2, 1, MESH_INVALID);
        mesh_value_release(a);
    }
    MeshValue *a = coordinates(ctx, 2, (int[]){0,0}, NULL);
    solve(ctx, 0, a, w, 2, 1, MESH_INVALID);
    assert(!solve(ctx, 3, a, w, 2, 0, MESH_OK));
    solve(ctx, 2, a, w, 2, 1, MESH_GUARANTEE);
    mesh_value_release(w);
    w = coordinates(ctx, 2, (int[]){1,1}, (uint64_t[]){1,0});
    solve(ctx, 2, a, w, 2, 0, MESH_INVALID);
    mesh_value_release(w);
    mesh_value_release(a);
    w = coordinates(ctx, 0, NULL, NULL);
    a = coordinates(ctx, 1, (int[]){0}, NULL);
    solve(ctx, 0, a, w, 0, 0, MESH_OK);
    solve(ctx, 3, w, w, 0, 0, MESH_OK);
    mesh_value_release(a);
    mesh_value_release(w);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " GI " inputs=4,4 domain=4 case=exhaustive-forests checks=67");
    puts("registration_oracle " GB " inputs=4,4 domain=4 case=spanning-forests checks=67");
    puts("registration_oracle " LI " inputs=4,4 domain=4 case=gram-minors checks=68");
    puts("registration_oracle " LB " inputs=4,4 domain=4 case=column-bases checks=68");
    return 0;
}
