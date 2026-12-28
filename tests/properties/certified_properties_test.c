#include "property_cases.h"

#include <mesh/formats/bounds.h>

#define QUADRATURE "S96.quadrature.integrate.v1"
#define CHEBYSHEV "S84.chebyshev.evaluate.v1"
#define AFFINE "S43.box.affine.v1"
#define ENDPOINT "S43.box.endpoint.v1"

static void quadrature_case(PropertyCase *test, MeshContext *ctx)
{
    const size_t dimensions = 1 + property_draw(test, 3), terms = 1 + property_draw(test, 3);
    const size_t factors = dimensions * terms;
    int64_t headers[36] = {0}, coefficients[54] = {0}, lengths[3];
    int64_t choices = 1, denominator = 1, volume = 1;
    for (size_t j = 0; j < dimensions; ++j) {
        lengths[j] = 1 + property_draw(test, 5);
        volume *= lengths[j];
        choices *= 3;
        denominator *= 6;
    }
    for (size_t i = 0; i < factors; ++i)
        for (size_t k = 0; k < 3; ++k)
            coefficients[6 * i + 2 * k] = (int64_t)property_draw(test, 11) - 5;

    /* Tensor Simpson integration is exact for these degree-two factors.
       Evaluate the dense sum at each grid point in {-1,0,1}^dimensions. */
    int64_t sum = 0;
    for (int64_t row = 0; row < choices; ++row) {
        int64_t t[3], id = row, weight = 1;
        for (size_t j = 0; j < dimensions; ++j) {
            t[j] = id % 3 - 1;
            weight *= t[j] ? 1 : 4;
            id /= 3;
        }
        for (size_t r = 0; r < terms; ++r) {
            int64_t product = 1;
            for (size_t j = 0; j < dimensions; ++j) {
                const int64_t *c = coefficients + 6 * (r * dimensions + j);
                product *= c[0] + c[2] * t[j] + c[4] * (2 * t[j] * t[j] - 1);
            }
            sum += weight * product;
        }
    }
    const MeshAttr axes = {"dimensions", MESH_ATTR_U64, {.u64 = dimensions}};
    const MeshRequest req = {"quadrature.integrate", &axes, 1};
    MeshValue *model = property_vector(test, ctx, MESH_DOMAIN_Q, coefficients, NULL, 6 * factors);
    for (size_t run = 0; run < 2; ++run) {
        /* Alter the interval origins while keeping each length and local model fixed. */
        for (size_t i = 0; i < factors; ++i) {
            const size_t j = i % dimensions;
            headers[4 * i] = (int64_t)j - 2 + 7 * (int64_t)run;
            headers[4 * i + 1] = headers[4 * i] + lengths[j];
        }
        MeshValue *boxes = property_vector(test, ctx, MESH_DOMAIN_Q, headers, NULL, 4 * factors);
        const MeshValue *inputs[] = {boxes, model};
        MeshValue *v = property_call(test, ctx, run ? NULL : QUADRATURE, &req, inputs, 2, NULL, MESH_OK);
        property_expect_exact_vector(test, v, MESH_DOMAIN_Q, 2);
        property_expect_entry(test, ctx, v, 0, sum * volume, denominator);
        property_expect_entry(test, ctx, v, 1, sum * volume, denominator);
        mesh_value_release(v);
        mesh_value_release(boxes);
    }
    mesh_value_release(model);
}

