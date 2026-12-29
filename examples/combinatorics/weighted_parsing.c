#include "../common/example.h"
#include <mesh/formats/vector.h>

int main(void)
{
    /* One nonterminal S. Rule 0 is S -> S S with weight 2.
     * Rules 1 and 2 both emit terminal 7, with weights 1 and 3. */
    const uint32_t one = 1, two = 2, three = 3, seven = 7;
    const MeshNumberInput zero = {0};
    const MeshNumberInput rules[] = {
        zero, EX_NUMBER(two), zero, zero, EX_NUMBER(two),
        zero, EX_NUMBER(one), EX_NUMBER(seven), zero, EX_NUMBER(one),
        zero, EX_NUMBER(one), EX_NUMBER(seven), zero, EX_NUMBER(three)
    };
    const MeshNumberInput tokens[] = {EX_NUMBER(seven), EX_NUMBER(seven), EX_NUMBER(seven)};
    const MeshNumericVectorInput grammar_input = {MESH_DOMAIN_Q, 15, NULL, rules};
    const MeshNumericVectorInput word_input = {MESH_DOMAIN_Q, 3, NULL, tokens};
    const MeshAttr nonterminals = {"nonterminals", MESH_ATTR_U64, {.u64 = 1}};
    MeshContext *ctx = NULL;
    MeshValue *grammar = NULL, *word = NULL, *count = NULL, *weight = NULL, *gradient = NULL, *trace = NULL;
    MeshApiStatus status;

    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &grammar_input, sizeof grammar_input, &grammar));
    EX_TRY(mesh_value_import(ctx, "vector.number@1", &word_input, sizeof word_input, &word));
    const MeshValue *query[] = {grammar, word};
    EX_TRY(example_call(ctx, "parse.count", &nonterminals, 1, query, 2, &count));
    EX_TRY(example_call(ctx, "parse.inside", &nonterminals, 1, query, 2, &weight));
    EX_TRY(example_call(ctx, "parse.gradient", &nonterminals, 1, query, 2, &gradient));
    EX_TRY(example_call(ctx, "parse.traceback", &nonterminals, 1, query, 2, &trace));

    /* There are two ordered binary shapes and two choices per leaf.
     * The weighted sum is 2*b^2*(u+v)^3 with (b,u,v)=(2,1,3). */
    EX_TRY(example_expect_text(ctx, count, "16"));
    EX_TRY(example_expect_text(ctx, weight, "512"));
    EX_TRY(example_expect_entry(ctx, gradient, 0, "512"));
    EX_TRY(example_expect_entry(ctx, gradient, 1, "384"));
    EX_TRY(example_expect_entry(ctx, gradient, 2, "384"));

    /* The minimum-cost witness uses only the cheaper terminal rule.
     * The first split resolves the tie between shapes. */
    const char *preorder[] = {"0", "1", "0", "1", "1"};
    for (size_t i = 0; i < sizeof preorder / sizeof preorder[0]; ++i)
        EX_TRY(example_expect_entry(ctx, trace, i, preorder[i]));
    puts("The word has 16 parses, total weight 512 and rule-weight derivatives (512,384,384).");

cleanup:
    mesh_value_release(trace);
    mesh_value_release(gradient);
    mesh_value_release(weight);
    mesh_value_release(count);
    mesh_value_release(word);
    mesh_value_release(grammar);
    return example_finish(ctx, status);
}
