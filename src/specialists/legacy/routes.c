/* Adapt encoded families to facade routes. The ordered input kinds and the descriptor selected at
 * execution must agree. */
#include "specialists/legacy/routes.h"
#include "core/execution.h"
#include <mesh/formats/legacy.h>
#include <string.h>
#include <stdint.h>

#define R(id, impl, op, n, a, b, o, p) {id, impl, op, n, {a, b}, o, p, NULL, false}
const MeshBuiltinRoute mesh_api_routes[] = {
    R("S01", "S01.affine.compose.v1", "map.compose", 2, MESH_KIND_AFFINE, MESH_KIND_AFFINE, MESH_KIND_AFFINE,
      MESH_PRECISION_EXACT),
    R("S01", "S01.affine.compare.v1", "map.compare", 2, MESH_KIND_AFFINE, MESH_KIND_AFFINE, MESH_KIND_TUPLE,
      MESH_PRECISION_EXACT),
    R("S02", "S02.moments.v1", "distribution.moments12", 1, MESH_KIND_MOMENTS_MODEL, 0, MESH_KIND_TUPLE,
      MESH_PRECISION_ENCLOSED),
    R("S03", "S03.rayleigh.v1", "linear.rayleigh", 1, MESH_KIND_LINEAR_MODEL, 0, MESH_KIND_INTERVAL,
      MESH_PRECISION_ENCLOSED),
    R("S04", "S04.xor.compose.v1", "map.compose", 2, MESH_KIND_NONLINEAR, MESH_KIND_NONLINEAR,
      MESH_KIND_NONLINEAR, MESH_PRECISION_EXACT),
    R("S04", "S04.xor.compare.v1", "map.compare", 2, MESH_KIND_NONLINEAR, MESH_KIND_NONLINEAR,
      MESH_KIND_TUPLE, MESH_PRECISION_EXACT),
    R("S05", "S05.parity.v1", "distribution.parity_odd", 1, MESH_KIND_PARITY_MODEL, 0, MESH_KIND_INTERVAL,
      MESH_PRECISION_ENCLOSED),
    R("S06", "S06.summarize.v1", "dynamics.summarize", 1, MESH_KIND_DYNAMICS_MODEL, 0,
      MESH_KIND_DYNAMICS_SUMMARY, MESH_PRECISION_EXACT),
    R("S06", "S06.event_count.v1", "dynamics.event_count", 1, MESH_KIND_DYNAMICS_SUMMARY, 0, MESH_KIND_COUNT,
      MESH_PRECISION_EXACT),
    R("S01", "B01.affine.modular.v1", "convert.modular_affine", 1, MESH_KIND_AFFINE, 0, MESH_KIND_MOD_AFFINE,
      MESH_PRECISION_EXACT),
    R("S01", "S01.modular.compose.v1", "map.compose", 2, MESH_KIND_MOD_AFFINE, MESH_KIND_MOD_AFFINE,
      MESH_KIND_MOD_AFFINE, MESH_PRECISION_EXACT),
    R("S01", "S01.modular.compare.v1", "map.compare", 2, MESH_KIND_MOD_AFFINE, MESH_KIND_MOD_AFFINE,
      MESH_KIND_TUPLE, MESH_PRECISION_EXACT),
    R("S07", "S07.sensitivity.v1", "calculus.log_derivative_at_zero", 1, MESH_KIND_CALCULUS_MODEL, 0,
      MESH_KIND_INTERVAL, MESH_PRECISION_ENCLOSED),
};
const size_t mesh_api_route_count = sizeof(mesh_api_routes) / sizeof(mesh_api_routes[0]);
#undef R

static MeshApiStatus legacy_work(MeshContext *ctx, size_t units)
{
    return mesh_api_v2(ctx) ? mesh_api_from_core(mesh_core_facade_charge(ctx, units)) : MESH_OK;
}

static bool legacy_match(MeshContext *ctx, MeshApiStatus *status, const char *actual,
                         const char *expected)
{
    if (*status == MESH_OK)
        *status = legacy_work(ctx, 1);
    return *status == MESH_OK && strcmp(actual, expected) == 0;
}

static MeshApiStatus legacy_begin(MeshContext *ctx, size_t work)
{
    return mesh_api_incremental(ctx) ? MESH_OK : mesh_api_begin_kernel(ctx, work);
}

