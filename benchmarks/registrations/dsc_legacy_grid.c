/* Independent references for legacy affine, XOR and finite-state operations. */
#include <mesh/formats/legacy.h>
#include "dsc_grid.h"

typedef enum {
    AFFINE_COMPOSE, AFFINE_COMPARE, AFFINE_BIND, MODULAR_COMPOSE, MODULAR_COMPARE,
    XOR_COMPOSE, XOR_COMPARE, DYNAMICS_SUMMARY, DYNAMICS_COUNT,
} LegacyOp;

static const DscRoute routes[] = {
    [AFFINE_COMPOSE] = {"S01.affine.compose.v1", "map.compose", "two_point_affine_interpolation", "signed affine coefficients"},
    [AFFINE_COMPARE] = {"S01.affine.compare.v1", "map.compare", "enumerated_modular_agreement", "counts and disagreement witness"},
    [AFFINE_BIND] = {"B01.affine.modular.v1", "convert.modular_affine", "dense_residue_table", "width-bound map on every residue"},
    [MODULAR_COMPOSE] = {"S01.modular.compose.v1", "map.compose", "dense_staged_residue_table", "composed map on every residue"},
    [MODULAR_COMPARE] = {"S01.modular.compare.v1", "map.compare", "enumerated_pipeline_agreement", "counts and disagreement witness"},
    [XOR_COMPOSE] = {"S04.xor.compose.v1", "map.compose", "enumerated_binary_state_composition", "composed map on every binary state"},
    [XOR_COMPARE] = {"S04.xor.compare.v1", "map.compare", "enumerated_binary_state_agreement", "counts and disagreement witness"},
    [DYNAMICS_SUMMARY] = {"S06.summarize.v1", "dynamics.summarize", "finite_state_trajectory_simulation", "first post-step hit for each context"},
    [DYNAMICS_COUNT] = {"S06.event_count.v1", "dynamics.event_count", "sum_first_hit_indicator", "exact count from prepared first-hit array"},
};

typedef struct {
    size_t n, stages, horizon;
    MeshIntegerAffine stage[2][7];
    MeshNonlinearMap nonlinear[2];
    MeshDynamicsInput model;
    int64_t first_hit[8];
} Legacy;

static uint64_t apply_affine(const Legacy *input, size_t side, size_t count, uint64_t x)
{
    const uint64_t mask = (UINT64_C(1) << input->n) - 1;
    for (size_t i = 0; i < count; ++i) {
        const MeshIntegerAffine stage = input->stage[side][i];
        x = ((uint64_t)stage.scale * x + (uint64_t)stage.offset) & mask;
    }
    return x;
}

static size_t apply_nonlinear(const Legacy *input, size_t side, size_t x)
{
    size_t context = 0;
    for (size_t i = 0; i < input->n; ++i)
        context ^= ((x >> i) & 1u) << (i % 4);
    return x ^ input->nonlinear[side].mask[context];
}

static void reference(const void *data, size_t operation, int64_t *out)
{
    const Legacy *input = data;
    const size_t states = (size_t)1 << input->n;
    switch ((LegacyOp)operation) {
    case AFFINE_COMPOSE: {
        const MeshIntegerAffine outer = input->stage[0][0], inner = input->stage[1][0];
        const int64_t zero = outer.scale * inner.offset + outer.offset;
        const int64_t one = outer.scale * (inner.scale + inner.offset) + outer.offset;
        out[0] = one - zero;
        out[1] = zero;
        break;
    }
    case AFFINE_BIND:
    case MODULAR_COMPOSE:
        for (size_t x = 0; x < states; ++x)
            out[x] = operation == AFFINE_BIND ? (int64_t)apply_affine(input, 0, 1, x) :
                (int64_t)apply_affine(input, 0, input->stages, apply_affine(input, 1, input->stages, x));
        break;
    case XOR_COMPOSE:
        for (size_t x = 0; x < states; ++x)
            out[x] = (int64_t)apply_nonlinear(input, 0, apply_nonlinear(input, 1, x));
        break;
    case AFFINE_COMPARE:
    case MODULAR_COMPARE:
    case XOR_COMPARE: {
        out[0] = 0;
        out[2] = -1;
        const size_t depth = operation == MODULAR_COMPARE ? input->stages : 1;
        for (size_t x = 0; x < states; ++x) {
            const bool match = operation == XOR_COMPARE ? apply_nonlinear(input, 0, x) == apply_nonlinear(input, 1, x) :
                apply_affine(input, 0, depth, x) == apply_affine(input, 1, depth, x);
            out[0] += match;
            if (!match && out[2] < 0)
                out[2] = (int64_t)x;
        }
        out[1] = (int64_t)states - out[0];
        break;
    }
    case DYNAMICS_SUMMARY:
        for (size_t s = 0; s < 8; ++s) {
            size_t next = s;
            out[s] = 0;
            for (size_t step = 1; step <= 8; ++step) {
                next = input->model.next[next];
                if ((input->model.events >> next) & 1u) {
                    out[s] = (int64_t)step;
                    break;
                }
            }
        }
        break;
    case DYNAMICS_COUNT:
        out[0] = 0;
        for (size_t s = 0; s < 8; ++s)
            out[0] += input->first_hit[s] > 0 && input->first_hit[s] <= (int64_t)input->horizon;
        out[0] <<= input->model.free_bits;
        break;
    }
}

