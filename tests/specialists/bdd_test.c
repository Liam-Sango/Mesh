#include <mesh/mesh.h>
#include <mesh/formats/structured_discrete.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
static MeshValue *invoke(MeshContext *c, const char *op, MeshValue *a, MeshValue *b, MeshAttr *attrs,
                         size_t n)
{
    MeshRequest req = {op, attrs, n};
    const MeshValue *in[] = {a, b};
    MeshValue *out = NULL;
    assert(mesh_call(c, &req, in, b ? 2 : 1, NULL, &out) == MESH_OK);
    return out;
}
static void scalar(MeshContext *c, MeshValue *v, const char *text)
{
    MeshBlob b = {0};
    assert(mesh_value_export(c, v, "text/canonical", NULL, 0, &b) == MESH_OK);
    assert(!strcmp(b.data, text));
    mesh_blob_release(c, &b);
    mesh_value_release(v);
}
static void count(MeshContext *c, MeshValue *v, const char *text)
{
    scalar(c, invoke(c, "constraints.count", v, NULL, NULL, 0), text);
}

static MeshApiStatus bdd_call(MeshContext *c, const MeshRequest *req, const MeshValue *a, const MeshValue *b,
                              const char *pin, MeshValue **out)
{
    const MeshValue *inputs[] = {a, b};
    return pin ? mesh_call_specialist(c, pin, req, inputs, b ? 2 : 1, NULL, out)
               : mesh_call(c, req, inputs, b ? 2 : 1, NULL, out);
}

static void assignment(unsigned x, uint64_t *point, size_t width)
{
    for (size_t i = 0; i < width; ++i)
        point[i] = (x >> (width - i - 1)) & 1u;
}

