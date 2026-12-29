/* Merge two disjoint batches of paired sensor readings, then decode exact
 * population moments from the merged sufficient statistics (S39). */
#include "../common/example.h"
#include <mesh/formats/process.h>

int main(void)
{
    const int64_t first_rows[] = {1, 1}, second_rows[] = {3, 5, 5, 1};
    const uint64_t weights[] = {1, 1}, first_repeats[] = {2}, second_repeats[] = {1, 1};
    const MeshStatsInput first_batch = {2, 1, first_rows, weights, first_repeats};
    const MeshStatsInput second_batch = {2, 2, second_rows, weights, second_repeats};
    MeshContext *ctx = NULL;
    MeshValue *first = NULL, *second = NULL, *merged = NULL, *moments = NULL;
    MeshValue *mean = NULL, *covariance = NULL;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    /* Import accumulates each batch into its own summary. Keep feature order aligned. */
    EX_TRY(mesh_value_import(ctx, "stats.weighted_summary@1", &first_batch, sizeof first_batch, &first));
    EX_TRY(mesh_value_import(ctx, "stats.weighted_summary@1", &second_batch, sizeof second_batch, &second));
    EX_TRY(example_call(ctx, "stats.merge", NULL, 0, (const MeshValue *[]){first, second}, 2, &merged));
    EX_TRY(example_call(ctx, "distribution.moments12", NULL, 0, (const MeshValue *[]){merged}, 1, &moments));
    EX_TRY(mesh_tuple_get(ctx, moments, 0, &mean));
    EX_TRY(mesh_tuple_get(ctx, moments, 1, &covariance));
    /* The four centered readings are (-3/2,-1) twice, (1/2,3) and (5/2,-1).
     * Averaging their outer products gives the entries below in row-major order. */
    EX_TRY(example_expect_entry(ctx, mean, 0, "5/2"));
    EX_TRY(example_expect_entry(ctx, mean, 1, "2"));
    const char *const expected[] = {"11/4", "1/2", "1/2", "3"};
    for (uint64_t index = 0; index < 4; ++index)
        EX_TRY(example_expect_entry(ctx, covariance, index, expected[index]));
    puts("Mean = (5/2, 2), population covariance = [[11/4, 1/2], [1/2, 3]].");

cleanup:
    mesh_value_release(covariance);
    mesh_value_release(mean);
    mesh_value_release(moments);
    mesh_value_release(merged);
    mesh_value_release(second);
    mesh_value_release(first);
    return example_finish(ctx, status);
}
