#include <mesh/formats/blocks.h>
#include <mesh/formats/vector.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define SOLVE "S71.bareiss.solve.v1"
#define DET "S71.bareiss.determinant.v1"
#define BSOLVE "S64.blocks.solve.v1"
#define BDET "S64.blocks.determinant.v1"
#define TRACE "S64.blocks.trace.v1"
#define APPLY "S64.blocks.apply.v1"

#define NUM(a) {(a) < 0 ? -1 : (a) > 0, (a) != 0, (uint32_t[]){(a) < 0 ? -(a) : (a)}}
#define Z(a) (MeshNumberInput){.numerator = NUM(a)}
#define Q(a,b) (MeshNumberInput){.numerator = NUM(a), .denominator = NUM(b)}

static MeshValue *call(MeshContext *ctx, const char *pin, MeshValue *v, MeshValue *x, MeshApiStatus expect)
{
    const MeshValue *args[] = {v, x};
    MeshRequest req = {!strcmp(pin, APPLY) ? "linear.block_apply" :
                       !strcmp(pin, TRACE) ? "linear.block_trace" :
                       x ? "linear.solve" : "linear.determinant", NULL, 0};
    MeshValue *out = NULL;
    MeshApiStatus s = mesh_call_specialist(ctx, pin, &req, args, x ? 2 : 1, NULL, &out);
    if (s != expect)
        fprintf(stderr, "%s returned %s\n", pin, mesh_status_string(s));
    assert(s == expect && (out != NULL) == (expect == MESH_OK));
    return out;
}

static void scalar(MeshContext *ctx, MeshValue *v, const char *expected)
{
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &blob) == MESH_OK);
    if (strcmp(blob.data, expected))
        fprintf(stderr, "expected %s, got %s\n", expected, (char *)blob.data);
    assert(!strcmp(blob.data, expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(v);
}

static void vector(MeshContext *ctx, MeshValue *v, const char *a, const char *b, const char *c)
{
    const char *expected[] = {a, b, c};
    const MeshValue *args[] = {v};
    for (size_t i = 0; i < 3; ++i) {
        MeshAttr attr = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = i};
        MeshRequest req = {"vector.entry", &attr, 1};
        MeshValue *entry = NULL;
        assert(mesh_call(ctx, &req, args, 1, NULL, &entry) == MESH_OK);
        scalar(ctx, entry, expected[i]);
    }
    mesh_value_release(v);
}

static MeshValue *rhs(MeshContext *ctx, MeshNumberInput a, MeshNumberInput b, MeshNumberInput c)
{
    MeshNumberInput entries[] = {a,b,c};
    MeshNumericVectorInput spec = {MESH_DOMAIN_Q, 3, NULL, entries};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &spec, sizeof spec, &v) == MESH_OK);
    return v;
}

static void blocks(MeshContext *ctx)
{
    /* Similarity by a shear. The 2x2 block requires a row exchange. */
    MeshNumberInput a[] = {Z(0),Z(2),Z(4), Z(3),Z(1),Z(-3), Z(0),Z(0),Z(4)};
    MeshNumberInput u[] = {Z(1),Z(0),Z(1), Z(0),Z(1),Z(0), Z(0),Z(0),Z(1)};
    MeshNumberInput v[] = {Z(1),Z(0),Z(-1), Z(0),Z(1),Z(0), Z(0),Z(0),Z(1)};
    size_t offsets[] = {0,2,3};
    MeshBlocksInput p = {3,a,u,v,9,offsets,3};
    MeshValue *m = NULL;
    assert(mesh_value_import(ctx, "linear.blocks@1", &p, sizeof p, &m) == MESH_OK);
    scalar(ctx, call(ctx, BDET, m, NULL, MESH_OK), "-24");
    scalar(ctx, call(ctx, TRACE, m, NULL, MESH_OK), "5");
    MeshValue *x = rhs(ctx, Z(1), Z(2), Z(3));
    MeshValue *y = rhs(ctx, Z(16), Z(-4), Z(12));
    vector(ctx, call(ctx, APPLY, m, x, MESH_OK), "16", "-4", "12");
    vector(ctx, call(ctx, BSOLVE, m, y, MESH_OK), "1", "2", "3");
    vector(ctx, call(ctx, BSOLVE, m, x, MESH_OK), "7/4", "-1", "3/4");
    mesh_value_release(y);
    mesh_value_release(m);
    m = x;
    offsets[1] = 3;
    assert(mesh_value_import(ctx, "linear.blocks@1", &p, sizeof p, &m) == MESH_INVALID && m == x);
    offsets[1] = 1;
    assert(mesh_value_import(ctx, "linear.blocks@1", &p, sizeof p, &m) == MESH_GUARANTEE && m == x);
    offsets[1] = 2;
    v[2] = Z(1);
    assert(mesh_value_import(ctx, "linear.blocks@1", &p, sizeof p, &m) == MESH_GUARANTEE && m == x);
    v[2] = Q(-1,2);
    u[2] = Q(1,2);
    a[2] = a[8] = Z(0);
    a[5] = Q(-3,2);
    assert(mesh_value_import(ctx, "linear.blocks@1", &p, sizeof p, &m) == MESH_OK);
    scalar(ctx, call(ctx, BDET, m, NULL, MESH_OK), "0");
    scalar(ctx, call(ctx, TRACE, m, NULL, MESH_OK), "1");
    vector(ctx, call(ctx, APPLY, m, x, MESH_OK), "4", "1/2", "0");
    call(ctx, BSOLVE, m, x, MESH_GUARANTEE);
    mesh_value_release(m);
    mesh_value_release(x);
}

