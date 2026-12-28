/* S58 and S60. Compare pinned calls against explicit subsets and a dense
 * four-bit signed table. Also check S13 on a Cartesian family. */
#include <mesh/formats/diagrams.h>
#include <mesh/formats/discrete.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *load(MeshContext *c, const char *format, const void *arg, size_t bytes)
{
    MeshValue *v = NULL;
    assert(mesh_value_import(c, format, arg, bytes, &v) == MESH_OK);
    return v;
}

static MeshValue *call(MeshContext *c, const char *pin, const char *op, MeshValue *a, MeshValue *b,
                       MeshAttr *attr)
{
    MeshRequest req = {op, attr, attr != NULL};
    const MeshValue *in[] = {a, b};
    MeshValue *v = NULL;
    MeshApiStatus s = pin ? mesh_call_specialist(c, pin, &req, in, b ? 2 : 1, NULL, &v)
                          : mesh_call(c, &req, in, b ? 2 : 1, NULL, &v);
    if (s != MESH_OK)
        fprintf(stderr, "%s failed (%s)\n", op, mesh_status_string(s));
    assert(s == MESH_OK);
    return v;
}
#define Z(name, a, b, attr) call(c, "S58.zdd." name ".v1", "set." name, a, b, attr)
#define A(name, a, b, attr) call(c, "S60.add." name ".v1", "function." name, a, b, attr)

static void scalar(MeshContext *c, MeshValue *v, const char *expected)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(c, v, "text/canonical", NULL, 0, &blob) == MESH_OK);
    assert(!strcmp(blob.data, expected));
    mesh_blob_release(c, &blob);
    mesh_value_release(v);
}

static void fraction(MeshContext *c, MeshValue *v, int num, int den)
{
    char expected[48];
    while (den > 1 && num % 2 == 0) {
        num /= 2;
        den /= 2;
    }
    if (den == 1)
        snprintf(expected, sizeof expected, "%d", num);
    else
        snprintf(expected, sizeof expected, "%d/%d", num, den);
    scalar(c, v, expected);
}

static void vector(MeshContext *c, MeshValue *v, const uint64_t *expected, size_t n)
{
    MeshBlob b = {0};
    assert(mesh_value_export(c, v, "array/row-major-u64", NULL, 0, &b) == MESH_OK);
    assert(b.size == n * sizeof(uint64_t) && (!b.size || !memcmp(b.data, expected, b.size)));
    mesh_blob_release(c, &b);
    mesh_value_release(v);
}