static void legacy_finish(MeshContext *ctx)
{
    if (!mesh_api_incremental(ctx)) {
        mesh_api_end_kernel(ctx);
    }
}

static MeshApiStatus attr(MeshContext *ctx, const MeshRequest *r, const char *name, uint64_t *v)
{
    MeshApiStatus status = legacy_work(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (!r || (r->attr_count && !r->attrs))
        return MESH_INVALID;
    if (!name)
        return r->attr_count ? MESH_INVALID : MESH_OK;
    if (r->attr_count != 1 || !r->attrs[0].key || strcmp(r->attrs[0].key, name) ||
        r->attrs[0].kind != MESH_ATTR_U64)
        return MESH_INVALID;
    *v = r->attrs[0].as.u64;
    return MESH_OK;
}

static MeshApiStatus import_modular(MeshContext *ctx, const MeshModularAffineInput *input, MeshValue **out)
{
    if (input->stage_count && !input->stages)
        return MESH_INVALID;
    size_t work;
    if (!mesh_api_mul_size(input->stage_count, 256, &work) || !mesh_api_add_size(work, 512, &work))
        return MESH_BUDGET;
    MeshApiStatus status = legacy_begin(ctx, work);
    if (status != MESH_OK)
        return status;
    MeshMetadata meta = mesh_api_metadata(MESH_KIND_MOD_AFFINE, 2 * sizeof(int64_t), input->bits, 0);
    MeshValue *value = NULL;
    status = mesh_api_new_value(ctx, &meta, &value);
    if (status == MESH_OK) {
        mesh_api_work_stage(ctx, "legacy affine pipeline");
        status = mesh_api_from_core(mesh_integer_compile_pipeline(ctx->execution, input->stages,
                                                                  input->stage_count, &value->data.code));
    }
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    legacy_finish(ctx);
    return status;
}

static bool affine_kind(MeshKind kind)
{
    return kind == MESH_KIND_AFFINE || kind == MESH_KIND_MOD_AFFINE;
}

/* Choose the descriptor and validate its native size before reading input fields. Adapt portable
 * groups in temporary storage. Transfer the encoded code to the facade value only after successful
 * encoding. */
MeshApiStatus mesh_api_import_builtin(MeshContext *ctx, const char *id, const void *input, size_t size,
                                      MeshValue **out)
{
    const MeshEncoder *enc = NULL;
    MeshKind kind = MESH_KIND_AFFINE;
    size_t groups = 0, temp_bytes = 0;
    uint64_t axes = 0, axes_high = 0;
    MeshFpModel fm = {0};
    MeshFpGroup *fg = NULL;
    const void *arg = input;
    MeshCodePlan plan;
    MeshValue *v = NULL;
    MeshCode *code = NULL;
    MeshApiStatus s;
    MeshStatus cs;
    if (!ctx || !id || !input || !out)
        return MESH_INVALID;
    s = MESH_OK;
    if (legacy_match(ctx, &s, id, "map.modular_affine@1"))
        return size == sizeof(MeshModularAffineInput) ? import_modular(ctx, input, out) : MESH_INVALID;
#define SELECT(name, type, k, e)                        \
    if (legacy_match(ctx, &s, id, name)) {               \
        s = legacy_work(ctx, 1);                         \
        if (s != MESH_OK)                                \
            return s;                                    \
        if (size != sizeof(type))                        \
            return MESH_INVALID;                         \
        kind = k;                                        \
        enc = &e;                                        \
    }
    SELECT("legacy.integer_affine@1", MeshIntegerAffine, MESH_KIND_AFFINE, mesh_integer_affine_encoder)
    else SELECT("legacy.fp_groups@1", MeshGroupedBernoulliInput, MESH_KIND_MOMENTS_MODEL, mesh_fp_model_encoder)
    else SELECT("legacy.linear_groups@1", MeshLinearModel, MESH_KIND_LINEAR_MODEL, mesh_linear_model_encoder)
    else SELECT("legacy.nonlinear_map@1", MeshNonlinearMap, MESH_KIND_NONLINEAR, mesh_nonlinear_map_encoder)
    else SELECT("legacy.parity_groups@1", MeshProbabilityModel, MESH_KIND_PARITY_MODEL, mesh_probability_encoder)
    else SELECT("legacy.dynamics@1", MeshDynamicsInput, MESH_KIND_DYNAMICS_MODEL, mesh_dynamics_encoder)
    else SELECT("legacy.calculus_groups@1", MeshCalculusModel, MESH_KIND_CALCULUS_MODEL,
                mesh_calculus_model_encoder)
    else return s == MESH_OK ? MESH_UNSUPPORTED : s;
#undef SELECT
    /* Read only the validated outer struct before admitting any array work. */
    size_t group_size = 0, array_bytes = 0, variable_work = 0, work = 0;
    size_t per_group = 256;
    const void *group_array = NULL;
    if (kind == MESH_KIND_MOMENTS_MODEL) {
        const MeshGroupedBernoulliInput *x = input;
        groups = x->group_count;
        group_array = x->groups;
        group_size = sizeof *x->groups;
    } else if (kind == MESH_KIND_LINEAR_MODEL) {
        const MeshLinearModel *x = input;
        groups = x->group_count;
        group_array = x->groups;
        group_size = sizeof *x->groups;
    } else if (kind == MESH_KIND_PARITY_MODEL) {
        const MeshProbabilityModel *x = input;
        groups = x->group_count;
        group_array = x->groups;
        group_size = sizeof *x->groups;
    } else if (kind == MESH_KIND_CALCULUS_MODEL) {
        const MeshCalculusModel *x = input;
        groups = x->group_count;
        group_array = x->groups;
        group_size = sizeof *x->groups;
    }
    if (groups && !group_array)
        return MESH_INVALID;
    if (kind == MESH_KIND_MOMENTS_MODEL && (!mesh_api_add_size(232, sizeof *fg, &per_group)))
        return MESH_RANGE;
    if (per_group < 256)
        per_group = 256;
    if (!mesh_api_mul_size(groups, group_size, &array_bytes) ||
        !mesh_api_mul_size(groups, per_group, &variable_work) ||
        !mesh_api_add_size(512, variable_work, &work))
        return MESH_RANGE;
    MeshMetadata preliminary = mesh_api_metadata(kind, 0, 0, groups);
    s = mesh_api_check_metadata(ctx, &preliminary);
    if (s != MESH_OK)
        return s;
    /* At least 256 per group covers the largest legacy packing bound (112),
     * group scans, and the full Bernoulli adaptation bytes. Fixed 512 covers
     * both plan calls, dispatch, and all fixed legacy encoder work. */
    s = legacy_begin(ctx, work);
    if (s != MESH_OK)
        return s;
    if (kind == MESH_KIND_MOMENTS_MODEL) {
        const MeshGroupedBernoulliInput *x = input;
        if (!mesh_api_mul_size(groups, sizeof *fg, &temp_bytes)) {
            s = MESH_RANGE;
            goto done;
        }
        s = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, temp_bytes);
        if (s != MESH_OK)
            goto done;
        if (groups) {
            s = mesh_api_alloc(ctx, temp_bytes, (void **)&fg);
            if (s != MESH_OK)
                goto done;
            for (size_t i = 0; i < groups; ++i) {
                s = legacy_work(ctx, 1 + mesh_api_byte_work(sizeof *fg));
                if (s != MESH_OK)
                    goto done;
                fg[i].count = x->groups[i].count;
                fg[i].weight = x->groups[i].weight;
                fg[i].probability = x->groups[i].probability;
            }
        }
        fm.bias = x->bias;
        fm.groups = fg;
        fm.group_count = groups;
        arg = &fm;
    }
    (void)array_bytes;
    s = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : enc->planning_work);
    if (s != MESH_OK)
        goto done;
    mesh_api_work_stage(ctx, "legacy encoder planning");
    cs = mesh_core_facade_plan_encoder(mesh_api_v2(ctx) ? ctx : NULL, enc, arg, &plan);
    if (cs != MESH_STATUS_OK) {
        s = mesh_api_from_core(cs);
        goto done;
    }
    /* Each group describes repeated binary axes. Sum without wrapping.  The high word retains totals that
     * exceed u64. */
    if (kind == MESH_KIND_MOMENTS_MODEL || kind == MESH_KIND_LINEAR_MODEL || kind == MESH_KIND_PARITY_MODEL ||
        kind == MESH_KIND_CALCULUS_MODEL) {
        s = mesh_api_v2(ctx) ? MESH_OK : mesh_api_charge(ctx, groups);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < groups; ++i) {
            s = legacy_work(ctx, 4); /* Visit, subtraction, comparison and sum. */
            if (s != MESH_OK)
                goto done;
            uint64_t count;
            if (kind == MESH_KIND_MOMENTS_MODEL)
                count = fm.groups[i].count;
            else if (kind == MESH_KIND_LINEAR_MODEL)
                count = ((const MeshLinearModel *)input)->groups[i].count;
            else if (kind == MESH_KIND_PARITY_MODEL)
                count = ((const MeshProbabilityModel *)input)->groups[i].count;
            else
                count = ((const MeshCalculusModel *)input)->groups[i].count;
            if (count > UINT64_MAX - axes) {
                s = legacy_work(ctx, 1);
                if (s != MESH_OK)
                    goto done;
                ++axes_high;
            }
            axes += count;
        }
    } else if (kind == MESH_KIND_DYNAMICS_MODEL) {
        s = legacy_work(ctx, 2);
        if (s != MESH_OK)
            goto done;
        uint64_t free_bits = ((const MeshDynamicsInput *)input)->free_bits;
        axes = free_bits + 3;
        if (free_bits > UINT64_MAX - 3)
            axes_high = 1;
    }
    MeshMetadata meta = mesh_api_metadata(kind, plan.code_bytes, axes, groups);
    meta.axis_count_high = axes_high;
    if (kind == MESH_KIND_DYNAMICS_MODEL)
        meta.exponent_upper = ((const MeshDynamicsInput *)input)->free_bits;
    if (axes_high) {
        meta.info.logical_axis_count = UINT64_MAX;
        meta.info.logical_axis_count_known = false;
    }
    if (kind == MESH_KIND_AFFINE || kind == MESH_KIND_NONLINEAR)
        meta.info.logical_axis_count_known = false;
    s = mesh_api_check_metadata(ctx, &meta);
    if (s != MESH_OK)
        goto done;
    s = mesh_api_new_value(ctx, &meta, &v);
    if (s != MESH_OK)
        goto done;
    mesh_api_work_stage(ctx, "legacy encoding");
    cs = mesh_encode(ctx->execution, enc, arg, &code);
    if (cs != MESH_STATUS_OK) {
        s = mesh_api_from_core(cs);
        goto done;
    }
    v->data.code = code;
    *out = v;
    v = NULL;
    s = MESH_OK;
