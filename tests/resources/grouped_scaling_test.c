#include <mesh/formats/separated.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

int main(void)
{
    const uint64_t repeats[] = {4, 8, 16, 64, 1024, UINT64_C(1000000), UINT64_C(1000000000000)};
    const unsigned patterns[][2] = {{1, 0}, {0, 1}, {1, 1}};
    const MeshRequest sum = {.operation_id = "function.sum"};
    const uint32_t one = 1;
    puts("grouped Boolean sweep (mesh.work.v1): repeats stored_bytes import_work sum_work peak_bytes");
    for (size_t seed = 0; seed < sizeof patterns / sizeof patterns[0]; ++seed) {
        size_t first_import = 0, first_work = 0, first_peak = 0;
        for (size_t i = 0; i < sizeof repeats / sizeof repeats[0]; ++i) {
            MeshContext *ctx = NULL;
            assert(mesh_context_create(NULL, &ctx) == MESH_OK);
            const MeshAxisGroup axis = {0, repeats[i], 2};
            MeshNumberInput factors[2] = {0};
            for (size_t j = 0; j < 2; ++j) {
                if (patterns[seed][j])
                    factors[j].numerator = (MeshIntegerInput){1, 1, &one};
            }
            const MeshGroupedProductInput input = {MESH_DOMAIN_BOOL, &axis, 1, factors, 2};
            MeshValue *value = NULL, *total = NULL;
            assert(mesh_value_import(ctx, "function.grouped_product@1", &input, sizeof input, &value) ==
                   MESH_OK);
            const size_t import_work = mesh_context_usage(ctx).charged_work;
            const MeshValue *args[] = {value};
            assert(mesh_call(ctx, &sum, args, 1, NULL, &total) == MESH_OK);
            const MeshAccounting usage = mesh_context_usage(ctx);
            const size_t sum_work = usage.charged_work - import_work;
            if (!i) {
                first_import = import_work;
                first_work = sum_work;
                first_peak = usage.peak_bytes;
            }
            assert(import_work == first_import && sum_work == first_work && usage.peak_bytes == first_peak);
            MeshValueInfo info;
            assert(mesh_value_describe(value, &info) == MESH_OK && info.logical_axis_count == repeats[i]);
            int64_t result;
            assert(mesh_value_get_i64(ctx, total, &result) == MESH_OK && result == 1);
            if (repeats[i] <= 16) {
                bool dense = false;
                for (uint64_t x = 0; x < (UINT64_C(1) << repeats[i]); ++x) {
                    bool product = true;
                    for (uint64_t j = 0; j < repeats[i]; ++j)
                        product &= patterns[seed][(x >> j) & 1] != 0;
                    dense |= product;
                }
                assert(result == dense);
            }
            printf("%" PRIu64 " %zu %zu %zu %zu\n", repeats[i], info.stored_bytes, import_work, sum_work,
                   usage.peak_bytes);
            mesh_value_release(total);
            mesh_value_release(value);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
    }
}