static void check_zdd(MeshContext *c)
{
    uint64_t axes[] = {41, 9, 60};
    MeshBddNode first[] = {{2, 1, 1}, {0, 2, 2}}, second[] = {{1, 1, 1}, {0, 2, 1}};
    MeshZddInput x = {3, 2, 3, axes, first}, y = {3, 2, 3, axes, second};
    MeshValue *a = load(c, "set.zdd@1", &x, sizeof x), *b = load(c, "set.zdd@1", &y, sizeof y);
    MeshValue *u = Z("union", a, b, NULL), *v = Z("intersection", a, b, NULL);
    uint64_t arities[] = {2, 2, 2}, values[] = {0, 1, 0, 0, 1};
    size_t offsets[] = {0, 2, 3, 5};
    MeshProductSetInput p = {3, axes, arities, offsets, values};
    MeshValue *product = load(c, "set.product@1", &p, sizeof p);
    uint64_t bits[3], rows[25] = {0};
    MeshAttr point = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 3}};
    MeshAttr other = point;
    other.key = "point";
    for (unsigned i = 0; i < 8; ++i) {
        for (unsigned k = 0; k < 3; ++k)
            bits[k] = (i >> (2 - k)) & 1u;
        bool left = !bits[1], right = i == 0 || i == 2 || i == 4;
        scalar(c, Z("contains", a, NULL, &point), left ? "1" : "0");
        scalar(c, call(c, NULL, "set.contains", product, NULL, &other), left ? "1" : "0");
        scalar(c, Z("contains", u, NULL, &point), left || right ? "1" : "0");
        scalar(c, Z("contains", v, NULL, &point), left && right ? "1" : "0");
        if (left || right) {
            memcpy(rows + 1 + 3 * rows[0], bits, sizeof bits);
            ++rows[0];
        }
    }
    scalar(c, Z("count", a, NULL, NULL), "4");
    scalar(c, Z("count", u, NULL, NULL), "5");
    scalar(c, Z("count", v, NULL, NULL), "2");
    MeshAttr limit = {.key = "limit", .kind = MESH_ATTR_U64, .as.u64 = 9};
    vector(c, Z("enumerate", u, NULL, &limit), rows, 16);
    limit.as.u64 = rows[0] = 3;
    vector(c, Z("enumerate", u, NULL, &limit), rows, 10);
    limit.as.u64 = rows[0] = 0;
    vector(c, Z("enumerate", u, NULL, &limit), rows, 1);
    first[0].low = 0;
    MeshValue *nonempty = load(c, "set.zdd@1", &x, sizeof x);
    vector(c, Z("witness", nonempty, NULL, NULL), (uint64_t[]){0, 0, 1}, 3);
    first[0].high = 0;
    MeshValue *unchanged = a;
    assert(mesh_value_import(c, "set.zdd@1", &x, sizeof x, &unchanged) == MESH_INVALID && unchanged == a);
    MeshZddInput terminal = {0};
    MeshValue *empty = load(c, "set.zdd@1", &terminal, sizeof terminal);
    terminal.root = 1;
    MeshValue *unit = load(c, "set.zdd@1", &terminal, sizeof terminal);
    scalar(c, Z("count", empty, NULL, NULL), "0");
    scalar(c, Z("count", unit, NULL, NULL), "1");
    limit.as.u64 = 10;
    vector(c, Z("enumerate", unit, NULL, &limit), (uint64_t[]){1}, 1);
    vector(c, Z("enumerate", empty, NULL, &limit), (uint64_t[]){0}, 1);
    const MeshRequest req = {.operation_id = "set.witness"};
    const MeshValue *input = empty;
    assert(mesh_call(c, &req, &input, 1, NULL, &unchanged) == MESH_INVALID && unchanged == a);
    MeshValue *all[] = {a, b, u, v, product, nonempty, empty, unit};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; ++i)
        mesh_value_release(all[i]);
    puts("registration_oracle S58.zdd.union.v1 inputs=0,0 domain=0 case=explicit-subsets checks=8");
    puts("registration_oracle S58.zdd.intersection.v1 inputs=0,0 domain=0 case=explicit-subsets checks=8");
    puts("registration_oracle S58.zdd.count.v1 inputs=0 domain=1 case=terminal-and-family checks=5");
    puts("registration_oracle S58.zdd.contains.v1 inputs=0 domain=0 case=cartesian-and-overlap checks=24");
    puts("registration_oracle S58.zdd.witness.v1 inputs=0 domain=1 case=first-member checks=3");
    puts("registration_oracle S58.zdd.enumerate.v1 inputs=0 domain=1 case=bounded-prefix checks=5");
}