done:
    if (v)
        mesh_value_release(v);
    if (fg)
        mesh_api_free(ctx, fg, temp_bytes);
    legacy_finish(ctx);
    return s;
}

MeshApiStatus mesh_api_probe_builtin_for(MeshContext *ctx, const MeshBuiltinRoute *r,
                                        const MeshMetadata *const *in, const MeshRequest *req,
                                        MeshMetadata *out, MeshApiBound *bound)
{
    uint64_t q = 0;
    const char *name = NULL;
    size_t work = 2048, n = 0, payload = 0, extra = 0;
    MeshApiStatus s = legacy_work(ctx, 1);
    if (s != MESH_OK)
        return s;
    if (!r || !in || !req || !out || !bound)
        return MESH_INVALID;
    const bool modular = r->inputs[0] == MESH_KIND_MOD_AFFINE;
    const bool bind_width = !strcmp(r->operation_id, "convert.modular_affine");
    if (bind_width || (!modular && !strcmp(r->operation_id, "map.compare")))
        name = "bits";
    if (modular && in[0]->axis.count != in[1]->axis.count)
        return MESH_NO_ROUTE;
    if (!strcmp(r->operation_id, "dynamics.event_count"))
        name = "horizon";
    s = attr(ctx, req, name, &q);
    if (s != MESH_OK)
        return s;
    if (name && !strcmp(name, "bits") && r->inputs[0] == MESH_KIND_NONLINEAR && q < 4)
        return MESH_INVALID;
    if (modular)
        q = in[0]->axis.count;
    if (r->output == MESH_KIND_MOD_AFFINE || r->output == MESH_KIND_AFFINE ||
        r->output == MESH_KIND_NONLINEAR || r->output == MESH_KIND_DYNAMICS_SUMMARY)
        payload = in[0]->info.stored_bytes;
    *out = mesh_api_metadata(r->output, payload,
                             r->output == MESH_KIND_DYNAMICS_SUMMARY ? in[0]->info.logical_axis_count
                             : r->output == MESH_KIND_MOD_AFFINE     ? q
                                                                     : 0,
                             0);
    if (r->output == MESH_KIND_DYNAMICS_SUMMARY) {
        out->axis = in[0]->axis;
        out->axis_count_high = in[0]->axis_count_high;
        out->info.logical_axis_count = in[0]->info.logical_axis_count;
        out->info.logical_axis_count_known = in[0]->info.logical_axis_count_known;
        out->exponent_upper = in[0]->exponent_upper;
    }
    if (r->output == MESH_KIND_AFFINE || r->output == MESH_KIND_NONLINEAR)
        out->info.logical_axis_count_known = false;
    if (r->output == MESH_KIND_TUPLE) {
        out->info.guarantee = r->guarantee;
        out->info.domain = r->guarantee == MESH_PRECISION_ENCLOSED ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Z;
        if (r->guarantee == MESH_PRECISION_EXACT)
            out->info.terms_upper = 2;
    }
    if (r->output == MESH_KIND_COUNT)
        out->exponent_upper = q ? in[0]->exponent_upper : 0;
    n = in[0]->group_count;
    size_t per = 0;
    if (mesh_api_v2(ctx)) {
        /* Fixed bridge work includes result initialization, validation, and a core operation
         * and decoder. The two largest fixed sweeps (dynamics and affine agreement) each
         * use fewer than 800 events. The remaining fixed ceiling covers facade and core
         * plumbing, including construction of up to three separately owned tuple children.
         * Parity uses at most 100 events per combine and at most 129 combines per group.
         * The other grouped reductions each use fewer than 384 events per group. */
        work = 1536;
        if (r->inputs[0] == MESH_KIND_PARITY_MODEL)
            per = 13440;
        else if (r->inputs[0] == MESH_KIND_MOMENTS_MODEL || r->inputs[0] == MESH_KIND_LINEAR_MODEL ||
                 r->inputs[0] == MESH_KIND_CALCULUS_MODEL)
            per = 384;
    } else if (r->inputs[0] == MESH_KIND_MOMENTS_MODEL)
        per = 256;
    else if (r->inputs[0] == MESH_KIND_LINEAR_MODEL || r->inputs[0] == MESH_KIND_CALCULUS_MODEL)
        per = 512;
    else if (r->inputs[0] == MESH_KIND_PARITY_MODEL)
        per = 16384;
    if (!mesh_api_mul_size(n, per, &n) || !mesh_api_add_size(work, n, &work))
        return MESH_RANGE;
    /* Allow for the core code header, profile, result children, and scratch. */
    if (!mesh_api_add_size(out->retained_bytes, 2048, &extra))
        return MESH_RANGE;
    if (r->output == MESH_KIND_TUPLE) {
        size_t children;
        if (!mesh_api_mul_size(sizeof(MeshValue), 3, &children) ||
            !mesh_api_add_size(extra, children, &extra))
            return MESH_RANGE;
    }
    bound->work = work;
    bound->live_bytes = extra;
    return MESH_OK;
}

