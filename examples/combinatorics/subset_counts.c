#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Count configurations by the exact set of options they require.
     * The three option bits give eight masks, including the empty set. */
    const uint32_t counts[] = {1, 2, 0, 1, 3, 0, 2, 1};
    MeshNumberInput exact_counts[8] = {0};
    for (size_t mask = 0; mask < sizeof counts / sizeof counts[0]; ++mask)
        if (counts[mask])
            exact_counts[mask] = EX_NUMBER(counts[mask]);
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, 8, NULL, exact_counts};
    MeshContext *ctx = NULL;
    MeshValue *exact = NULL, *available = NULL, *restored = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &exact));
    /* A zeta entry counts every configuration that can use the available
     * options. Möbius inversion recovers the exact requirements. */
    EX_TRY(example_call(ctx, "subset.zeta", NULL, 0, (const MeshValue *[]){exact}, 1, &available));
    EX_TRY(example_call(ctx, "subset.mobius", NULL, 0, (const MeshValue *[]){available}, 1, &restored));
    for (size_t mask = 0; mask < sizeof counts / sizeof counts[0]; ++mask) {
        uint32_t total = 0;
        for (size_t required = 0; required < sizeof counts / sizeof counts[0]; ++required)
            if ((required & mask) == required)
                total += counts[required];
        char expected[16];
        snprintf(expected, sizeof expected, "%" PRIu32, total);
        EX_TRY(example_expect_entry(ctx, available, mask, expected));
        snprintf(expected, sizeof expected, "%" PRIu32, counts[mask]);
        EX_TRY(example_expect_entry(ctx, restored, mask, expected));
    }
    puts("The zeta transform answers all eight availability queries. Inversion recovers the exact counts.");

cleanup:
    mesh_value_release(restored);
    mesh_value_release(available);
    mesh_value_release(exact);
    return example_finish(ctx, status);
}
