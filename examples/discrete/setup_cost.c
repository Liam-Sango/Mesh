/* Choose two settings and a shared mode to minimize setup cost.
 * Compare min-plus elimination (S33) with a separated optimization (S34). */
#include "../common/example.h"
#include <mesh/formats/separated.h>
#include <mesh/formats/structured_discrete.h>

int main(void)
{
    const uint64_t graph_axes[] = {10, 20, 30}, setting_axes[] = {10, 30}, arities[] = {2, 2};
    const size_t sizes[] = {2, 2, 2}, order[] = {0, 2, 1};
    const uint32_t x_by_mode[2][2] = {{5, 1}, {0, 4}}, y_by_mode[2][2] = {{4, 3}, {1, 6}};
    MeshNumberInput x_mode[4], mode_y[4], terms[8];
    unsigned minimum = UINT32_MAX;
    uint64_t best_mode = 0, best_x = 0, best_y = 0;
    for (uint64_t mode = 0; mode < 2; ++mode) {
        for (uint64_t option = 0; option < 2; ++option) {
            /* Scope (x, mode) varies mode fastest; (mode, y) varies y fastest. */
            x_mode[2 * option + mode] = x_by_mode[mode][option] ? EX_NUMBER(x_by_mode[mode][option]) : (MeshNumberInput){0};
            mode_y[2 * mode + option] = EX_NUMBER(y_by_mode[mode][option]);
            terms[4 * mode + option] = x_mode[2 * option + mode];
            terms[4 * mode + 2 + option] = mode_y[2 * mode + option];
        }
        for (uint64_t x = 0; x < 2; ++x) {
            for (uint64_t y = 0; y < 2; ++y) {
                const unsigned cost = x_by_mode[mode][x] + y_by_mode[mode][y];
                if (cost < minimum) {
                    minimum = cost;
                    best_mode = mode;
                    best_x = x;
                    best_y = y;
                }
            }
        }
    }
    const MeshFactorInput local[] = {{3, 4, x_mode}, {6, 4, mode_y}};
    const MeshFactorGraphInput graph = {MESH_DOMAIN_MINPLUS, 3, 2, 3, graph_axes, sizes, order, local};
    const MeshCpInput separated = {MESH_DOMAIN_MINPLUS, setting_axes, arities, 2, 2, terms, 8};
    const MeshAttr mode = {"mode", MESH_ATTR_STRING, {.string = "min_with_witness"}};

    MeshContext *ctx = NULL;
    MeshValue *factors = NULL, *tropical = NULL, *total = NULL, *minimum_tuple = NULL;
    MeshValue *cost_result = NULL, *term_result = NULL, *settings = NULL;
    MeshBlob point = {0};
    MeshApiStatus status;
    int64_t graph_cost, separated_cost, term;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "factor.graph@1", &graph, sizeof graph, &factors));
    EX_TRY(mesh_value_import(ctx, "function.cp_tropical@1", &separated, sizeof separated, &tropical));
    /* A min-plus sum eliminates choices by minimum, and factors combine by addition. */
    EX_TRY(example_call(ctx, "function.sum", NULL, 0, (const MeshValue *[]){factors}, 1, &total));
    EX_TRY(example_call(ctx, "function.extrema", &mode, 1, (const MeshValue *[]){tropical}, 1, &minimum_tuple));
    EX_TRY(mesh_tuple_get(ctx, minimum_tuple, 0, &cost_result));
    EX_TRY(mesh_tuple_get(ctx, minimum_tuple, 1, &term_result));
    EX_TRY(mesh_tuple_get(ctx, minimum_tuple, 2, &settings));
    EX_TRY(mesh_value_get_i64(ctx, total, &graph_cost));
    EX_TRY(mesh_value_get_i64(ctx, cost_result, &separated_cost));
    EX_TRY(mesh_value_get_i64(ctx, term_result, &term));
    EX_TRY(mesh_value_export(ctx, settings, "array/row-major-u64", NULL, 0, &point));
    const uint64_t expected_point[] = {best_x, best_y};
    EX_CHECK(graph_cost == (int64_t)minimum && separated_cost == graph_cost && term == (int64_t)best_mode);
    EX_CHECK(point.size == sizeof expected_point && memcmp(point.data, expected_point, sizeof expected_point) == 0);
    printf("Minimum setup cost %" PRId64 " at mode %" PRIu64 " with settings (%" PRIu64 ", %" PRIu64 ").\n",
           graph_cost, best_mode, best_x, best_y);

cleanup:
    mesh_blob_release(ctx, &point);
    mesh_value_release(settings);
    mesh_value_release(term_result);
    mesh_value_release(cost_result);
    mesh_value_release(minimum_tuple);
    mesh_value_release(total);
    mesh_value_release(tropical);
    mesh_value_release(factors);
    return example_finish(ctx, status);
}
