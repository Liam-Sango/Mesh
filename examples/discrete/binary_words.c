/* Count length-eight binary words that have no adjacent ones. The same
 * language gives an automaton, a walk relation and a linear recurrence. */
#include "../common/example.h"
#include <mesh/formats/discrete.h>
#include <mesh/formats/process.h>
#include <mesh/formats/structured_discrete.h>

int main(void)
{
    /* States are start/last-zero, last-one and reject. Transitions are symbol-major. */
    const size_t transitions[] = {0, 0, 2, 1, 2, 2};
    const uint8_t accepts[] = {1, 1, 0};
    const MeshDeterministicAutomatonInput language = {3, 2, 0, transitions, accepts};
    /* The two live states have one edge 0->0, 0->1 and 1->0. */
    const uint64_t state_labels[] = {0, 1};
    const uint32_t one = 1;
    const MeshNumberInput zero = {0};
    const MeshNumberInput entries[] = {EX_NUMBER(one), EX_NUMBER(one), EX_NUMBER(one), zero};
    const MeshRelationInput adjacency = {MESH_DOMAIN_NAT, 2, 2, state_labels, state_labels, entries};
    /* Valid words end in 0, or end in 01. Empty and one-bit words give the initial terms. */
    const int64_t coefficients[] = {1, 1}, initial[] = {1, 2};
    const MeshRecurrenceI64Input recurrence = {2, coefficients, initial};
    const MeshAttr power = {"power", MESH_ATTR_U64, {.u64 = 8}};
    const MeshAttr length = {"length", MESH_ATTR_U64, {.u64 = 8}};
    const MeshAttr n = {"n", MESH_ATTR_U64, {.u64 = 8}};
    int64_t direct_count[2] = {0};
    for (uint64_t word = 0; word < (UINT64_C(1) << length.as.u64); ++word)
        if ((word & (word >> 1)) == 0)
            ++direct_count[word & 1];

    MeshContext *ctx = NULL;
    MeshValue *machine = NULL, *relation = NULL, *sequence = NULL;
    MeshValue *dfa_count = NULL, *recurrence_count = NULL, *walks = NULL, *entry = NULL;
    int64_t a, b;
    MeshApiStatus status;
    EX_TRY(mesh_context_create(NULL, &ctx));
    EX_TRY(mesh_value_import(ctx, "automata.weighted@1", &language, sizeof language, &machine));
    EX_TRY(mesh_value_import(ctx, "relation.chain@1", &adjacency, sizeof adjacency, &relation));
    EX_TRY(mesh_value_import(ctx, "sequence.linear_recurrence@1", &recurrence, sizeof recurrence, &sequence));
    EX_TRY(example_call(ctx, "automata.total_length", &length, 1, (const MeshValue *[]){machine}, 1, &dfa_count));
    EX_TRY(example_call(ctx, "sequence.term", &n, 1, (const MeshValue *[]){sequence}, 1, &recurrence_count));
    EX_TRY(example_call(ctx, "relation.power", &power, 1, (const MeshValue *[]){relation}, 1, &walks));
    EX_TRY(mesh_value_get_i64(ctx, dfa_count, &a));
    EX_TRY(mesh_value_get_i64(ctx, recurrence_count, &b));
    EX_CHECK(a == direct_count[0] + direct_count[1] && b == a);
    for (uint64_t last = 0; last < 2; ++last) {
        const MeshAttr position[] = {{"row", MESH_ATTR_U64, {.u64 = 0}}, {"col", MESH_ATTR_U64, {.u64 = last}}};
        int64_t actual;
        EX_TRY(example_call(ctx, "relation.endpoint", position, 2, (const MeshValue *[]){walks}, 1, &entry));
        EX_TRY(mesh_value_get_i64(ctx, entry, &actual));
        EX_CHECK(actual == direct_count[last]);
        mesh_value_release(entry);
        entry = NULL;
    }
    printf("There are %" PRId64 " valid words of length eight.\n", a);

cleanup:
    mesh_value_release(entry);
    mesh_value_release(walks);
    mesh_value_release(recurrence_count);
    mesh_value_release(dfa_count);
    mesh_value_release(sequence);
    mesh_value_release(relation);
    mesh_value_release(machine);
    return example_finish(ctx, status);
}