static MeshValue *import_modular(MeshContext *ctx, const MeshIntegerAffine *stages, size_t stage_count, size_t n)
{
    const MeshModularAffineInput input = {n, stages, stage_count};
    return dsc_import(ctx, "map.modular_affine@1", &input, sizeof input);
}

static void check_affine_map(MeshContext *ctx, const MeshValue *result, LegacyOp op,
                             const Legacy *input, const int64_t *expected)
{
    const size_t states = (size_t)1 << input->n;
    const bool modular = op != AFFINE_COMPOSE;
    const MeshIntegerAffine compared = modular ?
        (MeshIntegerAffine){(int64_t)((uint64_t)(expected[1] - expected[0]) & (states - 1)), expected[0]} :
        (MeshIntegerAffine){expected[0], expected[1]};
    if (modular)
        for (size_t x = 0; x < states; ++x)
            dsc_require((int64_t)(((uint64_t)compared.scale * x + (uint64_t)compared.offset) & (states - 1)) ==
                        expected[x], "non-affine residue table");
    MeshValue *canonical = modular ? import_modular(ctx, &compared, 1, input->n) :
        dsc_import(ctx, "legacy.integer_affine@1", &compared, sizeof compared);
    const MeshValue *pair[] = {result, canonical};
    const MeshAttr bits = dsc_u64("bits", 64);
    MeshValue *same = dsc_support(ctx, modular ? "S01.modular.compare.v1" : "S01.affine.compare.v1",
                                  "map.compare", modular ? NULL : &bits, !modular, pair, 2);
    dsc_arity(same, 2);
    if (modular)
        dsc_require(dsc_child_integer(ctx, same, 0) == (int64_t)states, "wrong residue domain");
    dsc_require(dsc_child_integer(ctx, same, 1) == 0, "wrong affine map");
    mesh_value_release(same);
    mesh_value_release(canonical);
}

static void check_xor_map(MeshContext *ctx, const MeshValue *result, const Legacy *input, const int64_t *expected)
{
    const MeshAttr bits = dsc_u64("bits", input->n);
    MeshValue *control = dsc_support(ctx, "B02.legacy.control.v1", "convert.control_xor", &bits, 1, &result, 1);
    for (size_t x = 0; x < ((size_t)1 << input->n); ++x) {
        uint64_t point[64];
        dsc_bits(x, input->n, point);
        const MeshAttr query = dsc_list("input", point, input->n);
        const MeshValue *operand = control;
        MeshValue *actual = dsc_support(ctx, "S12.control.evaluate.v1", "map.evaluate", &query, 1, &operand, 1);
        dsc_require((int64_t)dsc_read_bits(ctx, actual, input->n) == expected[x], "wrong XOR composition");
        mesh_value_release(actual);
    }
    mesh_value_release(control);
}

static void check_comparison(MeshContext *ctx, const MeshValue *result, LegacyOp op,
                             const Legacy *input, const int64_t *expected)
{
    const bool distinct = expected[1] != 0;
    dsc_arity(result, distinct ? 3 : 2);
    for (size_t i = 0; i < 2; ++i)
        dsc_require(dsc_child_integer(ctx, result, i) == expected[i], "wrong agreement count");
    if (distinct) {
        const uint64_t point = (uint64_t)dsc_child_integer(ctx, result, 2);
        const size_t depth = op == MODULAR_COMPARE ? input->stages : 1;
        dsc_require(point < (UINT64_C(1) << input->n), "witness outside domain");
        const bool equal = op == XOR_COMPARE ? apply_nonlinear(input, 0, point) == apply_nonlinear(input, 1, point) :
            apply_affine(input, 0, depth, point) == apply_affine(input, 1, depth, point);
        dsc_require(!equal, "agreement at disagreement witness");
    }
}

