#include <mesh/formats/legacy.h>

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    const MeshGroupedBernoulli group = { .count = 3, .weight = 2, .probability = 0.25 };
    const MeshGroupedBernoulliInput input = { .bias = 1, .groups = &group, .group_count = 1 };
    const MeshRequest request = { .operation_id = "distribution.moments12" };
    MeshPolicy policy = mesh_policy_default();
    policy.precision = MESH_PRECISION_ENCLOSED;

    MeshContext *context = NULL;
    MeshValue *model = NULL;
    MeshValue *moments = NULL;
    MeshValue *mean_value = NULL;
    MeshValue *variance_value = NULL;
    MeshInterval mean = {0};
    MeshInterval variance = {0};

    MeshApiStatus status = mesh_context_create(NULL, &context);
    if (status == MESH_OK) {
        status = mesh_value_import(context, "legacy.fp_groups@1", &input, sizeof input, &model);
    }
    if (status == MESH_OK) {
        const MeshValue *const args[] = { model };
        status = mesh_call(context, &request, args, 1, &policy, &moments);
    }
    if (status == MESH_OK) {
        status = mesh_tuple_get(context, moments, 0, &mean_value);
    }
    if (status == MESH_OK) {
        status = mesh_tuple_get(context, moments, 1, &variance_value);
    }
    if (status == MESH_OK) {
        status = mesh_value_get_interval(context, mean_value, &mean);
    }
    if (status == MESH_OK) {
        status = mesh_value_get_interval(context, variance_value, &variance);
    }

    if (status == MESH_OK) {
        printf("Mean [%a, %a]\nVariance [%a, %a]\n", mean.lower, mean.upper,
               variance.lower, variance.upper);
    } else {
        const MeshDiagnostic diagnostic = mesh_context_diagnostic(context);
        fprintf(stderr, "Mesh %s\n", diagnostic.message != NULL ? diagnostic.message : mesh_status_string(status));
    }
    mesh_value_release(variance_value);
    mesh_value_release(mean_value);
    mesh_value_release(moments);
    mesh_value_release(model);
    if (context != NULL && mesh_context_destroy(context) != MESH_OK) {
        return EXIT_FAILURE;
    }
    /* For X=1+2B, B~Binomial(3,1/4), the mean is 1+2*3/4
     * and the variance is 4*3*(1/4)*(3/4). Reject loose enclosures. */
    if (status != MESH_OK)
        return EXIT_FAILURE;
    const int mean_ok = mean.lower <= 2.5 && 2.5 <= mean.upper && mean.upper - mean.lower < 1e-6;
    const int variance_ok = variance.lower <= 2.25 && 2.25 <= variance.upper &&
                            variance.upper - variance.lower < 1e-6;
    return mean_ok && variance_ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
