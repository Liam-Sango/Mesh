#include <mesh/adapters/simulation.h>
#include <mesh/formats/grid.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A 2x2 zero-boundary grid with [ -1, 2, -1 ] on each axis.
 * Dense action on the all-ones vector is [2,2,2,2], hence sum 8. */
int main(void)
{
    const uint64_t ids[] = {10, 11}, arities[] = {2, 2};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, twice = {.numerator = {1, 1, &two}},
                          minus = {.numerator = {-1, 1, &one}};
    const MeshNumberInput factors[] = {unit, unit, unit, unit}, weights[] = {minus, twice, minus};
    const int64_t offsets[] = {-1, 0, 1};
    const MeshGridKernelAxis axes[] = {{10, 2, 3, offsets, weights, unit},
                                       {11, 2, 3, offsets, weights, unit}};
    const MeshGridKernelInput stencil = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, axes};
    const MeshCpInput cp = {MESH_DOMAIN_Q, ids, arities, 2, 1, factors, 4};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = 600000000;
    MeshContext *c = NULL;
    MeshValue *op = NULL, *v = NULL, *y = NULL, *sum = NULL;
    int64_t result = 0;
    MeshApiStatus s = mesh_context_create(&cfg, &c);
    if (s == MESH_OK)
        s = mesh_value_import(c, "linear.grid_stencil@1", &stencil, sizeof stencil, &op);
    if (s == MESH_OK)
        s = mesh_value_import(c, "function.cp@1", &cp, sizeof cp, &v);
    MeshRequest apply = {"linear.apply", NULL, 0};
    if (s == MESH_OK) {
        const MeshValue *args[] = {op, v};
        s = mesh_call(c, &apply, args, 2, NULL, &y);
    }
    MeshRequest reduce = {"function.contract", NULL, 0};
    if (s == MESH_OK) {
        const MeshValue *args[] = {v, y};
        s = mesh_call(c, &reduce, args, 2, NULL, &sum);
    }
    if (s == MESH_OK)
        s = mesh_value_get_i64(c, sum, &result);
    if (s != MESH_OK)
        fprintf(stderr, "grid: %s\n", mesh_status_string(s));
    int ok = s == MESH_OK && result == 8;
    mesh_value_release(sum);
    mesh_value_release(y);
    mesh_value_release(v);
    mesh_value_release(op);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    if (ok)
        puts("2x2 stencil action and sum: verified against dense result 8");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
