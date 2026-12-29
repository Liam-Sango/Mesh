#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* Score pair(a,b). Two states, two leaves of rank zero and a
     * binary symbol. The binary tensor index is 4*left+2*right+parent. */
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput zero = {0};
    const MeshNumberInput transitions[] = {
        EX_NUMBER(one), EX_NUMBER(two),                          /* final weights */
        zero, EX_NUMBER(one), EX_NUMBER(two),                    /* a */
        zero, EX_NUMBER(three), EX_NUMBER(one),                  /* b */
        EX_NUMBER(two),                                          /* rank of pair */
        EX_NUMBER(one), zero, EX_NUMBER(two), EX_NUMBER(one),
        EX_NUMBER(one), EX_NUMBER(two), zero, EX_NUMBER(three)
    };
    const MeshNumberInput postorder[] = {zero, EX_NUMBER(one), EX_NUMBER(two)};
    const MeshNumericVectorInput automaton_input = {MESH_DOMAIN_Q, 17, NULL, transitions};
    const MeshNumericVectorInput tree_input = {MESH_DOMAIN_Q, 3, NULL, postorder};
    const MeshAttr states = {"states", MESH_ATTR_U64, {.u64 = 2}};
    MeshContext *ctx = NULL;
    MeshValue *automaton = NULL, *tree = NULL, *total = NULL, *best = NULL, *witness = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &automaton_input, sizeof automaton_input, &automaton));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &tree_input, sizeof tree_input, &tree));
    const MeshValue *query[] = {automaton, tree};
    EX_TRY(example_call(ctx, "tree.weight", &states, 1, query, 2, &total));
    EX_TRY(example_call(ctx, "tree.best", &states, 1, query, 2, &best));
    EX_TRY(example_call(ctx, "tree.witness", &states, 1, query, 2, &witness));

    /* The eight products in state order (left,right,parent) are
     * 3,0,2,2,6,24,0,12. The run (1,0,1) scores 2*3*2*2=24. */
    EX_TRY(example_expect_text(ctx, total, "49"));
    EX_TRY(example_expect_text(ctx, best, "24"));
    EX_TRY(example_expect_entry(ctx, witness, 0, "1"));
    EX_TRY(example_expect_entry(ctx, witness, 1, "0"));
    EX_TRY(example_expect_entry(ctx, witness, 2, "1"));
    puts("The tree's total weight is 49. Its best state assignment (1,0,1) has weight 24.");

cleanup:
    mesh_value_release(witness);
    mesh_value_release(best);
    mesh_value_release(total);
    mesh_value_release(tree);
    mesh_value_release(automaton);
    return example_finish(ctx, status);
}
