/* Independent small-model checks for rational fields, moments and transforms. */
#include "property_cases.h"

#include <mesh/formats/moments.h>
#include <mesh/formats/structured_fields.h>

static MeshNumberInput small_integer(int value, uint32_t *limb)
{
    MeshNumberInput number = {0};
    if (value) {
        *limb = (uint32_t)(value < 0 ? -value : value);
        number.numerator = (MeshIntegerInput){value < 0 ? -1 : 1, 1, limb};
    }
    return number;
}

/* Integrating affine cells is exactly the sum of their trapezoid areas.
 * Compute each cell's own endpoint values even at a discontinuous join. */
static void field_case(PropertyCase *test, MeshContext *ctx, size_t *checks)
{
    /* Leave room for both integral orientations in a 32-bit work budget. */
    enum { MAX_CELLS = SIZE_MAX <= UINT32_MAX ? 3 : 5 };
    const size_t count = 1 + test->index % MAX_CELLS;
    uint32_t bounds[MAX_CELLS + 1], coefficients[MAX_CELLS][2];
    MeshNumberInput points[MAX_CELLS + 1];
    MeshPolynomialTermInput terms[MAX_CELLS][2];
    MeshUnivariateInput cells[MAX_CELLS];
    int x = -4;
    int64_t area_twice = 0;
    points[0] = small_integer(x, &bounds[0]);
    for (size_t i = 0; i < count; ++i) {
        const int next = x + 1 + (int)property_draw(test, 4);
        const int intercept = 1 + (int)property_draw(test, 7);
        const int slope = (i % 2 ? -1 : 1) * (1 + (int)property_draw(test, 5));
        points[i + 1] = small_integer(next, &bounds[i + 1]);
        terms[i][0] = (MeshPolynomialTermInput){0, small_integer(intercept, &coefficients[i][0])};
        terms[i][1] = (MeshPolynomialTermInput){1, small_integer(slope, &coefficients[i][1])};
        cells[i] = (MeshUnivariateInput){MESH_DOMAIN_Q, 2, terms[i]};
        const int64_t width = (int64_t)next - x;
        const int64_t endpoint_sum = (int64_t)x + next;
        const int64_t height_sum = 2 * (int64_t)intercept + (int64_t)slope * endpoint_sum;
        area_twice += width * height_sum;
        x = next;
    }
    const MeshPiecewisePolynomialInput input = {MESH_DOMAIN_Q, count, points, cells};
    MeshValue *field = property_import(test, ctx, "field.piecewise_polynomial@1", &input, sizeof input);
    MeshValue *lo = property_import(test, ctx, "scalar.rational@1", points, sizeof *points);
    MeshValue *hi = property_import(test, ctx, "scalar.rational@1", points + count, sizeof *points);
    const MeshRequest request = {"calculus.definite_integral", NULL, 0};
    for (int reverse = 0; reverse <= 1; ++reverse) {
        const MeshValue *args[] = {field, reverse ? hi : lo, reverse ? lo : hi};
        MeshValue *result = property_call(test, ctx, "S42.piecewise.integral.q.v1", &request,
                                          args, 3, NULL, MESH_OK);
        property_expect_fraction(test, ctx, result, reverse ? -area_twice : area_twice, 2, 0);
        ++*checks;
        mesh_value_release(result);
    }
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(field);
}

/* Draw without replacement from two categories. Enumerate labelled samples
 * directly, then transform the observations before computing mixed moments.
 * Mesh takes the opposite route, transforming a table of moments. */
