#include "dense_poly_cases.h"
#include <mesh/formats/circuit.h>

#define PIN "S100.monte.estimate.v1"
#define OP "monte.estimate"
static const MeshAttr iid = {"iid", MESH_ATTR_U64, {.u64 = 1}};

static MeshValue *observable(MeshContext *ctx, size_t n, unsigned denominator)
{
    const uint32_t one = 1, two = 2, d = denominator;
    MeshNumberInput cells[6] = {0};
    cells[0].numerator = cells[1].numerator = (MeshIntegerInput){1, 1, &one};
    cells[0].denominator = (MeshIntegerInput){1, 1, &two};
    if (d > 1)
        cells[1].denominator = (MeshIntegerInput){1, 1, &d};
    cells[2].numerator = (MeshIntegerInput){-1, 1, &one};
    cells[3].numerator = (MeshIntegerInput){1, 1, &one};
    const MeshNumericVectorInput input = {MESH_DOMAIN_Q, n + 2, NULL, cells};
    MeshValue *v = NULL;
    assert(mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &v) == MESH_OK);
    return v;
}

/* For 24 fair signs, group all 2^24 tapes by the number of positives.
 * Equal-count tapes have the same mean. The true expectation is zero. */
static void distribution(MeshContext *ctx, MeshValue *model)
{
    int data[24] = {0};
    uint64_t multiplicity = 1, failures = 0, total = 0;
    for (int k = 0; k <= 24; ++k) {
        if (k)
            data[k - 1] = 1;
        MeshValue *tape = coordinates(ctx, 24, data, NULL);
        MeshValue *result = invoke(ctx, PIN, OP, model, tape, &iid, MESH_OK);
        int a = k - 12, b = 12;
        for (int i = 2; i <= b; ++i)
            while (a % i == 0 && b % i == 0) {
                a /= i;
                b /= i;
            }
        char mean[32];
        if (b == 1)
            snprintf(mean, sizeof mean, "%d", a);
        else
            snprintf(mean, sizeof mean, "%d/%d", a, b);
        expect_scalar(ctx, entry(ctx, result, 0), mean);
        expect_scalar(ctx, entry(ctx, result, 1), "1/2");
        expect_scalar(ctx, entry(ctx, result, 2), "1/2");
        expect_scalar(ctx, entry(ctx, result, 3), "24");
        if (k < 6 || k > 18)
            failures += multiplicity;
        total += multiplicity;
        multiplicity = multiplicity * (24 - k) / (k + 1);
        mesh_value_release(result);
        mesh_value_release(tape);
    }
    assert(total == (1u << 24) && failures > 0 && 2 * failures <= total);
}

/* Compile one unconstrained binary axis. Its two assignments have unit
 * mass, so their sampled coordinate is a fair bit for the dyadic table.
 * Replay both one-bit tapes and verify the complete map, including refusal
 * when the source is exhausted. This bridge would be invalid for a biased axis. */
static MeshApiStatus read_bit(void *user, uint8_t *bit)
{
    int *source = user;
    if (*source < 0)
        return MESH_BUFFER_SMALL;
    *bit = (uint8_t)*source;
    *source = -1;
    return MESH_OK;
}

