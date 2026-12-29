/* Convert a four-control XOR stage to a labelled map and count the inputs
 * admitted by linear constraints before and after the stage (S04, S11, S12). */
#include "../common/example.h"
#include <mesh/families/non_linear.h>
#include <mesh/formats/discrete.h>

int main(void)
{
    const MeshNonlinearMap stage = {.mask = {[3] = 8}}, identity = {0};
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 6}};
    const uint64_t axes[] = {0, 1, 2, 3, 4, 5}, equations[] = {10, 11, 12};
    const uint64_t source_left_row[] = {1}, source_right_row[] = {16}, target_row[] = {8};
    const uint64_t one = 1, zero = 0;
    const MeshConstraintsInput left = {1, 6, axes, equations, source_left_row, &one};
    const MeshConstraintsInput right = {1, 6, axes, equations + 1, source_right_row, &zero};
    const MeshConstraintsInput target = {1, 6, axes, equations + 2, target_row, &one};
    int64_t changed = 0, admitted = 0;
    for (unsigned x = 0; x < 64; ++x) {
        /* At width six, bits 4 and 5 join the parity of bits 0 and 1. */
        const unsigned control = (x ^ (x >> 4)) & 15u;
        const unsigned y = x ^ stage.mask[control];
        changed += x != y;
        admitted += (x & 17u) == 1 && (y & 8u) != 0;
    }

    MeshContext *ctx = NULL;
    MeshValue *legacy = NULL, *unchanged = NULL, *comparison = NULL, *difference = NULL;
    MeshValue *map = NULL, *a = NULL, *b = NULL, *src = NULL, *dst = NULL, *count = NULL;
    int64_t actual_changed, actual_admitted;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "legacy.nonlinear_map@1", &stage, sizeof stage, &legacy));
    EX_TRY(mesh_value_import(ctx, "legacy.nonlinear_map@1", &identity, sizeof identity, &unchanged));
    EX_TRY(example_call(ctx, "map.compare", &width, 1, (const MeshValue *[]){legacy, unchanged}, 2, &comparison));
    EX_TRY(mesh_tuple_get(ctx, comparison, 1, &difference));
    EX_TRY(mesh_value_get_i64(ctx, difference, &actual_changed));
    EX_CHECK(actual_changed == changed);
    EX_TRY(example_call(ctx, "convert.control_xor", &width, 1, (const MeshValue *[]){legacy}, 1, &map));
    EX_TRY(mesh_value_import(ctx, "bool.constraints@1", &left, sizeof left, &a));
    EX_TRY(mesh_value_import(ctx, "bool.constraints@1", &right, sizeof right, &b));
    EX_TRY(mesh_value_import(ctx, "bool.constraints@1", &target, sizeof target, &dst));
    EX_TRY(example_call(ctx, "constraints.intersect", NULL, 0, (const MeshValue *[]){a, b}, 2, &src));
    EX_TRY(example_call(ctx, "map.count_constraints", NULL, 0, (const MeshValue *[]){map, src, dst}, 3, &count));
    EX_TRY(mesh_value_get_i64(ctx, count, &actual_admitted));
    EX_CHECK(actual_admitted == admitted);
    printf("The stage changes %" PRId64 " inputs. %" PRId64 " meet both restrictions.\n",
           actual_changed, actual_admitted);

cleanup:
    mesh_value_release(count);
    mesh_value_release(src);
    mesh_value_release(dst);
    mesh_value_release(b);
    mesh_value_release(a);
    mesh_value_release(map);
    mesh_value_release(difference);
    mesh_value_release(comparison);
    mesh_value_release(unchanged);
    mesh_value_release(legacy);
    return example_finish(ctx, status);
}
