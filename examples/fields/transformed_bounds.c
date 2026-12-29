/* Transform a local object box and clip its enclosing box to a workspace. */
#include "../common/example.h"

#include <mesh/formats/bounds.h>
#include <mesh/formats/structured_fields.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *local = NULL, *workspace = NULL, *transform = NULL, *world = NULL, *clipped = NULL;
    MeshValue *endpoint = NULL;
    const uint32_t one = 1, two = 2, three = 3, five = 5;
    const MeshNumberInput z = {0}, a = EX_NUMBER(one), b = EX_NUMBER(two);
    const MeshNumberInput c = EX_NUMBER(three), e = EX_NUMBER(five);
    const MeshNumberInput minus_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput local_lo[] = {z, z, minus_one}, local_hi[] = {b, a, a};
    const MeshNumberInput work_lo[] = {z, a, z}, work_hi[] = {e, b, b};
    const MeshBoxInput local_box = {MESH_DOMAIN_Q, 3, local_lo, local_hi};
    const MeshBoxInput work_box = {MESH_DOMAIN_Q, 3, work_lo, work_hi};
    /* Rotate a quarter turn around z, then translate by (3, 0, 1). */
    const MeshAffine3Input placement = {
        .domain = MESH_DOMAIN_Q,
        .matrix = {z, minus_one, z, a, z, z, z, z, a},
        .bias = {c, z, a},
    };

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "bounds.box@1", &local_box, sizeof local_box, &local));
    EX_TRY(mesh_value_import(ctx, "bounds.box@1", &work_box, sizeof work_box, &workspace));
    EX_TRY(mesh_value_import(ctx, "geometry.affine3@1", &placement, sizeof placement, &transform));
    EX_TRY(example_call(ctx, "geometry.aabb_transform", NULL, 0,
                        (const MeshValue *[]){transform, local}, 2, &world));
    EX_TRY(example_call(ctx, "bounds.intersect", NULL, 0,
                        (const MeshValue *[]){world, workspace}, 2, &clipped));

    /* (3-y, x, 1+z) gives [2,3] x [0,2] x [0,2] before clipping. */
    const char *const expected[][2] = {{"2", "3"}, {"1", "2"}, {"0", "2"}};
    for (uint64_t axis = 0; axis < 3; ++axis) {
        for (unsigned upper = 0; upper < 2; ++upper) {
            const MeshAttr attrs[] = {
                {.key = "axis", .kind = MESH_ATTR_U64, .as.u64 = axis},
                {.key = "upper", .kind = MESH_ATTR_BOOL, .as.boolean = upper != 0},
            };
            EX_TRY(example_call(ctx, "bounds.endpoint", attrs, 2,
                                (const MeshValue *[]){clipped}, 1, &endpoint));
            EX_TRY(example_expect_text(ctx, endpoint, expected[axis][upper]));
            mesh_value_release(endpoint);
            endpoint = NULL;
        }
    }
    puts("The clipped world bounds are [2,3] × [1,2] × [0,2].");

cleanup:
    mesh_value_release(endpoint);
    mesh_value_release(clipped);
    mesh_value_release(world);
    mesh_value_release(transform);
    mesh_value_release(workspace);
    mesh_value_release(local);
    return example_finish(ctx, status);
}
