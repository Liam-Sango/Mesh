#include "dense_poly_cases.h"

#define OBSERVE(OP, A, B, STATUS) \
    invoke(ctx, "S99.support." #OP ".v1", "support." #OP, A, B, NULL, STATUS)

static MeshValue *affine(MeshContext *ctx, MeshValue *child, MeshValue *map, MeshValue *direction,
                         MeshApiStatus expected)
{
    const MeshRequest req = {.operation_id = "support.affine"};
    const MeshValue *args[] = {child, map, direction};
    MeshValue *value = map;
    size_t live = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, "S99.support.affine.v1", &req, args, 3, NULL, &value) == expected);
    if (expected == MESH_OK)
        return value;
    assert(value == map && mesh_context_usage(ctx).live_bytes == live);
    return NULL;
}

int main(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    /* P = conv{(0,1),(2,0)}, Q = {0<=x,y<=2, x+y<=2}.
     * At u=(1,3), h_P=3 and h_Q=6. */
    MeshValue *points = coordinates(ctx, 4, (int[]){0,1,2,0}, NULL);
    MeshValue *box = coordinates(ctx, 7, (int[]){0,0,2,2,1,1,2}, NULL);
    MeshValue *u = coordinates(ctx, 2, (int[]){1,3}, NULL);
    MeshValue *p = OBSERVE(vertices, points, u, MESH_OK);
    MeshValue *q = OBSERVE(bounded, box, u, MESH_OK);
    mesh_value_release(u);
    mesh_value_release(box);
    MeshValue *sum = OBSERVE(sum, p, q, MESH_OK);
    MeshValue *hull = OBSERVE(hull, p, q, MESH_OK);
    mesh_value_release(q);
    expect_scalar(ctx, OBSERVE(value, p, NULL, MESH_OK), "3");
    expect_scalar(ctx, OBSERVE(value, sum, NULL, MESH_OK), "9");
    expect_scalar(ctx, OBSERVE(value, hull, NULL, MESH_OK), "6");
    mesh_value_release(sum);
    mesh_value_release(hull);

    /* Map (x,y) to x+2y-5. Both points map to -3. Pulling back
     * direction -2 gives (-2,-4), whose maximum is negative. */
    MeshValue *map = coordinates(ctx, 3, (int[]){1,2,-5}, NULL);
    MeshValue *v = coordinates(ctx, 1, (int[]){-2}, NULL);
    MeshValue *pulled = OBSERVE(pullback, map, v, MESH_OK);
    expect_scalar(ctx, entry(ctx, pulled, 0), "-2");
    expect_scalar(ctx, entry(ctx, pulled, 1), "-4");
    MeshValue *child = OBSERVE(vertices, points, pulled, MESH_OK);
    expect_scalar(ctx, OBSERVE(value, child, NULL, MESH_OK), "-4");
    OBSERVE(sum, p, child, MESH_GUARANTEE);
    OBSERVE(hull, child, p, MESH_GUARANTEE);
    affine(ctx, p, map, v, MESH_GUARANTEE);
    MeshValue *image = affine(ctx, child, map, v, MESH_OK);
    expect_scalar(ctx, OBSERVE(value, image, NULL, MESH_OK), "6");
    OBSERVE(hull, image, p, MESH_INVALID);
    OBSERVE(vertices, map, pulled, MESH_INVALID);
    OBSERVE(pullback, v, v, MESH_INVALID);
    mesh_value_release(image);
    mesh_value_release(child);
    mesh_value_release(pulled);
    mesh_value_release(v);
    mesh_value_release(map);
    mesh_value_release(points);
    mesh_value_release(p);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S99.support.vertices.v1 inputs=4,4 domain=4 case=negative-maximum checks=2");
    puts("registration_oracle S99.support.bounded.v1 inputs=4,4 domain=4 case=triangle checks=1");
    puts("registration_oracle S99.support.sum.v1 inputs=4,4 domain=4 case=pairwise-sums checks=1");
    puts("registration_oracle S99.support.hull.v1 inputs=4,4 domain=4 case=vertex-union checks=1");
    puts("registration_oracle S99.support.pullback.v1 inputs=4,4 domain=4 case=transpose checks=2");
    puts("registration_oracle S99.support.affine.v1 inputs=4,4,4 domain=4 case=translated-segment checks=1");
    puts("registration_oracle S99.support.value.v1 inputs=4 domain=4 case=observed-maxima checks=5");
    return 0;
}
