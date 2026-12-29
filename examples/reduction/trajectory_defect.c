#include "../common/example.h"
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>

int main(void)
{
    /* A = [[1,0],[-1,1]], V = (1,0)^T and W = (1,1/2)^T.
     * W^T V = 1 and the scalar reduced operator W^T A V = 1/2. */
    const uint32_t one = 1, two = 2;
    const size_t rows_a[] = {0, 1, 3}, cols_a[] = {0, 0, 1};
    const size_t rows_v[] = {0, 1, 1}, rows_w[] = {0, 1, 2}, basis_cols[] = {0, 0};
    const MeshNumberInput a_values[] = {EX_NUMBER(one), {.numerator = {-1, 1, &one}}, EX_NUMBER(one)};
    const MeshNumberInput v_values[] = {EX_NUMBER(one)};
    const MeshNumberInput w_values[] = {
        EX_NUMBER(one), {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}}
    };
    const MeshNumberInput full_initial[] = {EX_NUMBER(two), EX_NUMBER(one)};
    const MeshNumberInput reduced_initial[] = {EX_NUMBER(two)};
    const MeshCsrInput a_input = {MESH_DOMAIN_Q, 2, 2, 3, rows_a, cols_a, 3, 3, a_values, 3};
    const MeshCsrInput v_input = {MESH_DOMAIN_Q, 2, 1, 1, rows_v, basis_cols, 3, 1, v_values, 1};
    const MeshCsrInput w_input = {MESH_DOMAIN_Q, 2, 1, 2, rows_w, basis_cols, 3, 2, w_values, 2};
    const MeshNumericVectorInput x_input = {MESH_DOMAIN_Q, 2, NULL, full_initial};
    const MeshNumericVectorInput z_input = {MESH_DOMAIN_Q, 1, NULL, reduced_initial};
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 2}};
    MeshContext *ctx = NULL;
    MeshValue *a = NULL, *v = NULL, *w = NULL, *x = NULL, *z = NULL;
    MeshValue *model = NULL, *lift = NULL, *bound = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.csr@1", &a_input, sizeof a_input, &a));
    EX_TRY(mesh_value_import(ctx, "linear.csr@1", &v_input, sizeof v_input, &v));
    EX_TRY(mesh_value_import(ctx, "linear.csr@1", &w_input, sizeof w_input, &w));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &x_input, sizeof x_input, &x));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &z_input, sizeof z_input, &z));
    EX_TRY(example_call(ctx, "reduced.build", NULL, 0, (const MeshValue *[]){a, v, w}, 3, &model));
    const MeshValue *trajectory[] = {model, x, z};
    EX_TRY(example_call(ctx, "reduced.lift", &steps, 1, trajectory, 3, &lift));
    EX_TRY(example_call(ctx, "reduced.error", &steps, 1, trajectory, 3, &bound));
    EX_TRY(example_expect_entry(ctx, lift, 0, "1/2"));
    EX_TRY(example_expect_entry(ctx, lift, 1, "0"));
    int64_t certificate;
    EX_TRY(mesh_value_get_i64(ctx, bound, &certificate));

    /* The full update keeps x[0] fixed and subtracts it from x[1].
     * With ||A||_inf=2 and D=(1/2,-1), E_next=2*E+|z|.
     * Store twice the reduced state so the final 1/2 is exact. */
    int full_second = 1, expected_bound = 1, twice_z = 4;
    for (uint64_t i = 0; i < steps.as.u64; ++i) {
        full_second -= 2;
        expected_bound = 2 * expected_bound + twice_z / 2;
        twice_z /= 2;
    }
    EX_CHECK(certificate == expected_bound);
    EX_CHECK(abs(4 - twice_z) <= 2 * certificate && abs(full_second) <= certificate);
    puts("After two steps, the lift is (1/2,0) with certified infinity error at most 9. The exact error is 3.");

cleanup:
    mesh_value_release(bound);
    mesh_value_release(lift);
    mesh_value_release(model);
    mesh_value_release(z);
    mesh_value_release(x);
    mesh_value_release(w);
    mesh_value_release(v);
    mesh_value_release(a);
    return example_finish(ctx, status);
}