static void check_table(MeshContext *c, MeshValue *v, const bool *truth, size_t width, bool pinned)
{
    uint64_t point[8];
    assert(width <= sizeof point / sizeof *point);
    const unsigned rows = 1u << width;
    const MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, width}};
    const MeshRequest evaluate = {"function.evaluate", &attr, 1};
    const MeshRequest cardinality = {.operation_id = "constraints.count"};
    const MeshRequest witness = {.operation_id = "constraints.witness"};
    const char *evaluate_pin = pinned ? "S32.robdd.evaluate.v1" : NULL;
    const char *count_pin = pinned ? "S32.robdd.count.v1" : NULL;
    const char *witness_pin = pinned ? "S32.robdd.witness.v1" : NULL;
    unsigned first = rows, total = 0;
    for (unsigned x = 0; x < rows; ++x) {
        assignment(x, point, width);
        MeshValue *result = NULL;
        assert(bdd_call(c, &evaluate, v, NULL, evaluate_pin, &result) == MESH_OK);
        scalar(c, result, truth[x] ? "1" : "0");
        if (truth[x]) {
            if (total == 0)
                first = x;
            ++total;
        }
    }
    MeshValue *result = NULL;
    int64_t n = -1;
    assert(bdd_call(c, &cardinality, v, NULL, count_pin, &result) == MESH_OK);
    assert(mesh_value_get_i64(c, result, &n) == MESH_OK && n == total);
    mesh_value_release(result);
    result = v;
    if (!total) {
        assert(bdd_call(c, &witness, v, NULL, witness_pin, &result) == MESH_INVALID && result == v);
    } else {
        assert(bdd_call(c, &witness, v, NULL, witness_pin, &result) == MESH_OK);
        MeshBlob blob = {0};
        assignment(first, point, width);
        assert(mesh_value_export(c, result, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        assert(blob.size == width * sizeof *point && !memcmp(blob.data, point, blob.size));
        mesh_blob_release(c, &blob);
        mesh_value_release(result);
    }
}

static void registration_oracles(MeshContext *c)
{
    uint64_t labels[] = {31, 12, 79, 40};
    MeshBddNode f_nodes[] = {{3, 0, 1}, {2, 1, 2}, {0, 2, 3}};
    const MeshBddNode g_nodes[] = {{2, 0, 1}, {2, 1, 0}, {1, 2, 3}};
    MeshBddInput f_input = {4, 3, 4, labels, f_nodes};
    const MeshBddInput g_input = {4, 3, 4, labels, g_nodes};
    const MeshBddInput empty_input = {4, 0, 0, labels, NULL};
    MeshValue *f = NULL, *g = NULL, *empty = NULL;
    assert(mesh_value_import(c, "bool.robdd@1", &f_input, sizeof f_input, &f) == MESH_OK);
    assert(mesh_value_import(c, "bool.robdd@1", &g_input, sizeof g_input, &g) == MESH_OK);
    assert(mesh_value_import(c, "bool.robdd@1", &empty_input, sizeof empty_input, &empty) == MESH_OK);
    f_nodes[0].high = 0;
    MeshValue *unchanged = f;
    assert(mesh_value_import(c, "bool.robdd@1", &f_input, sizeof f_input, &unchanged) == MESH_INVALID);
    assert(unchanged == f);
    f_nodes[0].high = 1;
    labels[0] = labels[1];
    assert(mesh_value_import(c, "bool.robdd@1", &f_input, sizeof f_input, &unchanged) == MESH_INVALID);
    assert(unchanged == f);
    labels[1] = 31;
    MeshValue *different_order = NULL;
    assert(mesh_value_import(c, "bool.robdd@1", &f_input, sizeof f_input, &different_order) == MESH_OK);

    MeshAttr condition[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 79},
                            {.key = "value", .kind = MESH_ATTR_BOOL, .as.boolean = false}};
    const MeshRequest operations[] = {{"predicate.and", NULL, 0}, {"predicate.or", NULL, 0},
                                      {"predicate.not", NULL, 0}, {"function.condition", condition, 2}};
    const char *const pins[] = {"S32.robdd.and.v1", "S32.robdd.or.v1", "S32.robdd.not.v1", "S32.robdd.condition.v1"};
    bool truth[6][16];
    for (unsigned x = 0; x < 16; ++x) {
        uint64_t p[4];
        assignment(x, p, 4);
        const bool a = (p[0] && !p[2]) || p[3], b = p[1] != p[2];
        truth[0][x] = a;
        truth[1][x] = b;
        truth[2][x] = a && b;
        truth[3][x] = a || b;
        truth[4][x] = !a;
        truth[5][x] = p[0] || p[3];
    }
    const bool all_false[16] = {false};
    for (unsigned pinned = 0; pinned <= 1; ++pinned) {
        check_table(c, f, truth[0], 4, pinned);
        check_table(c, g, truth[1], 4, pinned);
        check_table(c, empty, all_false, 4, pinned);
        for (size_t op = 0; op < sizeof operations / sizeof *operations; ++op) {
            MeshValue *derived = NULL;
            assert(bdd_call(c, &operations[op], f, op < 2 ? g : NULL, pinned ? pins[op] : NULL, &derived) == MESH_OK);
            check_table(c, derived, truth[op + 2], 4, pinned);
            mesh_value_release(derived);
        }
        assert(bdd_call(c, &operations[0], f, different_order, pinned ? pins[0] : NULL, &unchanged) == MESH_INVALID &&
               unchanged == f);
        uint64_t point[] = {0, 1, 2, 0};
        MeshAttr attr = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 4}};
        const MeshRequest evaluate = {"function.evaluate", &attr, 1};
        const char *evaluate_pin = pinned ? "S32.robdd.evaluate.v1" : NULL;
        assert(bdd_call(c, &evaluate, f, NULL, evaluate_pin, &unchanged) == MESH_INVALID && unchanged == f);
        attr.as.u64_list.length = 3;
        if (pinned)
            assert(bdd_call(c, &evaluate, f, NULL, evaluate_pin, &unchanged) == MESH_INVALID && unchanged == f);
    }
    condition[0].as.u64 = 95;
    assert(bdd_call(c, &operations[3], f, NULL, pins[3], &unchanged) == MESH_INVALID && unchanged == f);
    MeshContext *foreign = NULL;
    assert(mesh_context_create(NULL, &foreign) == MESH_OK);
    assert(bdd_call(foreign, &operations[2], f, NULL, pins[2], &unchanged) == MESH_INVALID && unchanged == f);
    assert(mesh_context_destroy(foreign) == MESH_OK);
    mesh_value_release(different_order);
    mesh_value_release(empty);
    mesh_value_release(g);
    mesh_value_release(f);
    puts("registration_oracle S32.robdd.and.v1 inputs=0,0 domain=0 case=robdd-truth-table checks=16");
    puts("registration_oracle S32.robdd.or.v1 inputs=0,0 domain=0 case=robdd-truth-table checks=16");
    puts("registration_oracle S32.robdd.not.v1 inputs=0 domain=0 case=robdd-truth-table checks=16");
    puts("registration_oracle S32.robdd.condition.v1 inputs=0 domain=0 case=robdd-truth-table checks=16");
    puts("registration_oracle S32.robdd.evaluate.v1 inputs=0 domain=0 case=robdd-truth-table checks=112");
    puts("registration_oracle S32.robdd.count.v1 inputs=0 domain=1 case=robdd-truth-table checks=7");
    puts("registration_oracle S32.robdd.witness.v1 inputs=0 domain=1 case=robdd-first-satisfying-row checks=6");
}

