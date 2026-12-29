/* Fit an intercept and slope with exact sparse QR. */
#include "../common/example.h"

#include <mesh/formats/matrix.h>
#include <mesh/formats/qr.h>
#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *design = NULL, *schedule = NULL, *factor = NULL, *data = NULL, *fit = NULL, *norms = NULL;
    const size_t offsets[] = {0, 1, 3, 5}, columns[] = {0, 0, 1, 0, 1};
    const uint32_t one = 1, two = 2, four = 4;
    const MeshNumberInput a = EX_NUMBER(one), b = EX_NUMBER(two);
    const MeshNumberInput coefficients[] = {a, a, a, a, b};
    const MeshCsrInput rows = {MESH_DOMAIN_Q, 3, 2, 5, offsets, columns, 4, 5, coefficients, 5};
    const size_t order[] = {0, 1}, front_offsets[] = {0, 3, 6}, fronts[] = {0, 1, 2, 0, 1, 2};
    const size_t prior_offsets[] = {0, 0, 1}, prior_steps[] = {0};
    const MeshQrScheduleInput front_schedule = {3, 2, order, front_offsets, fronts, prior_offsets, prior_steps, 6, 1};
    const MeshNumberInput y[] = {a, b, EX_NUMBER(four)};
    const MeshNumericVectorInput observations = {MESH_DOMAIN_Q, 3, NULL, y};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.csr@1", &rows, sizeof rows, &design));
    EX_TRY(mesh_value_import(ctx, "linear.qr_schedule@1", &front_schedule, sizeof front_schedule, &schedule));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &observations, sizeof observations, &data));
    EX_TRY(example_call(ctx, "linear.qr_factor", NULL, 0,
                        (const MeshValue *[]){design, schedule}, 2, &factor));
    EX_TRY(example_call(ctx, "linear.qr_norms", NULL, 0, (const MeshValue *[]){factor}, 1, &norms));
    /* QR returns the squared norms of (1,1,1) and (-1,0,1). */
    EX_TRY(example_expect_entry(ctx, norms, 0, "3"));
    EX_TRY(example_expect_entry(ctx, norms, 1, "2"));
    EX_TRY(example_call(ctx, "linear.qr_solve", NULL, 0, (const MeshValue *[]){factor, data}, 2, &fit));
    /* Orthogonality of y-Ax to both design columns gives 3a+3b=7 and
     * 3a+5b=10 for intercept a and slope b. The residual is (1,-2,1)/6. */
    EX_TRY(example_expect_entry(ctx, fit, 0, "5/6"));
    EX_TRY(example_expect_entry(ctx, fit, 1, "3/2"));
    puts("The best-fit line through noisy data at x=0,1,2 is y=5/6+(3/2)x.");

cleanup:
    mesh_value_release(norms);
    mesh_value_release(fit);
    mesh_value_release(factor);
    mesh_value_release(data);
    mesh_value_release(schedule);
    mesh_value_release(design);
    return example_finish(ctx, status);
}
