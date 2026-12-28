#include "../harness/check.h"
#include <mesh/formats/separated.h>
#include <inttypes.h>

int main(void)
{
    const char *pin = "S49.field.from_cp.v1";
    const uint64_t axes[] = {6, 14}, arities[] = {2, 2};
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const MeshNumberInput factors[] = {
        {.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}},
        {.numerator = {1, 1, &three}}, {.numerator = {1, 1, &four}},
        {.numerator = {1, 1, &two}}, {.numerator = {-1, 1, &one}},
        {.numerator = {1, 1, &two}}, {.numerator = {1, 1, &three}},
    };
    const MeshCpInput input = {MESH_DOMAIN_Q, axes, arities, 2, 2, factors, 8};
    MeshContext *ctx = NULL;
    MeshValue *function = NULL, *field = NULL, *samples = NULL;
    TEST_STATUS(pin, mesh_context_create(NULL, &ctx), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "function.cp@1", &input, sizeof input, &function), MESH_OK);
    const MeshValue *source[] = {function};
    const MeshAttr component = {"component", MESH_ATTR_U64, {.u64 = 17}};
    const MeshRequest wrap = {"convert.field", &component, 1};
    TEST_STATUS(pin, mesh_call_specialist(ctx, pin, &wrap, source, 1, NULL, &field), MESH_OK);
    mesh_value_release(function);

    const uint64_t points[] = {1, 1, 1, 0, 0, 1, 0, 0};
    const MeshAttr query[] = {
        component,
        {"points", MESH_ATTR_U64_LIST, {.u64_list = {points, 8}}},
        {"count", MESH_ATTR_U64, {.u64 = 4}},
    };
    const MeshRequest sample = {"field.sample_points", query, 3};
    const MeshValue *wrapped[] = {field};
    TEST_STATUS(pin, mesh_call(ctx, &sample, wrapped, 1, NULL, &samples), MESH_OK);
    /* (1,2) × (3,4) + (2,-1) × (2,3), in the sampled order. */
    const int64_t expected[] = {2 * 4 - 3, 2 * 3 - 2, 4 + 2 * 3, 3 + 2 * 2};
    MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest entry = {"vector.entry", &index, 1};
    test_vector_length(pin, samples, sizeof expected / sizeof *expected);
    const MeshValue *vector[] = {samples};
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        index.as.u64 = i;
        MeshValue *value = NULL;
        int64_t actual = 0;
        TEST_STATUS(pin, mesh_call(ctx, &entry, vector, 1, NULL, &value), MESH_OK);
        TEST_STATUS(pin, mesh_value_get_i64(ctx, value, &actual), MESH_OK);
        if (actual != expected[i]) {
            fprintf(stderr, "%s sample %zu expected %" PRId64 ", got %" PRId64 "\n",
                    pin, i, expected[i], actual);
            abort();
        }
        mesh_value_release(value);
    }

    mesh_value_release(samples);
    mesh_value_release(field);
    TEST_STATUS(pin, mesh_context_destroy(ctx), MESH_OK);
    printf("registration_oracle %s inputs=4 domain=4 case=labelled-two-term-field checks=%zu\n",
           pin, sizeof expected / sizeof *expected);
    return 0;
}