static void chebyshev_case(PropertyCase *test, MeshContext *ctx)
{
    /* Infinite geometric Chebyshev model with A r^k, r = ±1/2.
       Perturb the degree-two coefficient by +1/4 and allow exactly that error. */
    const int64_t ratio_sign = test->index % 2 ? -1 : 1;
    const int64_t amplitude = (1 + (int64_t)property_draw(test, 8)) * (test->index % 3 ? -1 : 1);
    const int64_t magnitude = amplitude < 0 ? -amplitude : amplitude;
    const int64_t twice_x = (int64_t)(test->index % 5) - 2;
    const uint32_t point_denominator = 2;
    int64_t model[] = {-1, 1, amplitude, ratio_sign, amplitude, 0, ratio_sign * amplitude, 0,
                       amplitude + 1, 1, ratio_sign * amplitude, 0};
    const uint32_t denominator[] = {1, 1, 1, 2, 1, 1, 2, 1, 4, 4, 8, 1};
    const int64_t twice_t2 = twice_x * twice_x - 2;
    const int64_t twice_t3 = twice_x * twice_x * twice_x - 3 * twice_x;
    const int64_t center16 = 16 * amplitude + 4 * ratio_sign * amplitude * twice_x +
                             2 * (amplitude + 1) * twice_t2 + ratio_sign * amplitude * twice_t3;
    const int64_t radius16 = 2 * magnitude + 4;
    /* Independent generating function A(1-r*x)/(1-2*r*x+r*r). */
    const int64_t true_num = amplitude * (4 - ratio_sign * twice_x);
    const int64_t true_den = 5 - 2 * ratio_sign * twice_x;
    property_check(test, (center16 - radius16) * true_den <= 16 * true_num &&
                         16 * true_num <= (center16 + radius16) * true_den,
                   CHEBYSHEV, "expected bounds do not enclose the analytic value");
    const MeshRequest req = {"chebyshev.evaluate", NULL, 0};
    MeshValue *point = property_vector(test, ctx, MESH_DOMAIN_Q, &twice_x, &point_denominator, 1);
    for (size_t run = 0; run < 2; ++run) {
        /* Understate the coefficient error by one quarter while preserving all dimensions. */
        if (run)
            model[9] = 0;
        MeshValue *polynomial = property_vector(test, ctx, MESH_DOMAIN_Q, model, denominator, 12);
        const MeshValue *inputs[] = {polynomial, point};
        MeshValue *v = property_call(test, ctx, CHEBYSHEV, &req, inputs, 2, NULL, run ? MESH_GUARANTEE : MESH_OK);
        if (v) {
            property_expect_exact_vector(test, v, MESH_DOMAIN_Q, 2);
            property_expect_entry(test, ctx, v, 0, center16 - radius16, 16);
            property_expect_entry(test, ctx, v, 1, center16 + radius16, 16);
        }
        mesh_value_release(v);
        mesh_value_release(polynomial);
    }
    mesh_value_release(point);
}

static MeshNumberInput dyadic_interval(int value, int denominator)
{
    const double x = (double)value / denominator;
    return (MeshNumberInput){.interval = {x, x}};
}