static void run(LegacyOp op, size_t scale)
{
    Legacy input = {
        .n = 5 + 2 * scale, .stages = 2 + 2 * scale, .horizon = 2 + 2 * scale,
        .stage = {{{9, 1}}, {{5, 5}}},
        .model = {.free_bits = 2 + 3 * scale, .events = (uint8_t)(1u << (2 + 2 * scale))},
    };
    if (op == AFFINE_COMPOSE)
        input.stage[0][0].scale += (int64_t)scale;
    for (size_t i = 1; i < input.stages; ++i) {
        input.stage[0][i] = (MeshIntegerAffine){i % 2 ? 3 : -1, (int64_t)(2 * i + scale)};
        input.stage[1][i] = (MeshIntegerAffine){i % 2 ? 3 : -1, (int64_t)(2 * i + scale)};
    }
    for (size_t i = 0; i < 16; ++i) {
        input.nonlinear[0].mask[i] = (uint8_t)((i ^ (i >> 1)) & 15);
        /* Composition has no width parameter. Increase the number of nonzero
         * inner masks as well as the width of the enumerated test domain. */
        input.nonlinear[1].mask[i] = op == XOR_COMPOSE
            ? (i < input.n ? (uint8_t)(1 + i + i % 3) : 0)
            : (uint8_t)((i + i % 3) & 15);
    }
    const size_t cycle = 3 + 2 * scale;
    for (size_t i = 0; i < 8; ++i)
        input.model.next[i] = (uint8_t)(i < cycle ? (i + 1) % cycle : i);
    reference(&input, DYNAMICS_SUMMARY, input.first_hit);

    MeshContext *ctx = dsc_context();
    MeshValue *left = NULL, *right = NULL, *support = NULL;
    const MeshAttr bits = dsc_u64("bits", input.n), horizon = dsc_u64("horizon", input.horizon);
    const MeshAttr *attr = NULL;
    size_t count = 0, answers = 3, size = input.n;
    const char *axis = "input_bits";

    if (op >= DYNAMICS_SUMMARY) {
        left = dsc_import(ctx, "legacy.dynamics@1", &input.model, sizeof input.model);
        answers = 8;
        axis = "reachable_event_distance";
        size = cycle;
        if (op == DYNAMICS_COUNT) {
            const MeshValue *source = left;
            support = dsc_support(ctx, "S06.summarize.v1", "dynamics.summarize", NULL, 0, &source, 1);
            attr = &horizon;
            count = answers = 1;
            axis = "horizon";
            size = input.horizon;
        }
    } else if (op == XOR_COMPOSE || op == XOR_COMPARE) {
        left = dsc_import(ctx, "legacy.nonlinear_map@1", &input.nonlinear[0], sizeof input.nonlinear[0]);
        right = dsc_import(ctx, "legacy.nonlinear_map@1", &input.nonlinear[1], sizeof input.nonlinear[1]);
        if (op == XOR_COMPARE) {
            attr = &bits;
            count = 1;
        } else {
            axis = "active_inner_masks";
            answers = (size_t)1 << input.n;
        }
    } else if (op == MODULAR_COMPOSE || op == MODULAR_COMPARE) {
        left = import_modular(ctx, input.stage[0], input.stages, input.n);
        right = import_modular(ctx, input.stage[1], input.stages, input.n);
        axis = "stages_per_operand";
        size = input.stages;
        if (op == MODULAR_COMPOSE)
            answers = (size_t)1 << input.n;
    } else {
        left = dsc_import(ctx, "legacy.integer_affine@1", &input.stage[0][0], sizeof input.stage[0][0]);
        if (op != AFFINE_BIND)
            right = dsc_import(ctx, "legacy.integer_affine@1", &input.stage[1][0], sizeof input.stage[1][0]);
        if (op != AFFINE_COMPOSE) {
            attr = &bits;
            count = 1;
        } else {
            answers = 2;
            axis = "scale_coefficient";
            size = (size_t)input.stage[0][0].scale;
        }
        if (op == AFFINE_BIND)
            answers = (size_t)1 << input.n;
    }
    dsc_require(answers <= DSC_MAX_ANSWER, "oversized reference result");
    int64_t expected[DSC_MAX_ANSWER];
    reference(&input, op, expected);
    const MeshValue *args[] = {support ? support : left, right};
    MeshValue *out = dsc_measure(ctx, &routes[op], scale, attr, count, args, right ? 2 : 1);
    switch (op) {
    case AFFINE_COMPOSE:
    case AFFINE_BIND:
    case MODULAR_COMPOSE:
        check_affine_map(ctx, out, op, &input, expected);
        break;
    case AFFINE_COMPARE:
    case MODULAR_COMPARE:
    case XOR_COMPARE:
        check_comparison(ctx, out, op, &input, expected);
        break;
    case XOR_COMPOSE:
        check_xor_map(ctx, out, &input, expected);
        break;
    case DYNAMICS_SUMMARY: {
        const MeshValue *summary = out;
        for (size_t h = 0; h <= 8; ++h) {
            const MeshAttr time = dsc_u64("horizon", h);
            MeshValue *actual = dsc_support(ctx, "S06.event_count.v1", "dynamics.event_count", &time, 1, &summary, 1);
            int64_t hit = 0;
            for (size_t s = 0; s < 8; ++s)
                hit += expected[s] > 0 && expected[s] <= (int64_t)h;
            dsc_integer(ctx, actual, hit << input.model.free_bits);
            mesh_value_release(actual);
        }
        break;
    }
    case DYNAMICS_COUNT:
        dsc_integer(ctx, out, expected[0]);
        break;
    }
    dsc_report(&routes[op], scale, axis, size, reference, &input, op, expected, answers, 0);
    mesh_value_release(out);
    mesh_value_release(support);
    mesh_value_release(right);
    mesh_value_release(left);
    dsc_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < sizeof routes / sizeof *routes; ++op)
        if (dsc_selected(&routes[op]))
            for (size_t scale = 0; scale < sizeof dsc_scales / sizeof *dsc_scales; ++scale)
                run((LegacyOp)op, scale);
    return 0;
}
