#include "../common/example.h"
#include <mesh/adapters/learning.h>

/* Solve the model once, then use the weights directly in the loss request. */
int main(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput u[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &two}}};
    const MeshNumberInput v[] = {{.numerator = {1, 1, &one}}, {.numerator = {1, 1, &one}}};
    const MeshRidgeDesignInput model = {MESH_DOMAIN_Q, 2, 2, 1, u, v, u, {.numerator = {1, 1, &one}}};
    MeshContext *c = NULL;
    MeshValue *d = NULL, *weights = NULL, *loss = NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 600000000;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(&config, &c));
    EX_TRY(mesh_learning_ridge(c, &model, &d));
    EX_TRY(mesh_learning_solve(c, d, NULL, &weights));
    EX_TRY(mesh_learning_loss(c, d, weights, NULL, &loss));
    /* At the minimum of 5(w1+w2-1)^2 + w1^2+w2^2, symmetry gives
     * w1=w2=w and stationarity gives 5(2w-1)+w=0. */
    EX_TRY(example_expect_entry(c, weights, 0, "5/11"));
    EX_TRY(example_expect_entry(c, weights, 1, "5/11"));
    EX_TRY(example_expect_text(c, loss, "5/11"));
    puts("ridge loss = 5/11");
cleanup:
    mesh_value_release(loss);
    mesh_value_release(weights);
    mesh_value_release(d);
    return example_finish(c, status);
}