static void check_add(MeshContext *c, MeshDomain domain)
{
    uint64_t ids[] = {99, 25, 17, 4};
    uint32_t one = 1, two = 2, three = 3;
    MeshNumberInput leaves[] = {{.numerator = {-1, 1, &one}}, {.numerator = {1, 1, &three}}};
    int den = domain == MESH_DOMAIN_Q ? 2 : 1;
    if (den == 2)
        leaves[0].denominator = leaves[1].denominator = (MeshIntegerInput){1, 1, &two};
    MeshBddNode nodes[] = {{3, 0, 1}, {1, 1, 2}};
    MeshAddInput x = {domain, 4, 2, 2, 3, ids, leaves, nodes};
    MeshValue *f = load(c, "function.add@1", &x, sizeof x);
    nodes[0] = (MeshBddNode){2, 1, 0};
    x.root = 2;
    x.node_count = 1;
    MeshValue *g = load(c, "function.add@1", &x, sizeof x);
    MeshValue *plus = A("add", f, g, NULL), *times = A("multiply", f, g, NULL);
    int total = 0, weighted = 0;
    uint64_t bits[4];
    MeshAttr point = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 4}};
    for (unsigned i = 0; i < 16; ++i) {
        for (unsigned k = 0; k < 4; ++k)
            bits[k] = (i >> (3 - k)) & 1u;
        int a = bits[1] && !bits[3] ? -1 : 3, b = bits[2] ? -1 : 3;
        total += a;
        weighted += a * b;
        fraction(c, A("evaluate", f, NULL, &point), a, den);
        fraction(c, A("evaluate", plus, NULL, &point), a + b, den);
        fraction(c, A("evaluate", times, NULL, &point), a * b, den * den);
    }
    fraction(c, A("sum", f, NULL, NULL), total, den);
    fraction(c, A("sum", times, NULL, NULL), weighted, den * den);
    fraction(c, A("weighted_sum", f, g, NULL), weighted, den * den);
    ids[0] = 111;
    MeshValue *other = load(c, "function.add@1", &x, sizeof x);
    const MeshValue *args[] = {f, other};
    const MeshRequest req = {.operation_id = "function.add"};
    MeshValue *sentinel = f;
    assert(mesh_call(c, &req, args, 2, NULL, &sentinel) == MESH_INVALID && sentinel == f);
    nodes[0].low = 2;
    assert(mesh_value_import(c, "function.add@1", &x, sizeof x, &sentinel) == MESH_INVALID && sentinel == f);
    mesh_value_release(other);
    mesh_value_release(plus);
    mesh_value_release(times);
    mesh_value_release(f);
    mesh_value_release(g);
    const char *names[] = {"add", "multiply", "evaluate", "sum", "weighted_sum"};
    const int checks[] = {16, 16, 48, 2, 1};
    for (size_t i = 0; i < 5; ++i) {
        printf("registration_oracle S60.add.%s.v1 inputs=%d", names[i], domain);
        if (i < 2 || i == 4)
            printf(",%d", domain);
        printf(" domain=%d case=dense-skipped-levels checks=%d\n", domain, checks[i]);
    }
}

static void canonical(MeshContext *c)
{
    uint32_t a = 1, b = 2, d = 4, e = 1000000001, f = 2000000000;
    MeshNumberInput leaves[] = {{.numerator = {1, 1, &a}, .denominator = {1, 1, &b}},
                                {.numerator = {1, 1, &b}, .denominator = {1, 1, &d}}};
    uint64_t id = 1;
    MeshBddNode node = {0, 0, 1};
    MeshAddInput x = {MESH_DOMAIN_Q, 1, 2, 1, 2, &id, leaves, &node};
    MeshValue *v = load(c, "function.add@1", &x, sizeof x);
    MeshValueInfo info;
    assert(mesh_value_describe(v, &info) == MESH_OK && info.terms_upper == 1);
    scalar(c, A("sum", v, NULL, NULL), "1");
    mesh_value_release(v);
    leaves[1].numerator.limbs = &e;
    leaves[1].denominator.limbs = &f;
    v = load(c, "function.add@1", &x, sizeof x);
    assert(mesh_value_describe(v, &info) == MESH_OK && info.terms_upper == 3);
    scalar(c, A("sum", v, NULL, NULL), "2000000001/2000000000");
    mesh_value_release(v);
}