static void compiled_draws(MeshContext *ctx, MeshValue *model)
{
    const uint64_t id = 7;
    const size_t binary = 2, last = 0;
    const uint8_t allowed[] = {1, 1};
    const MeshFrontierConstraint constraint = {1, &last, 2, allowed};
    const MeshFrontierInput plan = {1, &id, &binary, NULL, &last, 1, &constraint};
    MeshValue *frontier = NULL;
    assert(mesh_value_import(ctx, "frontier@1", &plan, sizeof plan, &frontier) == MESH_OK);
    MeshValue *circuit = invoke(ctx, NULL, "frontier.compile", frontier, NULL, NULL, MESH_OK);
    mesh_value_release(frontier);
    expect_scalar(ctx, invoke(ctx, NULL, "circuit.total", circuit, NULL, NULL, MESH_OK), "2");
    MeshValue *sampler = invoke(ctx, NULL, "circuit.prepare", circuit, NULL, NULL, MESH_OK);
    mesh_value_release(circuit);
    int empty = -1, data[24];
    MeshValue *draw = sampler;
    assert(mesh_sampler_draw(ctx, sampler, read_bit, &empty, 1, &draw) == MESH_BUFFER_SMALL);
    assert(draw == sampler);
    for (size_t i = 0; i < 24; ++i) {
        int source = (int)(i % 2);
        draw = NULL;
        assert(mesh_sampler_draw(ctx, sampler, read_bit, &source, 1, &draw) == MESH_OK);
        MeshBlob blob = {0};
        assert(mesh_value_export(ctx, draw, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
        uint64_t values[3];
        assert(blob.size == sizeof values);
        memcpy(values, blob.data, sizeof values);
        assert(source == -1 && values[0] == 1 && values[2] == i % 2);
        data[i] = (int)values[2];
        mesh_blob_release(ctx, &blob);
        mesh_value_release(draw);
    }
    mesh_value_release(sampler);
    MeshValue *tape = coordinates(ctx, 24, data, NULL);
    MeshValue *result = invoke(ctx, NULL, OP, model, tape, &iid, MESH_OK);
    expect_scalar(ctx, entry(ctx, result, 0), "0");
    expect_scalar(ctx, entry(ctx, result, 2), "1/2");
    mesh_value_release(result);
    mesh_value_release(tape);
}

int main(void)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const size_t live = mesh_context_usage(ctx).live_bytes;
    MeshValue *model = observable(ctx, 2, 2);
    distribution(ctx, model);
    compiled_draws(ctx, model);
    int data[48] = {0};
    MeshValue *tape = coordinates(ctx, 23, data, NULL);
    invoke(ctx, NULL, OP, model, tape, &iid, MESH_GUARANTEE);
    invoke(ctx, NULL, OP, model, tape, NULL, MESH_INVALID);
    const MeshAttr no = {"iid", MESH_ATTR_U64, {.u64 = 0}};
    invoke(ctx, NULL, OP, model, tape, &no, MESH_INVALID);
    mesh_value_release(model);
    model = observable(ctx, 1, 2);
    MeshValue *result = invoke(ctx, NULL, OP, model, tape, &iid, MESH_OK);
    expect_scalar(ctx, entry(ctx, result, 0), "-1");
    expect_scalar(ctx, entry(ctx, result, 1), "0");
    expect_scalar(ctx, entry(ctx, result, 2), "1");
    mesh_value_release(result);
    mesh_value_release(model);
    model = observable(ctx, 2, 1);
    invoke(ctx, NULL, OP, model, tape, &iid, MESH_INVALID);
    mesh_value_release(model);
    model = observable(ctx, 3, 2);
    invoke(ctx, NULL, OP, model, tape, &iid, MESH_INVALID);
    mesh_value_release(model);
    model = observable(ctx, 4, 2);
    invoke(ctx, NULL, OP, model, tape, &iid, MESH_INVALID);
    mesh_value_release(tape);
    for (size_t i = 1; i < 48; i += 2)
        data[i] = 1;
    tape = coordinates(ctx, 48, data, NULL);
    for (int i = 0; i < 2; ++i) {
        result = invoke(ctx, i ? PIN : NULL, OP, model, tape, &iid, MESH_OK);
        expect_scalar(ctx, entry(ctx, result, 0), "1");
        mesh_value_release(result);
    }
    mesh_value_release(tape);
    data[47] = 2;
    tape = coordinates(ctx, 48, data, NULL);
    invoke(ctx, NULL, OP, model, tape, &iid, MESH_INVALID);
    mesh_value_release(tape);
    mesh_value_release(model);
    assert(mesh_context_usage(ctx).live_bytes == live);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S100.monte.estimate.v1 inputs=4,4 domain=4 case=fair-signs checks=100");
    return 0;
}