static void rational(MeshContext *ctx)
{
    /* Second pivot vanishes after elimination. Direct substitution:
     * x/2 + y = 1/3, x + 2y + z/5 = 1, 3x + y = 2. */
    MeshNumberInput a[] = {Q(1,2),Z(1),Z(0), Z(1),Z(2),Q(1,5), Z(3),Z(1),Z(0)};
    MeshBareissInput p = {3,a,9};
    MeshValue *m = NULL, *b = rhs(ctx, Q(1,3), Z(1), Z(2));
    assert(mesh_value_import(ctx, "linear.bareiss@1", &p, sizeof p, &m) == MESH_OK);
    scalar(ctx, call(ctx, DET, m, NULL, MESH_OK), "1/2");
    vector(ctx, call(ctx, SOLVE, m, b, MESH_OK), "2/3", "0", "5/3");
    mesh_value_release(b);
    b = rhs(ctx, Z(1), Z(0), Z(0));
    a[5] = Z(0);
    vector(ctx, call(ctx, SOLVE, m, b, MESH_OK), "-2/5", "6/5", "-10");
    mesh_value_release(m);
    assert(mesh_value_import(ctx, "linear.bareiss@1", &p, sizeof p, &m) == MESH_OK);
    scalar(ctx, call(ctx, DET, m, NULL, MESH_OK), "0");
    call(ctx, SOLVE, m, b, MESH_GUARANTEE);
    mesh_value_release(m);
    mesh_value_release(b);
    p.dimension = SIZE_MAX;
    assert(mesh_value_import(ctx, "linear.bareiss@1", &p, sizeof p, &m) == MESH_BUDGET);
}

/* Independent small rational Gaussian elimination, normalizing every
 * pivot row and eliminating above and below it. Inputs are 3x3 with
 * magnitudes <= 3 and denominators <= 2, so int64_t suffices. */
typedef struct {
    int64_t a, b;
} Fraction;

static Fraction reduced(int64_t a, int64_t b)
{
    assert(b);
    int64_t x = a < 0 ? -a : a, y = b < 0 ? -b : b;
    while (y) {
        int64_t r = x % y;
        x = y;
        y = r;
    }
    if (b < 0)
        x = -x;
    return (Fraction){a / x, b / x};
}

static Fraction product(Fraction x, Fraction y)
{
    return reduced(x.a * y.a, x.b * y.b);
}

