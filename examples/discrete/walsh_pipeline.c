/* Pull a Boolean score back through a coordinatewise stage and a mixing
 * stage (S09, S10, S23, S24). The pulled-back score has the original input labels. */
#include "../common/example.h"
#include <mesh/formats/discrete.h>
#include <mesh/formats/symbolic.h>

int main(void)
{
    const uint64_t input_axes[] = {0, 1, 2}, output_axes[] = {10, 20};
    const uint8_t truth_tables[] = {2, 1, 3}; /* x0, NOT x1, and constant one */
    const MeshUnaryInput coordinatewise = {3, input_axes, truth_tables};
    const uint64_t packed_rows[] = {3, 5}, bias = 0; /* z0 XOR z1 and z0 XOR z2 */
    const MeshAffineGF2Input mix = {2, 3, input_axes, output_axes, packed_rows, &bias};
    const uint64_t supports[] = {0, 1, 3};
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput coefficients[] = {EX_NUMBER(one), EX_NUMBER(two), EX_NUMBER(three)};
    const MeshSymbolicInput score = {2, 3, output_axes, supports, coefficients, MESH_DOMAIN_Z};

    MeshContext *ctx = NULL;
    MeshValue *unary = NULL, *diagonal = NULL, *mixing = NULL, *map = NULL, *image_size = NULL;
    MeshValue *polynomial = NULL, *spectrum = NULL, *pulled = NULL, *number = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "bool.unary_product@1", &coordinatewise, sizeof coordinatewise, &unary));
    EX_TRY(mesh_value_import(ctx, "bool.affine@1", &mix, sizeof mix, &mixing));
    EX_TRY(mesh_value_import(ctx, "polynomial.boolean_sparse@1", &score, sizeof score, &polynomial));
    /* Two unary coordinates vary independently and the third is constant. */
    EX_TRY(example_call(ctx, "map.image_count", NULL, 0, (const MeshValue *[]){unary}, 1, &image_size));
    int64_t actual_size;
    EX_TRY(mesh_value_get_i64(ctx, image_size, &actual_size));
    EX_CHECK(actual_size == 4);
    EX_TRY(example_call(ctx, "convert.affine", NULL, 0, (const MeshValue *[]){unary}, 1, &diagonal));
    EX_TRY(example_call(ctx, "map.compose", NULL, 0, (const MeshValue *[]){mixing, diagonal}, 2, &map));
    EX_TRY(example_call(ctx, "convert.walsh", NULL, 0, (const MeshValue *[]){polynomial}, 1, &spectrum));
    EX_TRY(example_call(ctx, "function.pullback", NULL, 0, (const MeshValue *[]){spectrum, map}, 2, &pulled));

    for (uint64_t assignment = 0; assignment < 8; ++assignment) {
        const uint64_t x[] = {assignment & 1, (assignment >> 1) & 1, (assignment >> 2) & 1};
        const uint64_t y[] = {x[0] ^ (1 - x[1]), x[0] ^ 1};
        const int64_t expected = (int64_t)(1 + 2 * y[0] + 3 * y[0] * y[1]);
        const MeshAttr at_x = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {x, 3}}};
        const MeshAttr at_y = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {y, 2}}};
        const MeshValue *functions[] = {polynomial, spectrum, pulled};
        for (size_t i = 0; i < 3; ++i) {
            int64_t actual;
            EX_TRY(example_call(ctx, "function.evaluate", i == 2 ? &at_x : &at_y, 1, &functions[i], 1, &number));
            EX_TRY(mesh_value_get_i64(ctx, number, &actual));
            EX_CHECK(actual == expected);
            mesh_value_release(number);
            number = NULL;
        }
    }
    puts("The pulled-back score agrees with the original on all eight input assignments.");

cleanup:
    mesh_value_release(number);
    mesh_value_release(pulled);
    mesh_value_release(spectrum);
    mesh_value_release(polynomial);
    mesh_value_release(map);
    mesh_value_release(image_size);
    mesh_value_release(mixing);
    mesh_value_release(diagonal);
    mesh_value_release(unary);
    return example_finish(ctx, status);
}
