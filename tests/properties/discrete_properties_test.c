#include "property_cases.h"

#include <mesh/formats/circuit.h>
#include <mesh/formats/diagrams.h>

#define COMPILE "S57.frontier.compile.v1"
#define TOTAL "S56.circuit.total.v1"
#define WITNESS "S56.circuit.witness.v1"
#define UNION "S58.zdd.union.v1"
#define INTERSECTION "S58.zdd.intersection.v1"
#define COUNT "S58.zdd.count.v1"
#define CONTAINS "S58.zdd.contains.v1"

static void weighted_case(PropertyCase *test, MeshContext *ctx, size_t *witnesses)
{
    enum { AXES = 4, WEIGHTS = 9, TABLE = 6 };
    const uint64_t ids[AXES] = {16, 3, 29, 4};
    const size_t arities[AXES] = {2, 3, 2, 2};
    const size_t forget[AXES] = {1, 2, 2, 3};
    const size_t left_axes[] = {0, 1}, right_axes[] = {1, 2};
    uint32_t weights[WEIGHTS], den = 2;
    uint8_t left[TABLE], right[TABLE];
    for (size_t i = 0; i < WEIGHTS; ++i)
        weights[i] = property_draw(test, 6);
    for (size_t i = 0; i < TABLE; ++i) {
        left[i] = test->index != 0 && (test->index == 1 || property_draw(test, 4) != 0);
        right[i] = test->index == 1 || property_draw(test, 4) != 0;
    }
    /* Degenerate infeasible and all-assignments cases are deterministic. */
    if (test->index == 1)
        weights[0] = weights[2] = weights[5] = weights[7] = 1;

    int64_t total = 0;
    for (size_t a = 0; a < 2; ++a)
        for (size_t b = 0; b < 3; ++b)
            for (size_t c = 0; c < 2; ++c)
                for (size_t d = 0; d < 2; ++d)
                    if (left[3 * a + b] && right[2 * b + c])
                        total += (int64_t)weights[a] * weights[2 + b] * weights[5 + c] * weights[7 + d];

    const MeshFrontierConstraint constraints[] = {
        {2, left_axes, TABLE, left},
        {2, right_axes, TABLE, right},
    };
    const MeshFrontierConstraint duplicated[] = {constraints[1], constraints[0], constraints[1]};
    const MeshRequest compile_req = {"frontier.compile", NULL, 0};
    const MeshRequest total_req = {"circuit.total", NULL, 0};
    const MeshRequest witness_req = {"circuit.witness", NULL, 0};
    for (size_t run = 0; run < 2; ++run) {
        /* Reordering and repeating constraints preserves the assignment set.
           Scaling the weights of the free axis doubles every assignment's mass. */
        if (run) {
            weights[7] *= 2;
            weights[8] *= 2;
        }
        MeshNumberInput numbers[WEIGHTS] = {0};
        for (size_t i = 0; i < WEIGHTS; ++i)
            if (weights[i]) {
                numbers[i].numerator = (MeshIntegerInput){1, 1, weights + i};
                numbers[i].denominator = (MeshIntegerInput){1, 1, &den};
            }
        const MeshFrontierInput spec = {
            AXES, ids, arities, numbers, forget, run ? 3 : 2, run ? duplicated : constraints,
        };
        MeshValue *frontier = property_import(test, ctx, "frontier@1", &spec, sizeof spec);
        const MeshValue *input = frontier;
        MeshValue *circuit = property_call(test, ctx, run ? NULL : COMPILE, &compile_req, &input, 1, NULL, MESH_OK);
        input = circuit;
        MeshValue *mass = property_call(test, ctx, run ? NULL : TOTAL, &total_req, &input, 1, NULL, MESH_OK);
        property_expect_metadata(test, mass, "scalar.rational@1", MESH_DOMAIN_Q, MESH_PRECISION_EXACT);
        property_expect_fraction(test, ctx, mass, run ? 2 * total : total, 16, 0);
        mesh_value_release(mass);

        MeshValue *answer = property_call(test, ctx, run ? NULL : WITNESS, &witness_req, &input, 1, NULL,
                                          total ? MESH_OK : MESH_INVALID);
        if (answer) {
            MeshBlob blob = {0};
            uint64_t coordinates[AXES];
            property_status(test, ctx, "witness export",
                            mesh_value_export(ctx, answer, "array/row-major-u64", NULL, 0, &blob), MESH_OK);
            property_check(test, blob.size == sizeof coordinates, WITNESS, "unexpected witness length");
            memcpy(coordinates, blob.data, sizeof coordinates);
            for (size_t i = 0; i < AXES; ++i)
                property_check(test, coordinates[i] < arities[i], WITNESS, "coordinate out of range");
            const uint64_t a = coordinates[0], b = coordinates[1], c = coordinates[2], d = coordinates[3];
            property_check(test, left[3 * a + b] && right[2 * b + c] && weights[a] && weights[2 + b] &&
                                 weights[5 + c] && weights[7 + d],
                           WITNESS, "witness has zero mass or violates an enumerated constraint");
            mesh_blob_release(ctx, &blob);
            mesh_value_release(answer);
            if (!run)
                ++*witnesses;
        }
        mesh_value_release(circuit);
        mesh_value_release(frontier);
    }
}