static void check_admission(void)
{
    const uint64_t axes[] = {0, 1, 2, 3};
    const MeshBddNode node = {3, 0, 1};
    const MeshBddInput input = {4, 1, 2, axes, &node};
    const MeshRequest request = {.operation_id = "constraints.count"};
    const MeshRequest conjunction = {.operation_id = "predicate.and"};
    for (size_t bits = 4; bits <= 5; ++bits) {
        MeshConfig config = mesh_config_default();
        config.budget.max_terms = 8;
        config.budget.max_coefficient_bits = bits;
        MeshContext *c = NULL;
        MeshValue *v = NULL;
        assert(mesh_context_create(&config, &c) == MESH_OK);
        assert(mesh_value_import(c, "bool.robdd@1", &input, sizeof input, &v) == MESH_OK);
        MeshValue *result = v;
        const MeshAccounting before = mesh_context_usage(c);
        assert(bdd_call(c, &conjunction, v, v, "S32", &result) == MESH_BUDGET && result == v);
        if (bits == 4) {
            assert(bdd_call(c, &request, v, NULL, "S32", &result) == MESH_BUDGET && result == v);
            assert(mesh_context_usage(c).live_bytes == before.live_bytes);
        } else {
            assert(bdd_call(c, &request, v, NULL, "S32", &result) == MESH_OK);
            assert(mesh_context_usage(c).charged_work > before.charged_work);
            scalar(c, result, "8");
        }
        mesh_value_release(v);
        assert(mesh_context_destroy(c) == MESH_OK);
    }
}

/* Even and odd decision levels each carry a four-bit parity. Rejoining
 * the two parities requires preserving both states across the interleave. */
static void parity_schema(const uint64_t *axes, size_t offset, MeshBddNode nodes[7], MeshBddInput *out)
{
    size_t even = 0, odd = 1, used = 0;
    for (size_t i = 4; i > 0; --i) {
        const size_t level = 2 * (i - 1) + offset;
        nodes[used++] = (MeshBddNode){level, even, odd};
        if (i > 1) nodes[used++] = (MeshBddNode){level, odd, even};
        even = used + (i == 1);
        odd = used + 1;
    }
    *out = (MeshBddInput){8, used, even, axes, nodes};
}

