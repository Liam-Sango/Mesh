#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Describe x,y >= 0, x+y <= 2 both by its vertices and by
     * coordinate bounds followed by one inequality row [1,1,2]. */
    const uint32_t one = 1, two = 2, five = 5;
    const MeshNumberInput zero = {0};
    const MeshNumberInput vertices[] = {zero, zero, EX_NUMBER(two), zero, zero, EX_NUMBER(two)};
    const MeshNumberInput halfspaces[] = {
        zero, zero, EX_NUMBER(two), EX_NUMBER(two), EX_NUMBER(one), EX_NUMBER(one), EX_NUMBER(two)
    };
    /* Map (x,y) to x+2y-5 and ask for support in direction +1. */
    const MeshNumberInput map[] = {EX_NUMBER(one), EX_NUMBER(two), {.numerator = {-1, 1, &five}}};
    const MeshNumberInput direction[] = {EX_NUMBER(one)};
    const MeshNumericVectorInput points_input = {MESH_DOMAIN_Q, 6, NULL, vertices};
    const MeshNumericVectorInput region_input = {MESH_DOMAIN_Q, 7, NULL, halfspaces};
    const MeshNumericVectorInput map_input = {MESH_DOMAIN_Q, 3, NULL, map};
    const MeshNumericVectorInput direction_input = {MESH_DOMAIN_Q, 1, NULL, direction};
    MeshContext *ctx = NULL;
    MeshValue *points = NULL, *region = NULL, *affine = NULL, *query = NULL, *pulled = NULL;
    MeshValue *maximizer = NULL, *value = NULL, *child = NULL, *image = NULL, *maximum = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &points_input, sizeof points_input, &points));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &region_input, sizeof region_input, &region));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &map_input, sizeof map_input, &affine));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &direction_input, sizeof direction_input, &query));
    EX_TRY(example_call(ctx, "support.pullback", NULL, 0, (const MeshValue *[]){affine, query}, 2, &pulled));
    const MeshValue *lp_operands[] = {region, pulled};
    EX_TRY(example_call(ctx, "lp.maximize", NULL, 0, lp_operands, 2, &maximizer));
    EX_TRY(example_call(ctx, "lp.value", NULL, 0, lp_operands, 2, &value));
    EX_TRY(example_call(ctx, "support.vertices", NULL, 0, (const MeshValue *[]){points, pulled}, 2, &child));
    EX_TRY(example_call(ctx, "support.affine", NULL, 0, (const MeshValue *[]){child, affine, query}, 3, &image));
    EX_TRY(example_call(ctx, "support.value", NULL, 0, (const MeshValue *[]){image}, 1, &maximum));

    /* The explicit vertices score 0, 2, 4 before translation, and
     * -5, -3, -1 after translation. The last vertex attains both maxima. */
    EX_TRY(example_expect_entry(ctx, maximizer, 0, "0"));
    EX_TRY(example_expect_entry(ctx, maximizer, 1, "2"));
    EX_TRY(example_expect_text(ctx, value, "4"));
    EX_TRY(example_expect_text(ctx, maximum, "-1"));
    puts("The affine image has support -1 in direction +1, attained at the image of (0,2).");

cleanup:
    mesh_value_release(maximum);
    mesh_value_release(image);
    mesh_value_release(child);
    mesh_value_release(value);
    mesh_value_release(maximizer);
    mesh_value_release(pulled);
    mesh_value_release(query);
    mesh_value_release(affine);
    mesh_value_release(region);
    mesh_value_release(points);
    return example_finish(ctx, status);
}
