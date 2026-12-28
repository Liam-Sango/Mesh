#include "../harness/check.h"
#include <mesh/formats/process.h>
#include <inttypes.h>

int main(void)
{
    const char *pin = "S30.recurrence.term.v1";
    const int64_t coefficients[] = {2, -1, 3}, initial[] = {2, -3, 1};
    const MeshRecurrenceI64Input input = {3, coefficients, initial};
    MeshContext *ctx = NULL;
    MeshValue *model = NULL;
    TEST_STATUS(pin, mesh_context_create(NULL, &ctx), MESH_OK);
    TEST_STATUS(pin, mesh_value_import(ctx, "sequence.linear_recurrence@1", &input, sizeof input, &model),
                MESH_OK);

    /* Advance the small sequence directly, one index at a time. */
    int64_t terms[8] = {initial[0], initial[1], initial[2]};
    for (size_t i = 3; i < sizeof terms / sizeof *terms; ++i)
        terms[i] = 2 * terms[i - 3] - terms[i - 2] + 3 * terms[i - 1];

    MeshAttr n = {"n", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest request = {"sequence.term", &n, 1};
    const MeshValue *args[] = {model};
    for (size_t i = 0; i < sizeof terms / sizeof *terms; ++i) {
        n.as.u64 = i;
        MeshValue *term = NULL;
        TEST_STATUS(pin, mesh_call_specialist(ctx, pin, &request, args, 1, NULL, &term), MESH_OK);
        int64_t actual = 0;
        TEST_STATUS(pin, mesh_value_get_i64(ctx, term, &actual), MESH_OK);
        if (actual != terms[i]) {
            fprintf(stderr, "%s index %zu expected %" PRId64 ", got %" PRId64 "\n", pin, i, terms[i], actual);
            abort();
        }
        mesh_value_release(term);
    }
    /* For this order and input width the integer kernel reserves
     * 7(n + 1) + 4 bits. Index 7 fits the 62-bit cap and index 8 exceeds it. */
    n.as.u64 = 8;
    MeshValue *marker = model;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    TEST_STATUS(pin, mesh_call_specialist(ctx, pin, &request, args, 1, NULL, &marker), MESH_BUDGET);
    if (marker != model || mesh_context_usage(ctx).live_bytes != live) {
        fprintf(stderr, "%s changed output or ownership at the width limit\n", pin);
        abort();
    }
    mesh_value_release(model);
    TEST_STATUS(pin, mesh_context_destroy(ctx), MESH_OK);
    printf("registration_oracle %s inputs=3 domain=3 case=signed-third-order-iteration checks=%zu\n",
           pin, sizeof terms / sizeof *terms);
    return 0;
}