static void affine_case(PropertyCase *test, MeshContext *ctx)
{
    enum { COLUMNS = 3, ROWS = 2 };
    int a[COLUMNS], b[COLUMNS], matrix[ROWS * COLUMNS], bias[ROWS];
    MeshNumberInput lower[COLUMNS], upper[COLUMNS], weights[ROWS * COLUMNS], biases[ROWS];
    for (size_t i = 0; i < COLUMNS; ++i) {
        a[i] = (int)property_draw(test, 17) - 8;
        b[i] = a[i] + (int)property_draw(test, 9);
        lower[i] = dyadic_interval(a[i], 4);
        upper[i] = dyadic_interval(b[i], 4);
    }
    for (size_t i = 0; i < ROWS * COLUMNS; ++i) {
        matrix[i] = (int)property_draw(test, 13) - 6;
        weights[i] = dyadic_interval(matrix[i], 4);
    }
    for (size_t i = 0; i < ROWS; ++i) {
        bias[i] = (int)property_draw(test, 21) - 10;
        biases[i] = dyadic_interval(bias[i], 16);
    }
    const MeshBoxInput box = {MESH_DOMAIN_INTERVAL, COLUMNS, lower, upper};
    const MeshAffineBoundsInput map = {MESH_DOMAIN_INTERVAL, ROWS, COLUMNS, weights, biases, ROWS * COLUMNS, ROWS};
    MeshValue *v = property_import(test, ctx, "bounds.box@1", &box, sizeof box);
    MeshValue *m = property_import(test, ctx, "bounds.affine_map@1", &map, sizeof map);
    const MeshValue *inputs[] = {m, v};
    const MeshRequest apply = {"bounds.affine", NULL, 0};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;
    MeshValue *out = property_call(test, ctx, AFFINE, &apply, inputs, 2, &policy, MESH_OK);
    property_expect_metadata(test, out, "bounds.box@1", MESH_DOMAIN_INTERVAL, MESH_PRECISION_ENCLOSED);
    const MeshAttr past_end[] = {{"axis", MESH_ATTR_U64, {.u64 = ROWS}},
                                 {"upper", MESH_ATTR_BOOL, {.boolean = false}}};
    const MeshRequest get_past_end = {"bounds.endpoint", past_end, 2};
    const MeshValue *input = out;
    property_call(test, ctx, ENDPOINT, &get_past_end, &input, 1, &policy, MESH_INVALID);
    for (size_t row = 0; row < ROWS; ++row) {
        int lo = 0, hi = 0;
        for (unsigned corner = 0; corner < (1u << COLUMNS); ++corner) {
            int point = bias[row];
            for (size_t j = 0; j < COLUMNS; ++j)
                point += matrix[row * COLUMNS + j] * ((corner >> j) & 1u ? b[j] : a[j]);
            if (!corner || point < lo)
                lo = point;
            if (!corner || point > hi)
                hi = point;
        }
        for (unsigned end = 0; end < 2; ++end) {
            const MeshAttr at[] = {{"axis", MESH_ATTR_U64, {.u64 = row}},
                                   {"upper", MESH_ATTR_BOOL, {.boolean = end != 0}}};
            const MeshRequest get = {"bounds.endpoint", at, 2};
            MeshValue *value = property_call(test, ctx, ENDPOINT, &get, &input, 1, &policy, MESH_OK);
            property_expect_metadata(test, value, "scalar.interval@1", MESH_DOMAIN_INTERVAL, MESH_PRECISION_ENCLOSED);
            MeshInterval interval;
            property_status(test, ctx, "mesh_value_get_interval",
                            mesh_value_get_interval(ctx, value, &interval), MESH_OK);
            const double exact = (end ? hi : lo) / 16.0;
            /* Guard against both inward rounding and an uninformatively loose bound.
               The independent corner is an exactly representable dyadic. */
            const bool valid = interval.lower == interval.upper &&
                (end ? interval.lower >= exact && interval.lower - exact <= 0x1p-40
                     : interval.upper <= exact && exact - interval.upper <= 0x1p-40);
            if (!valid) {
                char detail[160];
                snprintf(detail, sizeof detail, "row=%zu upper=%u expected %a, got [%a, %a]",
                         row, end, exact, interval.lower, interval.upper);
                property_fail(test, ENDPOINT, detail);
            }
            mesh_value_release(value);
        }
    }
    mesh_value_release(out);
    mesh_value_release(m);
    mesh_value_release(v);
}

int main(void)
{
    const uint32_t seed = UINT32_C(0x756db8c1);
    PropertyCase test = {seed, seed, 0, "certified quadrature, series and interval bounds"};
    MeshContext *ctx = property_context(&test, SIZE_MAX);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    for (; test.index < 24; ++test.index) {
        quadrature_case(&test, ctx);
        chebyshev_case(&test, ctx);
        affine_case(&test, ctx);
        property_expect_live(&test, ctx, live);
    }
    property_destroy(&test, ctx);
    printf("Certified properties: seed=0x%08" PRIx32 ", %zu generated cases per route family\n", seed, test.index);
    puts("registration_oracle " QUADRATURE " inputs=4,4 domain=4 case=seeded-simpson-grid checks=48");
    puts("registration_oracle " CHEBYSHEV " inputs=4,4 domain=4 case=seeded-geometric-enclosures checks=48");
    puts("registration_oracle " AFFINE " inputs=7,7 domain=7 case=seeded-dyadic-corners checks=96");
    puts("registration_oracle " ENDPOINT " inputs=7 domain=7 case=seeded-dyadic-corners checks=96");
    return 0;
}
