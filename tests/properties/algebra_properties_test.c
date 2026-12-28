#include "property_cases.h"

#define SIGNED "S78.convolution.integer.v1"
#define FIRST "S78.convolution.p2013265921.v1"
#define SECOND "S78.convolution.p1811939329.v1"
#define SERIES "S77.series.multiply.v1"

typedef struct {
    const char *pin;
    MeshRequest request;
    int64_t modulus;
} Convolution;

static const Convolution convolutions[] = {
    {SIGNED, {"signal.convolve_integer", NULL, 0}, 0},
    {FIRST, {"signal.convolve_p2013265921", NULL, 0}, INT64_C(2013265921)},
    {SECOND, {"signal.convolve_p1811939329", NULL, 0}, INT64_C(1811939329)},
};

static void convolution_case(PropertyCase *test, MeshContext *ctx)
{
    /* 1, 2, 3 and lengths on each side of a transform size transition. */
    const size_t lengths[] = {1, 2, 3, 4, 5, 8, 9, 16, 17};
    const size_t n = lengths[test->index % (sizeof lengths / sizeof *lengths)];
    const size_t m = lengths[property_draw(test, sizeof lengths / sizeof *lengths)];
    const size_t count = n + m - 1;
    int64_t a[17], b[17], reverse_a[17], reverse_b[17], schoolbook[33] = {0};
    for (size_t i = 0; i < n; ++i)
        reverse_a[n - i - 1] = a[i] = 97 * (int64_t)property_draw(test, 2001) - 97000;
    for (size_t j = 0; j < m; ++j)
        reverse_b[m - j - 1] = b[j] = 93 * (int64_t)property_draw(test, 2001) - 93000;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j)
            schoolbook[i + j] += a[i] * b[j];

    MeshValue *x = property_vector(test, ctx, MESH_DOMAIN_Z, a, NULL, n);
    MeshValue *y = property_vector(test, ctx, MESH_DOMAIN_Z, b, NULL, m);
    MeshValue *rx = property_vector(test, ctx, MESH_DOMAIN_Z, reverse_a, NULL, n);
    MeshValue *ry = property_vector(test, ctx, MESH_DOMAIN_Z, reverse_b, NULL, m);
    const MeshValue *operands[] = {x, y}, *changed[] = {ry, rx};
    for (size_t f = 0; f < sizeof convolutions / sizeof *convolutions; ++f) {
        const Convolution *kernel = convolutions + f;
        int64_t expected[33], reversed[33];
        for (size_t k = 0; k < count; ++k) {
            int64_t v = schoolbook[k];
            if (kernel->modulus) {
                v %= kernel->modulus;
                if (v < 0)
                    v += kernel->modulus;
            }
            reversed[count - 1 - k] = expected[k] = v;
        }
        MeshValue *out = property_call(test, ctx, kernel->pin, &kernel->request,
                                       operands, 2, NULL, MESH_OK);
        property_expect_metadata(test, out, "vector.number@1", MESH_DOMAIN_Z, MESH_PRECISION_EXACT);
        property_expect_integers(test, ctx, out, expected, count);
        mesh_value_release(out);
        /* Reversing both factors reverses the product, including when we swap the operands. */
        out = property_call(test, ctx, NULL, &kernel->request, changed, 2, NULL, MESH_OK);
        property_expect_integers(test, ctx, out, reversed, count);
        mesh_value_release(out);
    }
    mesh_value_release(ry);
    mesh_value_release(rx);
    mesh_value_release(y);
    mesh_value_release(x);
}

static void series_case(PropertyCase *test, MeshContext *ctx)
{
    const size_t n = 1 + property_draw(test, 9), prefix = 1 + property_draw(test, (uint32_t)n);
    const uint32_t da = 2 + property_draw(test, 4), db = 2 + property_draw(test, 4);
    const uint32_t denominator = da * db;
    int64_t a[9], b[9], schoolbook[9] = {0};
    uint32_t a_den[9], b_den[9];
    for (size_t i = 0; i < n; ++i) {
        a[i] = (int64_t)property_draw(test, 9) - 4;
        b[i] = (int64_t)property_draw(test, 9) - 4;
        a_den[i] = da;
        b_den[i] = db;
    }
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n - i; ++j)
            schoolbook[i + j] += a[i] * b[j];

    const MeshRequest request = {"series.multiply", NULL, 0};
    for (size_t run = 0; run < 2; ++run) {
        const size_t count = run ? prefix : n;
        MeshValue *x = property_vector(test, ctx, MESH_DOMAIN_Q, a, a_den, count);
        MeshValue *y = property_vector(test, ctx, MESH_DOMAIN_Q, b, b_den, count);
        const MeshValue *operands[] = {x, y};
        MeshValue *out = property_call(test, ctx, run ? NULL : SERIES, &request, operands, 2, NULL, MESH_OK);
        property_expect_exact_vector(test, out, MESH_DOMAIN_Q, count);
        /* Removing high terms leaves all coefficients below the truncation unchanged. */
        for (size_t k = 0; k < count; ++k)
            property_expect_entry(test, ctx, out, k, schoolbook[k], denominator);
        mesh_value_release(out);
        mesh_value_release(y);
        mesh_value_release(x);
    }
}

static void range_transition(PropertyCase *test, MeshContext *ctx)
{
    const int64_t edge = convolutions[1].modulus * convolutions[2].modulus / 2;
    for (int64_t sign = -1; sign <= 1; sign += 2) {
        const int64_t inputs[] = {sign * edge, sign * (edge + 1)}, unit = 1;
        MeshValue *y = property_vector(test, ctx, MESH_DOMAIN_Z, &unit, NULL, 1);
        for (size_t i = 0; i < sizeof inputs / sizeof *inputs; ++i) {
            MeshValue *x = property_vector(test, ctx, MESH_DOMAIN_Z, inputs + i, NULL, 1);
            const MeshValue *operands[] = {x, y};
            MeshValue *out = property_call(test, ctx, SIGNED, &convolutions[0].request,
                                           operands, 2, NULL, i ? MESH_GUARANTEE : MESH_OK);
            if (out)
                property_expect_integers(test, ctx, out, inputs + i, 1);
            mesh_value_release(out);
            mesh_value_release(x);
        }
        mesh_value_release(y);
    }
}

int main(void)
{
    const uint32_t seed = UINT32_C(0xde198a1e);
    PropertyCase test = {seed, seed, 0, "convolution and series"};
    MeshContext *ctx = property_context(&test, SIZE_MAX);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    for (; test.index < 27; ++test.index) {
        convolution_case(&test, ctx);
        series_case(&test, ctx);
        property_expect_live(&test, ctx, live);
    }
    range_transition(&test, ctx);
    property_expect_live(&test, ctx, live);
    property_destroy(&test, ctx);
    printf("Algebra properties: seed=0x%08" PRIx32 ", %zu generated pairs and four range probes\n",
           seed, test.index);
    puts("registration_oracle " SIGNED " inputs=3,3 domain=3 case=seeded-schoolbook checks=27");
    puts("registration_oracle " FIRST " inputs=3,3 domain=3 case=seeded-schoolbook checks=27");
    puts("registration_oracle " SECOND " inputs=3,3 domain=3 case=seeded-schoolbook checks=27");
    puts("registration_oracle " SERIES " inputs=4,4 domain=4 case=seeded-rational-schoolbook checks=27");
    return 0;
}
