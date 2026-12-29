#include "../common/example.h"
#include <mesh/adapters/simulation.h>

/* Both the positive response and its square peak at z=-1 (bit zero). */
static MeshApiStatus check_maximum(MeshContext *ctx, const MeshValue *observable, const char *expected)
{
    MeshValue *optimum = NULL, *value = NULL, *witness = NULL;
    MeshBlob bits = {0};
    MeshApiStatus status;
    EX_TRY(mesh_simulation_extrema(ctx, observable, "max_with_witness", NULL, &optimum));
    EX_TRY(mesh_tuple_get(ctx, optimum, 0, &value));
    EX_TRY(mesh_tuple_get(ctx, optimum, 1, &witness));
    EX_TRY(example_expect_text(ctx, value, expected));
    EX_TRY(mesh_value_export(ctx, witness, "array/row-major-u64", NULL, 0, &bits));
    const uint64_t negative_sign = 0;
    EX_CHECK(bits.size == sizeof negative_sign && !memcmp(bits.data, &negative_sign, sizeof negative_sign));

cleanup:
    mesh_blob_release(ctx, &bits);
    mesh_value_release(witness);
    mesh_value_release(value);
    mesh_value_release(optimum);
    return status;
}

int main(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = EX_NUMBER(one), base = EX_NUMBER(two);
    const MeshRankOneFamilyInput model = {MESH_DOMAIN_Q, 1, 1, &base, &unit, &unit, &unit, unit};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Q, 1, NULL, &unit};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *ctx = NULL;
    MeshValue *family = NULL, *response = NULL, *vector = NULL, *observation = NULL;
    MeshValue *range = NULL, *lo = NULL, *hi = NULL, *energy = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(&cfg, &ctx));
    EX_TRY(mesh_simulation_family(ctx, &model, &family));
    EX_TRY(mesh_simulation_solve(ctx, family, NULL, &response));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &row, sizeof row, &vector));
    EX_TRY(mesh_simulation_observe(ctx, response, vector, NULL, &observation));

    /* The scalar equation (3+z)x=1 reduces to 4x=1 or 2x=1. */
    EX_TRY(mesh_simulation_extrema(ctx, observation, "both", NULL, &range));
    EX_TRY(mesh_tuple_get(ctx, range, 0, &lo));
    EX_TRY(mesh_tuple_get(ctx, range, 1, &hi));
    EX_TRY(example_expect_text(ctx, lo, "1/4"));
    EX_TRY(example_expect_text(ctx, hi, "1/2"));
    EX_TRY(check_maximum(ctx, observation, "1/2"));

    /* The unit row also describes the 1x1 quadratic form for energy x^2. */
    EX_TRY(mesh_simulation_energy(ctx, response, vector, NULL, &energy));
    EX_TRY(check_maximum(ctx, energy, "1/4"));
    puts("response range = [1/4, 1/2], maximum energy = 1/4");

cleanup:
    mesh_value_release(energy);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(range);
    mesh_value_release(observation);
    mesh_value_release(vector);
    mesh_value_release(response);
    mesh_value_release(family);
    return example_finish(ctx, status);
}