static void wide(MeshContext *c)
{
    uint64_t ids[70];
    MeshBddNode nodes[70];
    for (size_t k = 0; k < 70; ++k) {
        ids[k] = k;
        nodes[k] = (MeshBddNode){69 - k, k + 1, k + 1};
    }
    MeshZddInput all = {70, 70, 71, ids, nodes};
    MeshValue *v = load(c, "set.zdd@1", &all, sizeof all);
    scalar(c, Z("count", v, NULL, NULL), "1180591620717411303424");
    mesh_value_release(v);
    /* The first index wider than a machine word. Verify enumeration only
     * visits the requested prefix, with the last axis varying first. */
    for (size_t k = 0; k < 65; ++k)
        nodes[k].level = 64 - k;
    all = (MeshZddInput){65, 65, 66, ids, nodes};
    v = load(c, "set.zdd@1", &all, sizeof all);
    scalar(c, Z("count", v, NULL, NULL), "36893488147419103232");
    MeshAttr limit = {.key = "limit", .kind = MESH_ATTR_U64, .as.u64 = 3};
    uint64_t prefix[1 + 3 * 65] = {3, [130] = 1, [194] = 1};
    vector(c, Z("enumerate", v, NULL, &limit), prefix, 1 + 3 * 65);
    mesh_value_release(v);
    uint32_t one = 1;
    MeshNumberInput leaf = {.numerator = {-1, 1, &one}};
    MeshAddInput x = {MESH_DOMAIN_Z, 70, 1, 0, 0, ids, &leaf, NULL};
    v = load(c, "function.add@1", &x, sizeof x);
    scalar(c, A("sum", v, NULL, NULL), "-1180591620717411303424");
    mesh_value_release(v);
}

static void malformed(MeshContext *c)
{
    uint64_t ids[] = {3, 4};
    MeshBddNode nodes[] = {{1, 0, 1}, {0, 2, 1}};
    MeshZddInput z = {2, 2, 3, ids, nodes};
    uint32_t one = 1;
    MeshNumberInput leaves[] = {{.numerator = {0}}, {.numerator = {1, 1, &one}}};
    MeshAddInput a = {MESH_DOMAIN_Z, 2, 2, 2, 3, ids, leaves, nodes};
    MeshValue *v = load(c, "set.zdd@1", &z, sizeof z), *out = v;
    const size_t live = mesh_context_usage(c).live_bytes;
    for (unsigned k = 0; k < 3; ++k) {
        ids[1] = k == 0 ? ids[0] : 4;
        nodes[1].level = k == 0 ? 0 : 1;
        nodes[0].level = k == 2 ? 0 : 1;
        assert(mesh_value_import(c, "set.zdd@1", &z, sizeof z, &out) == MESH_INVALID && out == v);
        assert(mesh_value_import(c, "function.add@1", &a, sizeof a, &out) == MESH_INVALID && out == v);
    }
    nodes[1] = nodes[0];
    assert(mesh_value_import(c, "set.zdd@1", &z, sizeof z, &out) == MESH_INVALID && out == v);
    /* ADD construction interns duplicate triples. */
    MeshValue *reduced = load(c, "function.add@1", &a, sizeof a);
    MeshValueInfo info;
    assert(mesh_value_describe(reduced, &info) == MESH_OK && info.terms_upper == 3);
    mesh_value_release(reduced);
    assert(mesh_context_usage(c).live_bytes == live);
    mesh_value_release(v);
}

static void doubling(void)
{
    MeshContext *c = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_coefficient_bits = 101;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    uint32_t one = 1;
    MeshNumberInput leaf = {.numerator = {1, 1, &one}};
    MeshAddInput x = {MESH_DOMAIN_Z, 0, 1, 0, 0, NULL, &leaf, NULL};
    MeshValue *v = load(c, "function.add@1", &x, sizeof x);
    for (size_t i = 1; i <= 100; ++i) {
        MeshValue *next = A("add", v, v, NULL);
        MeshValueInfo info;
        assert(mesh_value_describe(next, &info) == MESH_OK && info.coefficient_bits_upper == i + 1);
        mesh_value_release(v);
        v = next;
    }
    scalar(c, A("sum", v, NULL, NULL), "1267650600228229401496703205376");
    const MeshRequest req = {.operation_id = "function.add"};
    const MeshValue *args[] = {v, v};
    MeshValue *out = v;
    assert(mesh_call(c, &req, args, 2, NULL, &out) == MESH_BUDGET && out == v);
    mesh_value_release(v);
    assert(mesh_context_destroy(c) == MESH_OK);
}

