#include "../common/example.h"
#include <mesh/formats/tensor.h>

int main(void)
{
    /* A rank-two train for diag(4,1). The first core is the diagonal
     * matrix. The second core carries each rank channel to its own index. */
    const uint64_t axes[] = {7, 13}, dimensions[] = {2, 2}, ranks[] = {1, 2, 1};
    const uint32_t one = 1, four = 4;
    const MeshNumberInput zero = {0};
    const MeshNumberInput cores[] = {
        EX_NUMBER(four), zero, zero, EX_NUMBER(one),
        EX_NUMBER(one), zero, zero, EX_NUMBER(one)
    };
    const MeshTtInput input = {MESH_DOMAIN_Q, axes, dimensions, ranks, 2, cores, 8};
    const MeshNumberInput tolerance = EX_NUMBER(one);
    const MeshAttr rank = {"rank", MESH_ATTR_U64, {.u64 = 1}};
    MeshContext *ctx = NULL;
    MeshValue *train = NULL, *limit = NULL, *certificate = NULL, *rounded = NULL;
    MeshValue *squared_error = NULL, *entry = NULL;
    MeshApiStatus status;
    MeshConfig config = mesh_config_default();
    /* Allow for exact contractions with the rounded proposal's dyadic cores. */
    config.budget.work_units = 1000000000;

    EX_TRY(mesh_context_create(&config, &ctx));
    EX_TRY(mesh_value_import(ctx, "function.tt@1", &input, sizeof input, &train));
    EX_TRY(mesh_value_import(ctx, "scalar.rational@1", &tolerance, sizeof tolerance, &limit));
    EX_TRY(example_call(ctx, "rounding.compress", &rank, 1,
                        (const MeshValue *[]){train, limit}, 2, &certificate));
    EX_TRY(example_call(ctx, "rounding.train", NULL, 0, (const MeshValue *[]){certificate}, 1, &rounded));
    EX_TRY(example_call(ctx, "rounding.error", NULL, 0, (const MeshValue *[]){certificate}, 1, &squared_error));

    /* Direct rank-one truncation drops the smaller diagonal entry. */
    MeshValueInfo info;
    EX_TRY(mesh_value_describe(rounded, &info));
    EX_CHECK(info.rank_upper == 1);
    for (uint64_t i = 0; i < 4; ++i) {
        const uint64_t indices[] = {i / 2, i % 2};
        const MeshAttr at = {"indices", MESH_ATTR_U64_LIST, {.u64_list = {indices, 2}}};
        EX_TRY(example_call(ctx, "function.evaluate", &at, 1, (const MeshValue *[]){rounded}, 1, &entry));
        EX_TRY(example_expect_text(ctx, entry, i == 0 ? "4" : "0"));
        mesh_value_release(entry);
        entry = NULL;
    }
    EX_TRY(example_expect_text(ctx, squared_error, "1"));
    puts("Rank-one rounding keeps diag(4,0) and certifies squared Frobenius loss 1.");

cleanup:
    mesh_value_release(entry);
    mesh_value_release(squared_error);
    mesh_value_release(rounded);
    mesh_value_release(certificate);
    mesh_value_release(limit);
    mesh_value_release(train);
    return example_finish(ctx, status);
}
