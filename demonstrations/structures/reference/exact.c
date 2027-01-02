#include "exact.h"
#include <errno.h>

enum { LIMIT = 100000000 };

Q fraction(int64_t n, int64_t d)
{
    /* Two cross-products of reduced operands fit in int64_t. */
    CHECK(d > 0 && n != INT64_MIN);
    int64_t a = n < 0 ? -n : n, b = d;
    while (b) {
        int64_t r = a % b;
        a = b;
        b = r;
    }
    Q x = {n/a, d/a};
    CHECK(-LIMIT < x.n && x.n < LIMIT && x.d < LIMIT);
    return x;
}

Q integer(int n) { return fraction(n, 1); }
Q add(Q x, Q y) { return fraction(x.n*y.d + y.n*x.d, x.d*y.d); }
Q mul(Q x, Q y) { return fraction(x.n*y.n, x.d*y.d); }
Q sub(Q x, Q y) { return add(x, (Q){-y.n, y.d}); }
Q inv_pos(Q x) { return fraction(x.d, x.n); }
Q absq(Q x) { return x.n < 0 ? (Q){-x.n, x.d} : x; }
Q maxq(Q x, Q y) { return sub(x,y).n > 0 ? x : y; }
MeshNumberInput input(Q x) { return ratio((int)x.n, (unsigned)x.d); }

static Q checked_scalar(MeshValue *v, const char *expected)
{
    char text[64], *end;
    MeshBlob blob = {0};
    OK(mesh_value_export(ctx, v, "text/canonical", NULL, 0, &blob));
    CHECK(blob.size && blob.size < sizeof text);
    memcpy(text, blob.data, blob.size);
    size_t length = blob.size;
    mesh_blob_release(ctx, &blob);
    text[length] = '\0';
    if (expected)
        CHECK(length == strlen(expected) && !memcmp(text,expected,length));
    errno = 0;
    int64_t n = strtoll(text, &end, 10), d = 1;
    CHECK(!errno && end != text && n > -LIMIT && n < LIMIT);
    if (*end == '/') {
        char *den = end + 1;
        d = strtoll(den, &end, 10);
        CHECK(!errno && end != den && d > 0 && d < LIMIT);
    }
    CHECK(end == text + length);
    return fraction(n, d);
}

Q read_scalar(MeshValue *v)
{
    return checked_scalar(v, NULL);
}

int integral(Q x)
{
    CHECK(x.d == 1);
    return (int)x.n;
}

void checked_column(MeshValue *x, size_t n, Q *out, const char *const *want)
{
    for (size_t i = 0; i < n; ++i) {
        MeshAttr index = {.key="index", .kind=MESH_ATTR_U64, .as.u64=i};
        MeshValue *v = run("mesh.vector.entry.v1", "vector.entry", x, NULL,
                           &index, "scalar.rational@1");
        out[i] = checked_scalar(v, want ? want[i] : NULL);
        mesh_value_release(v);
    }
}

void read_column(MeshValue *x, size_t n, Q *out)
{
    checked_column(x, n, out, NULL);
}

/* Construct the rotation used in T07 from an endpoint difference and
 * a non-orthogonal reference. The square roots here are exact integers. */
static int direction(const Q in[3], Q out[3])
{
    Q square = integer(0);
    for (int i = 0; i < 3; ++i)
        square = add(square, mul(in[i],in[i]));
    if (!square.n)
        return 0;
    int length = 1;
    while (length < 16 && sub(integer(length*length),square).n < 0)
        ++length;
    CHECK(!sub(integer(length*length),square).n);
    for (int i = 0; i < 3; ++i)
        out[i] = mul(in[i],fraction(1,length));
    return 1;
}

int axes(const int delta[3], const int reference[3], Q frame[3][3])
{
    Q d[3], off[3], projection = integer(0);
    for (int i = 0; i < 3; ++i)
        d[i] = integer(delta[i]);
    if (!direction(d,frame[0]))
        return 0;
    for (int i = 0; i < 3; ++i)
        projection = add(projection,mul(frame[0][i],integer(reference[i])));
    for (int i = 0; i < 3; ++i)
        off[i] = sub(integer(reference[i]),mul(projection,frame[0][i]));
    if (!direction(off,frame[1]))
        return 0;
    for (int i = 0; i < 3; ++i) {
        int j = (i+1)%3, k = (i+2)%3;
        frame[2][i] = sub(mul(frame[0][j],frame[1][k]),mul(frame[0][k],frame[1][j]));
    }
    return 1;
}