static void budgets(void)
{
    MeshContext *c = NULL;
    MeshConfig cfg = mesh_config_default();
    cfg.budget.max_terms = 5;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    uint64_t id = 9;
    MeshBddNode node = {0, 1, 1};
    MeshZddInput family = {1, 1, 2, &id, &node};
    MeshValue *a = load(c, "set.zdd@1", &family, sizeof family);
    MeshValue *sentinel = a;
    const MeshValue *args[] = {a, a};
    MeshRequest req = {.operation_id = "set.union"};
    size_t initial = mesh_context_usage(c).live_bytes;
    assert(mesh_call(c, &req, args, 2, NULL, &sentinel) == MESH_BUDGET && sentinel == a);
    MeshAttr limit = {.key = "limit", .kind = MESH_ATTR_U64, .as.u64 = 10};
    req = (MeshRequest){"set.enumerate", &limit, 1};
    assert(mesh_call(c, &req, args, 1, NULL, &sentinel) == MESH_BUDGET && sentinel == a);
    assert(mesh_context_usage(c).live_bytes == initial);
    mesh_value_release(a);
    uint32_t one = 1;
    MeshNumberInput leaves[] = {{.numerator = {0}}, {.numerator = {1, 1, &one}}};
    node.low = 0;
    MeshAddInput model = {MESH_DOMAIN_Z, 1, 2, 1, 2, &id, leaves, &node};
    a = load(c, "function.add@1", &model, sizeof model);
    args[0] = args[1] = sentinel = a;
    req = (MeshRequest){.operation_id = "function.weighted_sum"};
    assert(mesh_call(c, &req, args, 2, NULL, &sentinel) == MESH_BUDGET && sentinel == a);
    mesh_value_release(a);
    assert(mesh_context_destroy(c) == MESH_OK);
}

typedef struct {
    size_t calls, fail_at, live;
} DiagramAllocator;

static void *fault_alloc(void *user, size_t bytes)
{
    DiagramAllocator *a = user;
    if (++a->calls == a->fail_at)
        return NULL;
    void *p = malloc(bytes);
    if (p)
        ++a->live;
    return p;
}

static void fault_free(void *user, void *p)
{
    DiagramAllocator *a = user;
    if (p) {
        assert(a->live);
        --a->live;
        free(p);
    }
}

static void *fault_realloc(void *user, void *p, size_t bytes)
{
    DiagramAllocator *a = user;
    if (!p)
        return fault_alloc(user, bytes);
    if (++a->calls == a->fail_at)
        return NULL;
    if (bytes)
        return realloc(p, bytes);
    fault_free(user, p);
    return NULL;
}

/* Discover every allocation on a successful operation, then fail each in
 * turn. A null pin tests import, including partially constructed leaves. */
