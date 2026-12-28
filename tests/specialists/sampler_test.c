/* Check exact partitions of bit streams, including exhaustion in the
 * middle of a candidate. No frequency threshold or random seed is needed. */
#include <mesh/formats/circuit.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const uint64_t *data;
    size_t available, read;
    MeshApiStatus end;
} Tape;

static MeshApiStatus next(void *user, uint8_t *bit)
{
    Tape *t = user;
    if (t->read == t->available)
        return t->end;
    *bit = (uint8_t)t->data[t->read++];
    return MESH_OK;
}

static MeshValue *prepare(MeshContext *ctx, const MeshCircuitInput *model, MeshApiStatus expected)
{
    MeshValue *circuit = NULL;
    assert(mesh_value_import(ctx, "circuit@1", model, sizeof *model, &circuit) == MESH_OK);
    const MeshValue *in = circuit;
    MeshValue *result = circuit;
    const MeshRequest request = {.operation_id = "circuit.prepare"};
    assert(mesh_call_specialist(ctx, "S59.circuit.prepare.v1", &request, &in, 1, NULL, &result) == expected);
    if (expected != MESH_OK)
        assert(result == circuit);
    mesh_value_release(circuit);
    return expected == MESH_OK ? result : NULL;
}

static void expect(MeshContext *ctx, MeshValue *value, size_t used, size_t bound, size_t coordinate)
{
    const uint64_t expected[] = {used, bound, coordinate};
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == sizeof expected && !memcmp(blob.data, expected, sizeof expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);
}

static void sample(MeshContext *ctx, const MeshValue *sampler, const uint64_t *bits, size_t count,
                   MeshApiStatus expected, size_t result)
{
    MeshAttr attr = {.key = "bits", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {bits, count}};
    const MeshRequest req = {"circuit.sample", &attr, 1};
    MeshValue *out = (MeshValue *)sampler;
    size_t before = mesh_context_usage(ctx).live_bytes;
    assert(mesh_call_specialist(ctx, "S59.circuit.sample.v1", &req, &sampler, 1, NULL, &out) == expected);
    if (expected == MESH_OK)
        expect(ctx, out, count, 4, result);
    else
        assert(out == sampler);
    assert(mesh_context_usage(ctx).live_bytes == before);
}

static void partitions(MeshContext *ctx)
{
    const uint64_t id = 14;
    const size_t arity = 2;
    const MeshCircuitNode root = {.op = MESH_CIRCUIT_TRUE};
    const uint32_t one = 1, two = 2;
    MeshNumberInput weights[] = {
        {.numerator = {1, 1, &one}, .denominator = {1, 1, &two}},
        {.numerator = {1, 1, &one}}};
    MeshCircuitInput model = {1, &id, &arity, weights, 1, &root};
    MeshValue *sampler = prepare(ctx, &model, MESH_OK);
    for (size_t candidate = 0; candidate < 3; ++candidate) {
        uint64_t bits[] = {1, 1, candidate / 2, candidate % 2};
        sample(ctx, sampler, bits + 2, 2, MESH_OK, candidate != 0);
        sample(ctx, sampler, bits, 4, MESH_OK, candidate != 0);
        Tape tape = {bits, 4, 0, MESH_BUFFER_SMALL};
        MeshValue *out = NULL;
        assert(mesh_sampler_draw(ctx, sampler, next, &tape, 4, &out) == MESH_OK);
        assert(tape.read == 4);
        expect(ctx, out, 4, 4, candidate != 0);
    }
    puts("registration_oracle S59.circuit.prepare.v1 inputs=4 domain=4 case=positive-partition checks=3");
    puts("registration_oracle S59.circuit.sample.v1 inputs=4 domain=1 case=thirds-rejection checks=6");
    const uint64_t rejected[] = {1, 1, 2};
    sample(ctx, sampler, rejected, 2, MESH_BUFFER_SMALL, 0);
    sample(ctx, sampler, rejected, 3, MESH_INVALID, 0);
    Tape tape = {rejected, 2, 0, MESH_RANGE};
    MeshValue *out = sampler;
    assert(mesh_sampler_draw(ctx, sampler, next, &tape, SIZE_MAX, &out) == MESH_BUDGET);
    assert(!tape.read && out == sampler);
    assert(mesh_sampler_draw(ctx, sampler, next, &tape, 8, &out) == MESH_RANGE);
    assert(tape.read == 2 && out == sampler);
    tape.available = 3;
    assert(mesh_sampler_draw(ctx, sampler, next, &tape, 8, &out) == MESH_INVALID);
    assert(tape.read == 3 && out == sampler);
    mesh_value_release(sampler);
    weights[0] = (MeshNumberInput){0};
    sampler = prepare(ctx, &model, MESH_OK);
    assert(mesh_sampler_draw(ctx, sampler, next, &tape, 0, &out) == MESH_OK);
    expect(ctx, out, 0, 0, 1);
    mesh_value_release(sampler);
    weights[1] = (MeshNumberInput){0};
    prepare(ctx, &model, MESH_INVALID);
}

