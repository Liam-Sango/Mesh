/* Read potential, energy and effective resistance from one grounded network. */
#include "../common/example.h"

#include <mesh/formats/laplacian.h>
#include <mesh/formats/vector.h>

int main(void)
{
    MeshContext *ctx = NULL;
    MeshApiStatus status;
    MeshValue *network = NULL, *rhs = NULL, *answer = NULL;
    const size_t from[] = {0, 1}, to[] = {1, 2};
    const uint32_t two = 2, four = 4;
    const MeshNumberInput conductances[] = {EX_NUMBER(two), EX_NUMBER(four)};
    const MeshLaplacianInput graph = {3, 2, 0, from, to, conductances};
    const MeshNumberInput load[] = {{.numerator = {-1, 1, &four}}, {.numerator = {0}}, EX_NUMBER(four)};
    const MeshNumericVectorInput injections = {MESH_DOMAIN_Q, 3, NULL, load};

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "linear.laplacian@1", &graph, sizeof graph, &network));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &injections, sizeof injections, &rhs));

    /* Four units of current through series resistances 1/2 and 1/4
     * produce voltage drops of 2 and 1 toward the grounded node. */
    const MeshAttr vertex = {.key = "vertex", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshValue *const loaded[] = {network, rhs};
    EX_TRY(example_call(ctx, "network.potential", &vertex, 1, loaded, 2, &answer));
    EX_TRY(example_expect_text(ctx, answer, "3"));
    mesh_value_release(answer);
    answer = NULL;

    EX_TRY(example_call(ctx, "network.energy", NULL, 0, loaded, 2, &answer));
    EX_TRY(example_expect_text(ctx, answer, "12"));
    mesh_value_release(answer);
    answer = NULL;

    const MeshAttr terminals[] = {
        {.key = "source", .kind = MESH_ATTR_U64, .as.u64 = 2},
        {.key = "sink", .kind = MESH_ATTR_U64, .as.u64 = 0},
    };
    EX_TRY(example_call(ctx, "network.resistance", terminals, 2, (const MeshValue *[]){network}, 1, &answer));
    EX_TRY(example_expect_text(ctx, answer, "3/4"));
    puts("A current of 4 yields potential 3 and energy 12. The terminal resistance is 3/4.");

cleanup:
    mesh_value_release(answer);
    mesh_value_release(rhs);
    mesh_value_release(network);
    return example_finish(ctx, status);
}
