/* VOL1 after one heat step. The total and every cell are multiples
 * of 1/64 K in [-1,1]. Consume the exported rational before applying
 * the material factor, with no binary floating-point intermediate. */
#include "checks.h"

#include <stdio.h>

static bool small(const unsigned char *s, size_t n, size_t *at, int *value)
{
    size_t start = *at;
    int v = 0;
    while (*at < n && s[*at] >= '0' && s[*at] <= '9') {
        v = 10 * v + (s[(*at)++] - '0');
        if (v > 64)
            return false;
    }
    *value = v;
    return *at > start;
}

static bool ticks(const unsigned char *s, size_t n, int *value)
{
    const bool negative = n && s[0] == '-';
    size_t pos = negative ? 1 : 0;
    int num, den = 1;
    if (!small(s, n, &pos, &num))
        return false;
    if (pos < n && (s[pos++] != '/' || !small(s, n, &pos, &den)))
        return false;
    if (pos != n || !den || num > den || 64 % den)
        return false;
    *value = (negative ? -num : num) * (64 / den);
    return true;
}

static bool read_q(Trial *t, const MeshValue *input, bool entry, int *answer)
{
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest request = entry ? (MeshRequest){"vector.entry", &index, 1} :
                                        (MeshRequest){"function.sum", NULL, 0};
    MeshValue *q = NULL;
    MeshBlob text = {0};
    bool pass = call(t, entry ? "mesh.vector.entry.v1" : "S48.field.sum.v1",
                     request, input, NULL, "scalar.rational@1", &q) &&
                ok(t, mesh_value_export(t->ctx, q, "text/canonical", NULL, 0, &text), "exact");
    if (pass) {
        pass = ticks(text.data, text.size, answer);
        mesh_blob_release(t->ctx, &text);
    }
    mesh_value_release(q);
    return pass;
}

static bool pulse(Trial *t, const Case *c, int sign)
{
    MeshNumberInput factors[6];
    for (size_t i = 0; i < 6; ++i)
        factors[i] = number(i == 0 ? sign : (int)(i % 2 == 0), 1);
    const MeshCpInput src = {t->domain, ids, c->n, 3, 1, factors, 6};
    const uint64_t start[] = {0, 0, 0}, size[] = {1, 1, 1};
    const MeshAttr attrs[] = {
        {"starts", MESH_ATTR_U64_LIST, {.u64_list = {start, 3}}},
        {"sizes", MESH_ATTR_U64_LIST, {.u64_list = {size, 3}}}
    };
    MeshValue *base = NULL, *field = NULL, *cp = NULL, *tile = NULL;
    int total, corner;
    bool pass = ok(t, mesh_value_import(t->ctx, "function.cp@1", &src, sizeof src, &base), "VOL1") &&
                metadata(t, base, "function.cp@1") && filter(t, c, HEAT, base, true, &field) &&
                read_q(t, field, false, &total) &&
                call(t, "B10.separable.cp.v1", (MeshRequest){"convert.cp", NULL, 0},
                     field, NULL, "function.cp@1", &cp) &&
                call(t, "S49.field.cp.tile.v1", (MeshRequest){"field.materialize_tile", attrs, 2},
                     cp, NULL, "vector.number@1", &tile) && read_q(t, tile, true, &corner);
    mesh_value_release(tile);
    mesh_value_release(cp);
    mesh_value_release(field);
    mesh_value_release(base);
    if (!pass)
        return false;

    /* Dense oracle scales each of eight cells independently. At unit
     * spacing the largest magnitude before division by 64 is 32*64. */
    Dense input = {.cell = {sign}, .scale = 1}, dense;
    direct(c, &input, HEAT, &dense);
    for (int capacity = 16; capacity <= 32; capacity *= 2) {
        int64_t sum = 0;
        for (size_t i = 0; i < 8; ++i)
            sum += capacity * dense.cell[i];
        const int full = capacity * total, local = capacity * corner;
        if (dense.scale != 64 || full != sum || local != capacity * dense.cell[0] ||
            full != sign * capacity * (c->periodic ? 64 : 27) || local != sign * capacity * 8)
            return false;
        t->energy_checks += 2;
        printf("VOL1 %s sign=%d C=%d full=%d/64 J corner=%d/64 J\n",
               c->name, sign, capacity, full, local);
    }
    return true;
}

bool exact_energy(const Case *c)
{
    Trial t = {.policy = mesh_policy_default(), .domain = MESH_DOMAIN_Q};
    t.policy.precision = MESH_PRECISION_EXACT;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 32u * 1024 * 1024;
    int unused;
    if (ticks((const unsigned char *)"1/3", 3, &unused) ||
        ticks((const unsigned char *)"1/0", 3, &unused) ||
        mesh_context_create(&cfg, &t.ctx) != MESH_OK)
        return false;
    size_t before = mesh_context_usage(t.ctx).live_bytes;
    bool pass = pulse(&t, c, 1) && pulse(&t, c, -1) && t.energy_checks == 8 &&
                before == mesh_context_usage(t.ctx).live_bytes;
    return mesh_context_destroy(t.ctx) == MESH_OK && pass;
}