/* With three equal masses the first test consumes two bits. Candidates
 * 1 and 2 need a third bit. Retrying a fresh two-bit stream until success
 * would always return coordinate zero. Replay the same prefix instead. */
static void extend_prefix(MeshContext *ctx)
{
    const uint64_t id = 42;
    const size_t arity = 3;
    const MeshCircuitNode root = {.op = MESH_CIRCUIT_TRUE};
    const MeshCircuitInput model = {1, &id, &arity, NULL, 1, &root};
    MeshValue *sampler = prepare(ctx, &model, MESH_OK);
    size_t counts[3] = {0};
    for (unsigned i = 0; i < 6; ++i) {
        const uint64_t bits[] = {i >> 2, (i >> 1) & 1, i & 1};
        Tape tape = {bits, 3, 0, MESH_BUFFER_SMALL};
        MeshValue *out = sampler;
        MeshApiStatus status = mesh_sampler_draw(ctx, sampler, next, &tape, 2, &out);
        if (i >= 2) {
            assert(status == MESH_BUFFER_SMALL && out == sampler && tape.read == 2);
            tape.read = 0;
            status = mesh_sampler_draw(ctx, sampler, next, &tape, 3, &out);
        }
        assert(status == MESH_OK);
        size_t choice = i < 2 ? 0 : 1 + (i & 1);
        expect(ctx, out, i < 2 ? 2 : 3, 6, choice);
        ++counts[choice];
    }
    assert(counts[0] == 2 && counts[1] == 2 && counts[2] == 2);
    mesh_value_release(sampler);
}

/* One success out of 2^65. The last bit alone separates candidates
 * zero and one, so truncating a candidate to a machine word is observable
 * when the high bit is set. */
static void wide_draw(MeshContext *ctx)
{
    const uint64_t id = 7;
    const size_t arity = 2;
    const uint32_t digits[] = {UINT32_MAX, UINT32_MAX, 1};
    const MeshNumberInput weights[] = {
        {.numerator = {1, 1, digits + 2}}, {.numerator = {1, 3, digits}}};
    const MeshCircuitNode root = {.op = MESH_CIRCUIT_TRUE};
    const MeshCircuitInput model = {1, &id, &arity, weights, 1, &root};
    MeshValue *sampler = prepare(ctx, &model, MESH_OK);
    for (size_t i = 0; i < 3; ++i) {
        uint64_t bits[65] = {0};
        if (i)
            bits[i == 1 ? 64 : 0] = 1;
        Tape tape = {bits, 65, 0, MESH_BUFFER_SMALL};
        MeshValue *out = NULL;
        assert(mesh_sampler_draw(ctx, sampler, next, &tape, 65, &out) == MESH_OK);
        expect(ctx, out, 65, 130, i != 0);
    }
    mesh_value_release(sampler);
}

int main(void)
{
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    partitions(ctx);
    extend_prefix(ctx);
    wide_draw(ctx);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("Weighted sampling partitions, exhaustion and source failures passed.");
    return 0;
}