static void check_binary_growth(bool at_cap)
{
    const uint64_t axes[] = {47, 12, 55, 44, 61, 999, 3, UINT64_MAX};
    MeshBddNode left_nodes[7], right_nodes[7];
    MeshBddInput left, right;
    parity_schema(axes, 0, left_nodes, &left);
    parity_schema(axes, 1, right_nodes, &right);
    const MeshBddInput accept = {8, 0, 1, axes, NULL};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    cfg.budget.max_terms = at_cap ? 81 : 80;
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *b = NULL, *one = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.robdd@1", &left, sizeof left, &a) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.robdd@1", &right, sizeof right, &b) == MESH_OK);
    assert(mesh_value_import(ctx, "bool.robdd@1", &accept, sizeof accept, &one) == MESH_OK);
    const MeshRequest conjunction = {.operation_id = "predicate.and"};
    const MeshRequest disjunction = {.operation_id = "predicate.or"};
    const MeshRequest negate = {.operation_id = "predicate.not"};
    const MeshAttr fix[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axes[4]},
                           {.key = "value", .kind = MESH_ATTR_BOOL, .as.boolean = true}};
    const MeshRequest condition = {"function.condition", fix, 2};
    MeshValue *both = a;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = bdd_call(ctx, &conjunction, a, b, "S32", &both);
    if (!at_cap) {
        assert(status == MESH_BUDGET && both == a);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    } else {
        assert(status == MESH_OK);
        /* Both inputs, the result and subsequent route share this order. */
        for (size_t i = 0; i < 8; ++i) {
            MeshAxisGroup group;
            assert(mesh_value_axis_group(both, "domain", i, &group) == MESH_OK);
            assert(group.id_base == axes[i] && group.count == 1 && group.arity == 2);
        }
        MeshAxisGroup invalid;
        assert(mesh_value_axis_group(both, "domain", 8, &invalid) == MESH_INVALID);
        assert(mesh_value_axis_group(both, "output", 0, &invalid) == MESH_INVALID);
        MeshValue *again = NULL, *either = NULL, *fixed = NULL, *negative = NULL;
        assert(bdd_call(ctx, &conjunction, both, one, "S32", &again) == MESH_OK);
        assert(bdd_call(ctx, &disjunction, b, a, NULL, &either) == MESH_OK);
        assert(bdd_call(ctx, &condition, both, NULL, NULL, &fixed) == MESH_OK);
        assert(bdd_call(ctx, &negate, fixed, NULL, "S32", &negative) == MESH_OK);
        MeshValueInfo ai, result = {0};
        assert(mesh_value_describe(a, &ai) == MESH_OK && mesh_value_describe(both, &result) == MESH_OK);
        assert(result.terms_upper > ai.terms_upper && result.terms_upper <= 32);
        bool all[256], any[256], fixed_complement[256];
        for (unsigned x = 0; x < 256; ++x) {
            uint64_t p[8];
            assignment(x, p, 8);
            const bool pe = p[0] ^ p[2] ^ p[4] ^ p[6];
            const bool po = p[1] ^ p[3] ^ p[5] ^ p[7];
            all[x] = pe && po;
            any[x] = pe || po;
            fixed_complement[x] = !((p[0] ^ p[2] ^ 1u ^ p[6]) && po);
        }
        check_table(ctx, again, all, 8, true);
        check_table(ctx, either, any, 8, false);
        check_table(ctx, negative, fixed_complement, 8, true);
        mesh_value_release(negative);
        mesh_value_release(fixed);
        mesh_value_release(either);
        mesh_value_release(again);
        mesh_value_release(both);
    }
    mesh_value_release(one);
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshApiStatus binary_admission(const MeshConfig *cfg)
{
    const uint64_t ids[] = {47, 12, 55, 44, 61, 999, 3, UINT64_MAX};
    MeshBddNode left_nodes[7], right_nodes[7];
    MeshBddInput left, right;
    parity_schema(ids, 0, left_nodes, &left);
    parity_schema(ids, 1, right_nodes, &right);
    MeshContext *ctx = NULL;
    MeshApiStatus status = mesh_context_create(cfg, &ctx);
    if (status != MESH_OK) return status;
    MeshValue *a = NULL, *b = NULL;
    status = mesh_value_import(ctx, "bool.robdd@1", &left, sizeof left, &a);
    if (status == MESH_OK) status = mesh_value_import(ctx, "bool.robdd@1", &right, sizeof right, &b);
    if (status == MESH_OK) {
        const MeshRequest apply = {.operation_id = "predicate.and"};
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *result = a;
        status = bdd_call(ctx, &apply, a, b, "S32", &result);
        if (status == MESH_OK) {
            mesh_value_release(result);
        } else {
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(status == MESH_BUDGET && result == a && after.live_bytes == before.live_bytes &&
                   after.emitted_bytes == before.emitted_bytes);
        }
    }
    mesh_value_release(b);
    mesh_value_release(a);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status;
}