MeshApiStatus mesh_api_probe_builtin(const MeshBuiltinRoute *r, const MeshMetadata *const *in,
                                     const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return mesh_api_probe_builtin_for(NULL, r, in, req, out, bound);
}

/* The tuple takes ownership immediately. The returned pointer lets the
 * caller fill the child and stays valid until tuple release. */
static MeshApiStatus child(MeshContext *ctx, MeshValue *tuple, MeshKind kind, MeshValue **v)
{
    MeshMetadata m = mesh_api_metadata(kind, 0, 0, 0);
    MeshApiStatus s = mesh_api_new_value(ctx, &m, v);
    if (s == MESH_OK)
        tuple->data.tuple.items[tuple->data.tuple.count++] = *v;
    return s;
}

/* Zero has no terms. A nonzero count is stored as c times 2^exponent. */
static void count_set(MeshValue *v, int64_t c, uint64_t exponent)
{
    if (c) {
        v->meta.exponent_upper = exponent;
        v->data.count.count = 1;
        v->data.count.terms[0] = (MeshCountTerm){c, exponent};
    }
}

/* Legacy primitives return encoded codes or decoded answers. Build facade children under one result
 * owner so a later conversion failure can unwind the entire tuple. */
MeshApiStatus mesh_api_run_builtin(MeshContext *ctx, const MeshBuiltinRoute *r, const MeshValue *const *in,
                                   const MeshRequest *req, const MeshMetadata *meta, const MeshApiBound *bound,
                                   MeshValue **out)
{
    MeshApiStatus s;
    MeshStatus cs;
    MeshValue *v = NULL, *a = NULL, *b = NULL, *w = NULL;
    MeshCode *tmp = NULL;
    uint64_t q = 0;
    const MeshOperation *op = NULL;
    const MeshDecoder *dec = NULL;
    MeshFpInterval interval;
    MeshFpMoments moments = {0};
    MeshIntegerAgreement ia = {0};
    MeshNonlinearAgreement na = {0};
    MeshDynamicsEventCount da = {0};
    const bool v2 = mesh_api_v2(ctx);
    /* V2 meters the adapter's probe as part of executing the kernel. V1
     * can reuse the envelope the planner just inferred from these inputs. */
    MeshMetadata reprobed_meta;
    MeshApiBound reprobed_bound;
    if (v2) {
        const MeshMetadata *mi[2] = {&in[0]->meta, r->input_count == 2 ? &in[1]->meta : NULL};
        s = mesh_api_probe_builtin_for(ctx, r, mi, req, &reprobed_meta, &reprobed_bound);
        if (s != MESH_OK)
            return s;
        meta = &reprobed_meta;
        bound = &reprobed_bound;
    }
    if ((s = mesh_api_check_metadata(ctx, meta)) != MESH_OK)
        return s;
    if ((s = mesh_api_admit_phase(ctx, bound->work, bound->live_bytes)) != MESH_OK)
        return s;
    if ((s = legacy_begin(ctx, bound->work)) != MESH_OK)
        return s;
    if ((s = mesh_api_new_value(ctx, meta, &v)) != MESH_OK) {
        legacy_finish(ctx);
        return s;
    }
    if (!strcmp(r->operation_id, "convert.modular_affine")) {
        if (v2)
            mesh_api_work_stage(ctx, "legacy affine conversion");
        const unsigned char *data = mesh_code_data(in[0]->data.code);
        MeshIntegerAffine affine;
        s = legacy_work(ctx, mesh_api_byte_work(2 * sizeof(int64_t)));
        if (s != MESH_OK)
            goto fail;
        memcpy(&affine.scale, data, sizeof affine.scale);
        memcpy(&affine.offset, data + sizeof affine.scale, sizeof affine.offset);
        cs = mesh_encode(ctx->execution, &mesh_integer_affine_encoder, &affine, &tmp);
        if (cs != MESH_STATUS_OK) {
            s = mesh_api_from_core(cs);
            goto fail;
        }
    } else if (!strcmp(r->operation_id, "map.compose"))
        op = affine_kind(r->inputs[0]) ? &mesh_integer_affine_compose : &mesh_nonlinear_compose;
    else if (!strcmp(r->operation_id, "map.compare")) {
        op = affine_kind(r->inputs[0]) ? &mesh_integer_affine_compare : &mesh_nonlinear_compare;
        dec = affine_kind(r->inputs[0]) ? &mesh_integer_agreement : &mesh_nonlinear_agreement;
        if (r->inputs[0] == MESH_KIND_MOD_AFFINE)
            q = in[0]->meta.axis.count;
        else if ((s = attr(ctx, req, "bits", &q)) != MESH_OK)
            goto fail;
    } else if (!strcmp(r->operation_id, "distribution.moments12")) {
        op = &mesh_fp_compute_moments;
        dec = &mesh_fp_decode_moments;
    } else if (!strcmp(r->operation_id, "linear.rayleigh")) {
        op = &mesh_linear_rayleigh_quotient;
        dec = &mesh_linear_decode_rayleigh;
    } else if (!strcmp(r->operation_id, "distribution.parity_odd")) {
        op = &mesh_probability_parity;
        dec = &mesh_probability_decode;
    } else if (!strcmp(r->operation_id, "dynamics.summarize"))
        op = &mesh_dynamics_summarize;
    else if (!strcmp(r->operation_id, "dynamics.event_count")) {
        dec = &mesh_dynamics_event_count;
        if ((s = attr(ctx, req, "horizon", &q)) != MESH_OK)
            goto fail;
    } else {
        op = &mesh_calculus_log_derivative;
        dec = &mesh_calculus_decode_derivative;
    }
    if (op) {
        if (v2)
            mesh_api_work_stage(ctx, "legacy encoded kernel");
        const MeshCode *codes[2] = {in[0]->data.code, r->input_count == 2 ? in[1]->data.code : NULL};
        cs = mesh_apply(ctx->execution, op, codes, r->input_count, &tmp);
        if (cs != MESH_STATUS_OK) {
            s = mesh_api_from_core(cs);
            goto fail;
        }
    }
    if (!dec) {
        if (v2) {
            s = legacy_work(ctx, mesh_api_byte_work(sizeof *out));
            if (s != MESH_OK)
                goto fail;
        }
        v->data.code = tmp;
        tmp = NULL;
        *out = v;
        legacy_finish(ctx);
        return MESH_OK;
    }
    const MeshCode *dc = tmp ? tmp : in[0]->data.code;
    void *answer = &interval;
    const void *query = NULL;
    if (r->output == MESH_KIND_TUPLE && r->guarantee == MESH_PRECISION_ENCLOSED)
        answer = &moments;
    else if (r->output == MESH_KIND_TUPLE) {
        answer = affine_kind(r->inputs[0]) ? (void *)&ia : (void *)&na;
        query = &q;
    } else if (r->output == MESH_KIND_COUNT) {
        answer = &da;
        query = &q;
    }
    if (v2)
        mesh_api_work_stage(ctx, "legacy decoding");
    cs = mesh_decode(ctx->execution, dec, dc, query, answer);
    if (cs != MESH_STATUS_OK) {
        s = mesh_api_from_core(cs);
        goto fail;
    }
    if (r->output == MESH_KIND_INTERVAL) {
        v->data.interval = (MeshInterval){interval.lower, interval.upper};
    } else if (r->output == MESH_KIND_COUNT)
        count_set(v, (int64_t)da.matching_contexts, da.free_bits);
    else if (r->guarantee == MESH_PRECISION_ENCLOSED) {
        if ((s = child(ctx, v, MESH_KIND_INTERVAL, &a)) != MESH_OK ||
            (s = child(ctx, v, MESH_KIND_INTERVAL, &b)) != MESH_OK)
            goto fail;
        a->data.interval = (MeshInterval){moments.mean.lower, moments.mean.upper};
        b->data.interval = (MeshInterval){moments.variance.lower, moments.variance.upper};
    } else {
        if ((s = child(ctx, v, MESH_KIND_COUNT, &a)) != MESH_OK ||
            (s = child(ctx, v, MESH_KIND_COUNT, &b)) != MESH_OK)
            goto fail;
        bool has;
        uint8_t witness;
        if (affine_kind(r->inputs[0])) {
            if (ia.has_agreement)
                count_set(a, 1, ia.agreement_exponent);
            if (!ia.has_agreement)
                count_set(b, 1, ia.input_bits);
            else if (ia.agreement_exponent != ia.input_bits) {
                b->data.count.count = 2;
                b->data.count.terms[0] = (MeshCountTerm){-1, ia.agreement_exponent};
                b->data.count.terms[1] = (MeshCountTerm){1, ia.input_bits};
                b->meta.exponent_upper = ia.input_bits;
            }
            has = ia.has_counterexample;
            witness = ia.counterexample;
        } else {
            count_set(a, na.matching_controls, na.free_bits);
            count_set(b, 16 - na.matching_controls, na.free_bits);
            has = na.has_counterexample;
            witness = na.counterexample;
        }
        if (has) {
            if ((s = child(ctx, v, MESH_KIND_I64, &w)) != MESH_OK)
                goto fail;
            w->data.integer = witness;
        }
    }
    if (tmp)
        mesh_code_destroy(ctx->execution, tmp);
    tmp = NULL;
    if (v->meta.kind == MESH_KIND_COUNT) {
        for (size_t i = 0; i < v->data.count.count; ++i) {
            s = legacy_work(ctx, 2);
            if (s != MESH_OK)
                goto fail;
            if (v->data.count.terms[i].exponent > v->meta.exponent_upper)
                v->meta.exponent_upper = v->data.count.terms[i].exponent;
        }
    }
    s = legacy_work(ctx, mesh_api_byte_work(sizeof *out));
    if (s != MESH_OK)
        goto fail;
    *out = v;
    legacy_finish(ctx);
    return MESH_OK;
fail:
    if (tmp)
        mesh_code_destroy(ctx->execution, tmp);
    mesh_value_release(v);
    legacy_finish(ctx);
    return s;
}
