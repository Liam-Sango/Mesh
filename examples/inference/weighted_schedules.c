/* Compile weighted scheduling constraints and reuse the circuit for sampling. */
#include "../common/example.h"

#include <mesh/formats/circuit.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *frontier = NULL, *circuit = NULL, *total = NULL, *sampler = NULL, *draw = NULL;
    MeshBlob sample = {0};
    const uint64_t labels[] = {10, 20, 30};
    const size_t arities[] = {2, 2, 2}, forget_after[] = {1, 2, 2};
    const size_t adjacent[2][2] = {{0, 1}, {1, 2}};
    const uint8_t no_simultaneous[] = {1, 1, 1, 0};
    const MeshFrontierConstraint constraints[] = {
        {2, adjacent[0], 4, no_simultaneous}, {2, adjacent[1], 4, no_simultaneous},
    };
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput weights[] = {
        EX_NUMBER(one), EX_NUMBER(two), EX_NUMBER(one), EX_NUMBER(three), EX_NUMBER(one), EX_NUMBER(one),
    };
    const MeshFrontierInput input = {3, labels, arities, weights, forget_after, 2, constraints};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "frontier@1", &input, sizeof input, &frontier));
    EX_TRY(example_call(ctx, "frontier.compile", NULL, 0, (const MeshValue *[]){frontier}, 1, &circuit));
    EX_TRY(example_call(ctx, "circuit.total", NULL, 0, (const MeshValue *[]){circuit}, 1, &total));
    /* The allowed schedules 000, 001, 010, 100, 101 have masses 1, 1, 3, 2, 2. */
    EX_TRY(example_expect_text(ctx, total, "9"));
    EX_TRY(example_call(ctx, "circuit.prepare", NULL, 0, (const MeshValue *[]){circuit}, 1, &sampler));

    /* Fixed tape for a reproducible demonstration. For random draws supply
     * fresh fair independent bits, appending and replaying on MESH_BUFFER_SMALL. */
    const uint64_t bits[32] = {0};
    MeshAttr tape = {.key = "bits", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, 2}};
    status = example_call(ctx, "circuit.sample", &tape, 1, (const MeshValue *[]){sampler}, 1, &draw);
    EX_CHECK(status == MESH_BUFFER_SMALL && draw == NULL);
    tape.as.u64_list.length = sizeof bits / sizeof bits[0];
    EX_TRY(example_call(ctx, "circuit.sample", &tape, 1, (const MeshValue *[]){sampler}, 1, &draw));
    EX_TRY(mesh_value_export(ctx, draw, "array/row-major-u64", NULL, 0, &sample));
    uint64_t result[5];
    EX_CHECK(sample.size == sizeof result);
    memcpy(result, sample.data, sizeof result);
    /* The first two entries give bits consumed and a bound on expected consumption. */
    EX_CHECK(result[0] > 2 && result[0] <= tape.as.u64_list.length && result[1] > 0);
    EX_CHECK(result[2] == 0 && result[3] == 0 && result[4] == 0);
    printf("Total schedule weight is 9. The all-zero tape selects (0,0,0) using %" PRIu64 " bits.\n", result[0]);

cleanup:
    mesh_blob_release(ctx, &sample);
    mesh_value_release(draw);
    mesh_value_release(sampler);
    mesh_value_release(total);
    mesh_value_release(circuit);
    mesh_value_release(frontier);
    return example_finish(ctx, status);
}