static void population_case(PropertyCase *test, MeshContext *ctx, size_t *checks)
{
    const unsigned n = 3 + property_draw(test, 6);
    const uint64_t first = property_draw(test, n + 1);
    const uint64_t sizes[] = {first, n - first};
    const MeshPopulationInput input = {2, property_draw(test, n + 1), sizes};
    MeshValue *population = property_import(test, ctx, "population@1", &input, sizeof input);
    const MeshAttr degree = {"order", MESH_ATTR_U64, {.u64 = 2}};
    const MeshRequest moments = {"population.moments", &degree, 1};
    const MeshValue *source = population;
    MeshValue *raw = property_call(test, ctx, "S65.population.moments.v1", &moments,
                                   &source, 1, NULL, MESH_OK);
    mesh_value_release(population);

    int a[6];
    uint32_t limbs[6];
    MeshNumberInput coefficients[6];
    for (size_t i = 0; i < 6; ++i) {
        a[i] = (int)property_draw(test, 7) - 3;
        coefficients[i] = small_integer(a[i], &limbs[i]);
    }
    const MeshMomentTransferInput transfer = {2, 2, coefficients, coefficients + 4};
    MeshValue *map = property_import(test, ctx, "moments.transfer@1", &transfer, sizeof transfer);
    const MeshRequest apply = {"moments.apply", NULL, 0};
    const MeshValue *args[] = {raw, map};
    MeshValue *updated = property_call(test, ctx, "S91.moments.apply.v1", &apply, args, 2, NULL, MESH_OK);
    mesh_value_release(map);
    mesh_value_release(raw);

    const uint64_t orders[][2] = {{0, 0}, {1, 0}, {0, 1}, {2, 0}, {1, 1}, {0, 2}};
    int64_t totals[6] = {0};
    for (unsigned mask = 0; mask < (1u << n); ++mask) {
        int x = 0, y = 0;
        for (unsigned j = 0; j < n; ++j)
            if (mask & (1u << j)) {
                if (j < first)
                    ++x;
                else
                    ++y;
            }
        if ((uint64_t)(x + y) != input.sample)
            continue;
        const int u = a[0] * x + a[1] * y + a[4];
        const int v = a[2] * x + a[3] * y + a[5];
        const int obs[] = {1, u, v, u * u, u * v, v * v};
        for (size_t k = 0; k < 6; ++k)
            totals[k] += obs[k];
    }
    property_check(test, totals[0] > 0, "sample enumeration", "no labelled samples");
    const MeshValue *table = updated;
    for (size_t k = 0; k < 6; ++k) {
        const MeshAttr attr = {"orders", MESH_ATTR_U64_LIST, {.u64_list = {orders[k], 2}}};
        const MeshRequest get = {"moments.get", &attr, 1};
        MeshValue *entry = property_call(test, ctx, "S91.moments.get.v1", &get, &table, 1, NULL, MESH_OK);
        property_expect_fraction(test, ctx, entry, totals[k], totals[0], k);
        ++*checks;
        mesh_value_release(entry);
    }
    mesh_value_release(updated);
}

/* Check Haar point queries on a transformed table against direct subset
 * enumeration on the original rational data, with no inverse transform. */
static void transform_case(PropertyCase *test, MeshContext *ctx, size_t *checks)
{
    const size_t length = (size_t)1 << (test->index % 6);
    int64_t values[32];
    uint32_t denominators[32];
    for (size_t i = 0; i < length; ++i) {
        values[i] = (int)property_draw(test, 19) - 9;
        denominators[i] = 3;
    }
    MeshValue *vector = property_vector(test, ctx, MESH_DOMAIN_Q, values, denominators, length);
    const MeshRequest zeta = {"subset.zeta", NULL, 0};
    const MeshValue *input = vector;
    MeshValue *sums = property_call(test, ctx, "S94.subset.zeta.v1", &zeta, &input, 1, NULL, MESH_OK);
    mesh_value_release(vector);
    const MeshRequest analyze = {"haar.analyze", NULL, 0};
    input = sums;
    MeshValue *haar = property_call(test, ctx, "S80.haar.analyze.v1", &analyze, &input, 1, NULL, MESH_OK);
    mesh_value_release(sums);
    input = haar;
    for (size_t i = 0; i < length; ++i) {
        int64_t expected = 0;
        for (size_t j = 0; j < length; ++j)
            if ((j & i) == j)
                expected += values[j];
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
        const MeshRequest point = {"haar.point", &index, 1};
        MeshValue *result = property_call(test, ctx, "S80.haar.point.v1", &point, &input, 1, NULL, MESH_OK);
        property_expect_fraction(test, ctx, result, expected, 3, i);
        ++*checks;
        mesh_value_release(result);
    }
    mesh_value_release(haar);
}

int main(void)
{
    const uint32_t seed = UINT32_C(0x57e71004);
    PropertyCase test = {seed, seed, 0, "rational representations"};
    size_t field_checks = 0, population_checks = 0, transform_checks = 0;
    for (; test.index < 30; ++test.index) {
        /* Work accumulates even after values are released. Give each case
         * an independent budget so the full sequence fits on 32-bit hosts. */
        MeshContext *ctx = property_context(&test, SIZE_MAX);
        const size_t live = mesh_context_usage(ctx).live_bytes;
        field_case(&test, ctx, &field_checks);
        property_expect_live(&test, ctx, live);
        population_case(&test, ctx, &population_checks);
        property_expect_live(&test, ctx, live);
        transform_case(&test, ctx, &transform_checks);
        property_expect_live(&test, ctx, live);
        property_destroy(&test, ctx);
    }
    printf("Rational representations: seed=0x%08" PRIx32 ", %zu field, population and transform cases\n",
           seed, test.index);
    printf("registration_oracle S42.piecewise.integral.q.v1 inputs=4,4,4 domain=4 "
           "case=oriented-trapezoids checks=%zu\n", field_checks);
    printf("registration_oracle S91.moments.get.v1 inputs=4 domain=4 "
           "case=enumerated-affine-population checks=%zu\n", population_checks);
    printf("registration_oracle S80.haar.point.v1 inputs=4 domain=4 "
           "case=enumerated-subset-haar checks=%zu\n", transform_checks);
    return 0;
}