static Fraction gaussian(Fraction a[3][4])
{
    Fraction det = {1,1};
    for (size_t k = 0; k < 3; ++k) {
        size_t p = k;
        while (p < 3 && !a[p][k].a)
            ++p;
        if (p == 3)
            return (Fraction){0,1};
        if (p != k) {
            det.a = -det.a;
            for (size_t j = k; j < 4; ++j) {
                Fraction t = a[k][j];
                a[k][j] = a[p][j];
                a[p][j] = t;
            }
        }
        det = product(det, a[k][k]);
        Fraction inv = {a[k][k].b, a[k][k].a};
        for (size_t j = k; j < 4; ++j)
            a[k][j] = product(a[k][j], inv);
        for (size_t i = 0; i < 3; ++i) {
            if (i == k)
                continue;
            Fraction f = a[i][k];
            for (size_t j = k; j < 4; ++j) {
                Fraction t = product(f, a[k][j]), x = a[i][j];
                a[i][j] = reduced(x.a * t.b - x.b * t.a, x.b * t.b);
            }
        }
    }
    return det;
}

static void format_fraction(char *text, Fraction x)
{
    if (x.b == 1)
        snprintf(text, 64, "%lld", (long long)x.a);
    else
        snprintf(text, 64, "%lld/%lld", (long long)x.a, (long long)x.b);
}

static void compare_dense(MeshContext *ctx)
{
    uint32_t seed = 1234, digits[] = {0,1,2,3};
    for (size_t sample = 0; sample < 40; ++sample) {
        Fraction table[3][4];
        MeshNumberInput cells[9], b[3];
        for (size_t i = 0; i < 3; ++i)
            for (size_t j = 0; j < 4; ++j) {
                seed = seed * 1664525u + 1013904223u;
                int a = (int)((seed >> 8) % 7) - 3;
                int d = 1 + (int)(seed >> 31);
                table[i][j] = reduced(a,d);
                MeshNumberInput *x = j < 3 ? cells + 3 * i + j : b + i;
                *x = (MeshNumberInput){.numerator = {a < 0 ? -1 : a > 0, a != 0, digits + (a < 0 ? -a : a)},
                                       .denominator = {1, 1, digits + d}};
            }
        MeshBareissInput p = {3,cells,9};
        MeshValue *m = NULL, *v = rhs(ctx, b[0], b[1], b[2]);
        assert(mesh_value_import(ctx, "linear.bareiss@1", &p, sizeof p, &m) == MESH_OK);
        Fraction det = gaussian(table);
        char text[3][64];
        format_fraction(text[0], det);
        scalar(ctx, call(ctx, DET, m, NULL, MESH_OK), text[0]);
        if (!det.a)
            call(ctx, SOLVE, m, v, MESH_GUARANTEE);
        else {
            for (size_t i = 0; i < 3; ++i)
                format_fraction(text[i], table[i][3]);
            vector(ctx, call(ctx, SOLVE, m, v, MESH_OK), text[0], text[1], text[2]);
        }
        mesh_value_release(m);
        mesh_value_release(v);
    }
}

static void wide(MeshContext *ctx)
{
    uint32_t digits[] = {0,0,2};
    MeshNumberInput a[] = {Z(0),Z(0),Z(0), Z(0),Z(1),Z(0), Z(0),Z(0),Z(1)};
    a[0].numerator = (MeshIntegerInput){1,3,digits};
    MeshBareissInput p = {3,a,9};
    MeshValue *m = NULL, *v = rhs(ctx, Z(1), Z(-1), Z(0));
    assert(mesh_value_import(ctx, "linear.bareiss@1", &p, sizeof p, &m) == MESH_OK);
    scalar(ctx, call(ctx, DET, m, NULL, MESH_OK), "36893488147419103232");
    vector(ctx, call(ctx, SOLVE, m, v, MESH_OK), "1/36893488147419103232", "-1", "0");
    mesh_value_release(m);
    mesh_value_release(v);
}

int main(void)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    size_t before = mesh_context_usage(ctx).live_bytes;
    wide(ctx);
    compare_dense(ctx);
    rational(ctx);
    blocks(ctx);
    assert(mesh_context_usage(ctx).live_bytes == before);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle " SOLVE " inputs=4,4 domain=4 case=late-pivot checks=6");
    puts("registration_oracle " DET " inputs=4 domain=4 case=rational-determinant checks=2");
    puts("registration_oracle " BSOLVE " inputs=4,4 domain=4 case=two-right-hand-sides checks=6");
    puts("registration_oracle " APPLY " inputs=4,4 domain=4 case=shear checks=6");
    puts("registration_oracle " TRACE " inputs=4 domain=4 case=diagonal-sum checks=2");
    puts("registration_oracle " BDET " inputs=4 domain=4 case=block-product checks=2");
    return 0;
}