static void faults(MeshContext *c, DiagramAllocator *a, MeshValue *v, const MeshAddInput *model,
                   const char *pin, const MeshRequest *req, size_t count)
{
    const MeshValue *args[] = {v, v};
    size_t allocations = 0, live = a->live;
    for (size_t i = 0; i <= allocations; ++i) {
        const size_t start = a->calls;
        MeshAccounting before = mesh_context_usage(c);
        a->fail_at = i ? start + i : 0;
        MeshValue *out = v;
        MeshApiStatus s = pin ? mesh_call_specialist(c, pin, req, args, count, NULL, &out)
                              : mesh_value_import(c, "function.add@1", model, sizeof *model, &out);
        a->fail_at = 0;
        if (!i) {
            assert(s == MESH_OK);
            allocations = a->calls - start;
            assert(allocations);
            mesh_value_release(out);
        } else
            assert(a->calls >= start + i && s == MESH_NOMEM && out == v);
        MeshAccounting after = mesh_context_usage(c);
        assert(a->live == live && before.live_bytes == after.live_bytes);
        assert(before.emitted_bytes == after.emitted_bytes && after.charged_work > before.charged_work);
    }
}

static void large_rationals_and_faults(void)
{
    DiagramAllocator allocator = {0};
    MeshConfig cfg = mesh_config_default();
    cfg.allocator = (MeshAllocator){&allocator, fault_alloc, fault_realloc, fault_free};
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    uint64_t id = 3;
    MeshBddNode node = {0, 0, 1};
    MeshZddInput z = {1, 1, 2, &id, &node};
    MeshValue *family = load(c, "set.zdd@1", &z, sizeof z);
    MeshAttr limit = {.key = "limit", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshRequest combine = {.operation_id = "set.union"}, enumerate = {"set.enumerate", &limit, 1};
    faults(c, &allocator, family, NULL, "S58.zdd.union.v1", &combine, 2);
    faults(c, &allocator, family, NULL, "S58.zdd.enumerate.v1", &enumerate, 1);
    mesh_value_release(family);

    /* Leaves 1 + 2^-64 and 1. Both numerator and denominator require heap
     * storage. Squaring preserves the low bit of the exact numerator. */
    uint32_t num[] = {1, 0, 1}, den[] = {0, 0, 1};
    MeshNumberInput leaves[] = {{.numerator = {1, 3, num}, .denominator = {1, 3, den}},
                                {.numerator = {1, 1, num}}};
    MeshAddInput model = {MESH_DOMAIN_Q, 1, 2, 1, 2, &id, leaves, &node};
    MeshValue *v = load(c, "function.add@1", &model, sizeof model);
    faults(c, &allocator, v, &model, NULL, NULL, 0);
    const MeshRequest multiply = {.operation_id = "function.multiply"};
    const MeshRequest weighted = {.operation_id = "function.weighted_sum"};
    faults(c, &allocator, v, NULL, "S60.add.multiply.v1", &multiply, 2);
    faults(c, &allocator, v, NULL, "S60.add.weighted_sum.v1", &weighted, 2);
    MeshValue *plus = A("add", v, v, NULL), *times = A("multiply", v, v, NULL);
    uint64_t bit = 0;
    MeshAttr point = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&bit, 1}};
    scalar(c, A("evaluate", plus, NULL, &point), "18446744073709551617/9223372036854775808");
    scalar(c, A("evaluate", times, NULL, &point),
           "340282366920938463500268095579187314689/340282366920938463463374607431768211456");
    scalar(c, A("weighted_sum", v, v, NULL),
           "680564733841876926963642703010955526145/340282366920938463463374607431768211456");
    mesh_value_release(plus);
    mesh_value_release(times);
    mesh_value_release(v);
    assert(mesh_context_destroy(c) == MESH_OK && !allocator.live);
}

int main(void)
{
    MeshContext *c = NULL;
    MeshConfig cfg = mesh_config_default();
    assert(mesh_context_create(&cfg, &c) == MESH_OK);
    size_t initial = mesh_context_usage(c).live_bytes;
    check_zdd(c);
    check_add(c, MESH_DOMAIN_Z);
    check_add(c, MESH_DOMAIN_Q);
    canonical(c);
    wide(c);
    malformed(c);
    doubling();
    large_rationals_and_faults();
    budgets();
    assert(mesh_context_usage(c).live_bytes == initial);
    assert(mesh_context_destroy(c) == MESH_OK);
    return 0;
}
