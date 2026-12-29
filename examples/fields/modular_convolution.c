/* Multiply two finite coefficient sequences modulo 998244353. */
#include "../common/example.h"

#include <mesh/formats/structured_numeric.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *left = NULL, *right = NULL, *product = NULL, *spectrum = NULL, *round_trip = NULL;
    MeshBlob coefficients = {0}, reconstructed = {0};
    enum { LEFT_SIZE = 8, RIGHT_SIZE = 9, PRODUCT_SIZE = LEFT_SIZE + RIGHT_SIZE - 1 };
    const uint32_t modulus = 998244353;
    const uint32_t a[LEFT_SIZE] = {4, 7, 5, 8, 2, 3, 1, 6};
    const uint32_t b[RIGHT_SIZE] = {1, modulus - 1, 2, 0, 1, 0, 2, modulus - 1, 1};
    const MeshModularSignalInput a_input = {LEFT_SIZE, a}, b_input = {RIGHT_SIZE, b};
    uint32_t reference[PRODUCT_SIZE] = {0};
    for (size_t i = 0; i < LEFT_SIZE; ++i)
        for (size_t j = 0; j < RIGHT_SIZE; ++j)
            reference[i + j] = (uint32_t)((reference[i + j] + (uint64_t)a[i] * b[j]) % modulus);

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "signal.modular@1", &a_input, sizeof a_input, &left));
    EX_TRY(mesh_value_import(ctx, "signal.modular@1", &b_input, sizeof b_input, &right));
    /* This input crosses the convolution's direct-product threshold. */
    EX_TRY(example_call(ctx, "signal.convolve", NULL, 0,
                        (const MeshValue *[]){left, right}, 2, &product));
    EX_TRY(mesh_value_export(ctx, product, "array/u32", NULL, 0, &coefficients));
    EX_CHECK(coefficients.size == sizeof reference);
    EX_CHECK(memcmp(coefficients.data, reference, sizeof reference) == 0);

    /* The 16-entry product also has a valid transform length. */
    const MeshAttr inverse = {.key = "inverse", .kind = MESH_ATTR_BOOL, .as.boolean = true};
    EX_TRY(example_call(ctx, "spectral.ntt", NULL, 0,
                        (const MeshValue *[]){product}, 1, &spectrum));
    EX_TRY(example_call(ctx, "spectral.ntt", &inverse, 1,
                        (const MeshValue *[]){spectrum}, 1, &round_trip));
    EX_TRY(mesh_value_export(ctx, round_trip, "array/u32", NULL, 0, &reconstructed));
    EX_CHECK(reconstructed.size == sizeof reference);
    EX_CHECK(memcmp(reconstructed.data, reference, sizeof reference) == 0);
    puts("All 16 convolution coefficients match direct products and survive an NTT round trip.");

cleanup:
    mesh_blob_release(ctx, &reconstructed);
    mesh_blob_release(ctx, &coefficients);
    mesh_value_release(round_trip);
    mesh_value_release(spectrum);
    mesh_value_release(product);
    mesh_value_release(right);
    mesh_value_release(left);
    return example_finish(ctx, status);
}