static void check_binary_limits(void)
{
    for (size_t live = 0; live < 2; ++live) {
        MeshConfig cfg = mesh_config_default();
        size_t *cap = live ? &cfg.budget.live_bytes : &cfg.budget.work_units;
        size_t low = 0, high = *cap;
        assert(binary_admission(&cfg) == MESH_OK);
        while (high - low > 1) {
            *cap = low + (high - low) / 2;
            const MeshApiStatus status = binary_admission(&cfg);
            assert(status == MESH_OK || status == MESH_BUDGET);
            if (status == MESH_OK) high = *cap;
            else low = *cap;
        }
        *cap = high;
        assert(binary_admission(&cfg) == MESH_OK);
        *cap = low;
        assert(binary_admission(&cfg) == MESH_BUDGET);
    }
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    registration_oracles(c);
    check_admission();
    check_binary_growth(false);
    check_binary_growth(true);
    check_binary_limits();
    uint64_t axes[] = {0, 1, 2, 3};
    MeshBddNode ns[] = {{2, 0, 1}, {0, 2, 1}};
    MeshBddInput spec = {4, 2, 3, axes, ns};
    MeshValue *f = NULL;
    assert(mesh_value_import(c, "bool.robdd@1", &spec, sizeof spec, &f) == MESH_OK);
    count(c, f, "12");
    MeshValue *w = invoke(c, "constraints.witness", f, NULL, NULL, 0);
    MeshBlob b = {0};
    assert(mesh_value_export(c, w, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(b.size == 4 * sizeof(uint64_t));
    const uint64_t *p = b.data;
    assert(p[0] == 0 && p[1] == 0 && p[2] == 1 && p[3] == 0);
    mesh_blob_release(c, &b);
    mesh_value_release(w);
    uint64_t input[] = {0, 0, 1, 0};
    MeshAttr val = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {input, 4}};
    scalar(c, invoke(c, "function.evaluate", f, NULL, &val, 1), "1");
    input[2] = 0;
    scalar(c, invoke(c, "function.evaluate", f, NULL, &val, 1), "0");
    MeshValue *neg = invoke(c, "predicate.not", f, NULL, NULL, 0);
    count(c, neg, "4");
    MeshValue *zero = invoke(c, "predicate.and", f, neg, NULL, 0);
    count(c, zero, "0");
    MeshValue *one = invoke(c, "predicate.or", f, neg, NULL, 0);
    count(c, one, "16");
    MeshAttr attrs[] = {{.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = 0},
                        {.key = "value", .kind = MESH_ATTR_BOOL, .as.boolean = false}};
    MeshValue *condition = invoke(c, "function.condition", f, NULL, attrs, 2);
    count(c, condition, "8");
    mesh_value_release(condition);
    mesh_value_release(one);
    mesh_value_release(zero);
    mesh_value_release(neg);
    mesh_value_release(f);
    uint64_t many[80];
    for (size_t i = 0; i < 80; i++)
        many[i] = i;
    MeshBddInput all = {80, 0, 1, many, NULL};
    MeshValue *large = NULL;
    assert(mesh_value_import(c, "bool.robdd@1", &all, sizeof all, &large) == MESH_OK);
    count(c, large, "1208925819614629174706176");
    mesh_value_release(large);
    ns[1].low = 3;
    assert(mesh_value_import(c, "bool.robdd@1", &spec, sizeof spec, &f) == MESH_INVALID);
    assert(mesh_context_destroy(c) == MESH_OK);
    return 0;
}