enum { SET_AXES = 4, ASSIGNMENTS = 1 << SET_AXES, MAX_NODES = ASSIGNMENTS - 1 };

static size_t zdd_node(uint32_t truth, size_t level, MeshBddNode *nodes, size_t *count)
{
    if (!truth)
        return 0;
    if (level == SET_AXES)
        return 1;
    const unsigned half = 1u << (SET_AXES - level - 1);
    const size_t low = zdd_node(truth & ((1u << half) - 1), level + 1, nodes, count);
    const size_t high = zdd_node(truth >> half, level + 1, nodes, count);
    if (!high)
        return low;
    for (size_t i = 0; i < *count; ++i)
        if (nodes[i].level == level && nodes[i].low == low && nodes[i].high == high)
            return i + 2;
    nodes[*count] = (MeshBddNode){level, low, high};
    return (*count)++ + 2;
}

static MeshValue *zdd(const PropertyCase *test, MeshContext *ctx, uint32_t truth)
{
    const uint64_t axes[SET_AXES] = {96, 5, 19, 0};
    MeshBddNode nodes[MAX_NODES];
    size_t count = 0;
    const size_t root = zdd_node(truth, 0, nodes, &count);
    const MeshZddInput input = {SET_AXES, count, root, axes, nodes};
    return property_import(test, ctx, "set.zdd@1", &input, sizeof input);
}

static void set_result(const PropertyCase *test, MeshContext *ctx, const MeshValue *value, uint32_t expected)
{
    int64_t count = 0;
    uint64_t bits[SET_AXES];
    const MeshAttr input = {"input", MESH_ATTR_U64_LIST, {.u64_list = {bits, SET_AXES}}};
    const MeshRequest contains = {"set.contains", &input, 1}, cardinality = {"set.count", NULL, 0};
    for (size_t row = 0; row < ASSIGNMENTS; ++row) {
        for (size_t i = 0; i < SET_AXES; ++i)
            bits[i] = (row >> (SET_AXES - i - 1)) & 1;
        const int member = (expected >> row) & 1;
        count += member;
        MeshValue *out = property_call(test, ctx, CONTAINS, &contains, &value, 1, NULL, MESH_OK);
        property_expect_fraction(test, ctx, out, member, 1, row);
        mesh_value_release(out);
    }
    MeshValue *out = property_call(test, ctx, COUNT, &cardinality, &value, 1, NULL, MESH_OK);
    property_expect_fraction(test, ctx, out, count, 1, 0);
    mesh_value_release(out);
}

static void set_case(PropertyCase *test, MeshContext *ctx)
{
    const uint32_t a = test->index == 0 ? 0 : property_draw(test, 1u << ASSIGNMENTS);
    const uint32_t b = test->index == 0 ? (1u << ASSIGNMENTS) - 1 : property_draw(test, 1u << ASSIGNMENTS);
    MeshValue *x = zdd(test, ctx, a);
    MeshValue *y = zdd(test, ctx, b);
    const MeshValue *inputs[] = {x, y}, *reverse[] = {y, x};
    const MeshRequest combine = {"set.union", NULL, 0}, overlap = {"set.intersection", NULL, 0};
    MeshValue *u = property_call(test, ctx, UNION, &combine, inputs, 2, NULL, MESH_OK);
    MeshValue *v = property_call(test, ctx, INTERSECTION, &overlap, inputs, 2, NULL, MESH_OK);
    MeshValue *s = property_call(test, ctx, NULL, &combine, reverse, 2, NULL, MESH_OK);
    set_result(test, ctx, x, a);
    set_result(test, ctx, y, b);
    set_result(test, ctx, u, a | b);
    set_result(test, ctx, v, a & b);
    set_result(test, ctx, s, a | b);
    mesh_value_release(s);
    mesh_value_release(v);
    mesh_value_release(u);
    mesh_value_release(y);
    mesh_value_release(x);
}

int main(void)
{
    const uint32_t seed = UINT32_C(0xf0ab52d4);
    PropertyCase test = {seed, seed, 0, "weighted assignments and set families"};
    MeshContext *ctx = property_context(&test, SIZE_MAX);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    size_t witnesses = 0;
    for (; test.index < 24; ++test.index) {
        weighted_case(&test, ctx, &witnesses);
        set_case(&test, ctx);
        property_expect_live(&test, ctx, live);
    }
    property_destroy(&test, ctx);
    printf("Discrete properties: seed=0x%08" PRIx32 ", %zu weighted frontier and set cases\n", seed, test.index);
    puts("registration_oracle " COMPILE " inputs=4 domain=4 case=seeded-weighted-frontier checks=24");
    puts("registration_oracle " TOTAL " inputs=4 domain=4 case=seeded-enumerated-mass checks=24");
    printf("registration_oracle " WITNESS " inputs=4 domain=1 case=seeded-positive-mass checks=%zu\n", witnesses);
    puts("registration_oracle " UNION " inputs=0,0 domain=0 case=seeded-truth-tables checks=384");
    puts("registration_oracle " INTERSECTION " inputs=0,0 domain=0 case=seeded-truth-tables checks=384");
    puts("registration_oracle " COUNT " inputs=0 domain=1 case=seeded-enumerated-members checks=120");
    puts("registration_oracle " CONTAINS " inputs=0 domain=0 case=seeded-membership checks=1920");
    return 0;
}
