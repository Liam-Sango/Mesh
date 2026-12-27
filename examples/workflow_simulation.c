#include <mesh/adapters/simulation.h>
#include <mesh/formats/grid.h>
static int grid_example(void);
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, base = {.numerator = {1, 1, &two}};
    const MeshRankOneFamilyInput model = {MESH_DOMAIN_Q, 1, 1, &base, &unit, &unit, &unit, unit};
    const MeshNumericVectorInput row = {MESH_DOMAIN_Q, 1, NULL, &unit};
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *c = NULL;
    MeshValue *family = NULL, *response = NULL, *vector = NULL, *observation = NULL, *range = NULL,
              *lo = NULL, *hi = NULL;
    MeshBlob a = {0}, b = {0}, witness_bits = {0};
    MeshValue *optimum = NULL, *witness = NULL, *energy = NULL, *energy_max = NULL, *energy_best = NULL;
    MeshBlob energy_text = {0};
    MeshApiStatus s = mesh_context_create(&cfg, &c);
    if (s == MESH_OK)
        s = mesh_simulation_family(c, &model, &family);
    if (s == MESH_OK)
        s = mesh_simulation_solve(c, family, NULL, &response);
    if (s == MESH_OK)
        s = mesh_value_import(c, "vector.number@1", &row, sizeof row, &vector);
    if (s == MESH_OK)
        s = mesh_simulation_observe(c, response, vector, NULL, &observation);
    const MeshAttr mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "both"};
    const MeshRequest request = {"function.extrema", &mode, 1};
    if (s == MESH_OK) {
        const MeshValue *args[] = {observation};
        s = mesh_call(c, &request, args, 1, NULL, &range);
    }
    if (s == MESH_OK)
        s = mesh_tuple_get(c, range, 0, &lo);
    if (s == MESH_OK)
        s = mesh_tuple_get(c, range, 1, &hi);
    if (s == MESH_OK)
        s = mesh_value_export(c, lo, "text/canonical", NULL, 0, &a);
    if (s == MESH_OK)
        s = mesh_value_export(c, hi, "text/canonical", NULL, 0, &b);
    const MeshAttr max_mode = {.key = "mode", .kind = MESH_ATTR_STRING, .as.string = "max_with_witness"};
    const MeshRequest max_request = {"function.extrema", &max_mode, 1};
    if (s == MESH_OK) {
        const MeshValue *args[] = {observation};
        s = mesh_call(c, &max_request, args, 1, NULL, &optimum);
    }
    if (s == MESH_OK)
        s = mesh_tuple_get(c, optimum, 1, &witness);
    if (s == MESH_OK)
        s = mesh_value_export(c, witness, "array/row-major-u64", NULL, 0, &witness_bits);
    const MeshRequest energy_request = {"system.energy", NULL, 0};
    if (s == MESH_OK) {
        const MeshValue *args[] = {response, vector};
        s = mesh_call(c, &energy_request, args, 2, NULL, &energy);
    }
    if (s == MESH_OK) {
        const MeshValue *args[] = {energy};
        s = mesh_call(c, &max_request, args, 1, NULL, &energy_max);
    }
    if (s == MESH_OK)
        s = mesh_tuple_get(c, energy_max, 0, &energy_best);
    if (s == MESH_OK)
        s = mesh_value_export(c, energy_best, "text/canonical", NULL, 0, &energy_text);
    /* Direct solves of the scalar systems 4x=1 and 2x=1. */
    int ok = s == MESH_OK && !strcmp(a.data, "1/4") && !strcmp(b.data, "1/2") &&
             !strcmp(energy_text.data, "1/4") && witness_bits.size == sizeof(uint64_t) &&
             *(const uint64_t *)witness_bits.data == 0;
    if (ok)
        printf("response range = [%s, %s]\n", (const char *)a.data, (const char *)b.data);
    else
        fprintf(stderr, "simulation failed: %s\n", mesh_status_string(s));
    mesh_blob_release(c, &energy_text);
    mesh_value_release(energy_best);
    mesh_value_release(energy_max);
    mesh_value_release(energy);
    mesh_blob_release(c, &witness_bits);
    mesh_value_release(witness);
    mesh_value_release(optimum);
    mesh_blob_release(c, &b);
    mesh_blob_release(c, &a);
    mesh_value_release(hi);
    mesh_value_release(lo);
    mesh_value_release(range);
    mesh_value_release(observation);
    mesh_value_release(vector);
    mesh_value_release(response);
    mesh_value_release(family);
    if (c && mesh_context_destroy(c) != MESH_OK)
        ok = 0;
    return ok && grid_example() ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* A 2x2 zero-boundary grid with [ -1, 2, -1 ] on each axis.
 * Dense action on the all-ones vector is [2,2,2,2], hence sum 8. */
static int grid_example(void)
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
    cfg.budget.work_units = SIZE_MAX;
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
    return ok;
}
