/* Select structured numeric kernels from the registered operand kinds. Use the matching payload
 * destructor for each representation. */
#include "api/blob.h"
#include "specialists/linear/structured_numeric_module.h"

static MeshApiStatus field_export(MeshContext *ctx, const MeshValue *v, const char *target,
                                  const MeshAttr *attrs, size_t count, MeshBlob *out)
{
    (void)attrs;
    if (v->meta.kind != MESH_KIND_FIELD_MOD || count || strcmp(target, "array/u32"))
        return MESH_UNSUPPORTED;
    return mesh_api_make_blob(ctx, v->data.native.payload, v->meta.info.stored_bytes, false, out);
}

bool mesh_structured_numeric_num_positive(MeshDomain d, const MeshNum *x)
{
    return d == MESH_DOMAIN_INTERVAL ? x->interval.lower > 0 : x->numerator.sign > 0;
}

static bool num_nonzero(MeshDomain d, const MeshNum *x)
{
    return d == MESH_DOMAIN_INTERVAL ? (x->interval.lower > 0 || x->interval.upper < 0)
                                     : x->numerator.sign != 0;
}

/* Accumulate a*b with exact or outward-rounded arithmetic. */
MeshApiStatus mesh_structured_numeric_nacc(MeshContext *ctx, MeshDomain d, MeshNum *dst, const MeshNum *a,
                                           const MeshNum *b, bool subtract)
{
    MeshNum prod = {0}, next = {0};
    MeshApiStatus s = mesh_num_mul(ctx, d, a, b, &prod);
    if (s == MESH_OK)
        s = subtract ? mesh_num_sub(ctx, d, dst, &prod, &next) : mesh_num_add(ctx, d, dst, &prod, &next);
    mesh_num_clear(ctx, &prod);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, dst);
        *dst = next;
    } else
        mesh_num_clear(ctx, &next);
    return s;
}

/* Gaussian elimination only chooses pivots that are certainly nonzero. */
MeshApiStatus mesh_structured_numeric_small_solve(MeshContext *ctx, MeshDomain d, MeshNum *mat, MeshNum *rhs,
                                                  size_t n)
{
    MeshApiStatus s = MESH_OK;
    for (size_t k = 0; k < n && s == MESH_OK; k++) {
        size_t pivot = k;
        for (; pivot < n; ++pivot) {
            s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 2) : MESH_OK;
            if (s != MESH_OK)
                return s;
            if (num_nonzero(d, &mat[pivot * n + k]))
                break;
        }
        if (pivot == n)
            return MESH_GUARANTEE;
        if (pivot != k) {
#ifdef MESH_BENCH_RECOUNT
            if (mesh_api_v2(ctx)) {
                size_t swaps = 0;
                for (size_t j = 0; j < n; ++j)
                    ++swaps;
                mesh_recount_expected(swaps);
            }
#endif
            s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, n) : MESH_OK;
            if (s != MESH_OK)
                return s;
            for (size_t j = 0; j < n; j++) {
                MeshNum t = mat[k * n + j];
                mat[k * n + j] = mat[pivot * n + j];
                mat[pivot * n + j] = t;
            }
            MeshNum t = rhs[k];
            rhs[k] = rhs[pivot];
            rhs[pivot] = t;
        }
        for (size_t i = k + 1; s == MESH_OK && i < n; i++) {
            MeshNum f = {0};
            s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
            if (s == MESH_OK)
                s = mesh_num_div(ctx, d, &mat[i * n + k], &mat[k * n + k], &f);
            for (size_t j = k + 1; s == MESH_OK && j < n; j++) {
                s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
                if (s == MESH_OK)
                    s = mesh_structured_numeric_nacc(ctx, d, &mat[i * n + j], &f, &mat[k * n + j], true);
            }
            if (s == MESH_OK)
                s = mesh_structured_numeric_nacc(ctx, d, &rhs[i], &f, &rhs[k], true);
            mesh_num_clear(ctx, &f);
        }
    }
    for (size_t i = n; s == MESH_OK && i-- > 0;) {
        s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
        for (size_t j = i + 1; s == MESH_OK && j < n; j++) {
            s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, 1) : MESH_OK;
            if (s == MESH_OK)
                s = mesh_structured_numeric_nacc(ctx, d, &rhs[i], &mat[i * n + j], &rhs[j], true);
        }
        if (s == MESH_OK) {
            MeshNum q = {0};
            s = mesh_num_div(ctx, d, &rhs[i], &mat[i * n + i], &q);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &rhs[i]);
                rhs[i] = q;
            } else
                mesh_num_clear(ctx, &q);
        }
    }
    return s;
}

/* Exact elimination on H/D_A and c/D_b. Schur entries are bordered minors
 * divided by a leading minor and D_A or D_b. During back substitution x_j
 * has the form D_A*det(H_j)/(D_b*det(H)), so D_A cancels from every row
 * term. A partial row combines at most rank + 1 products of minors. */
bool mesh_structured_numeric_small_system_bounds(size_t rank, size_t matrix_bits, size_t rhs_bits,
                                                 size_t *minor, size_t *rhs_minor, size_t *update_bits)
{
    size_t permutations;
    *update_bits = 0;
    return mesh_api_mul_size(rank, mesh_api_ceil_log2(rank), &permutations) &&
           mesh_api_mul_size(rank, matrix_bits, minor) && mesh_api_add_size(*minor, permutations, minor) &&
           mesh_api_mul_size(rank - 1, matrix_bits, rhs_minor) &&
           mesh_api_add_size(*rhs_minor, rhs_bits, rhs_minor) &&
           mesh_api_add_size(*rhs_minor, permutations, rhs_minor) &&
           (rank == 1 || (mesh_api_add_size(*minor, *minor > *rhs_minor ? *minor : *rhs_minor, update_bits) &&
                          mesh_api_add_size(*update_bits, mesh_api_ceil_log2(rank + 1), update_bits)));
}

static const MeshBuiltinRoute routes[] = {{"S28",
                                           "S28.solve.v1",
                                           "system.solve_updated",
                                           1,
                                           {MESH_KIND_WOODBURY},
                                           MESH_KIND_NUM_VECTOR,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S28",
                                           "S28.observe.v1",
                                           "system.observe",
                                           2,
                                           {MESH_KIND_WOODBURY, MESH_KIND_NUM_VECTOR},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S28",
                                           "S28.observe.interval.v1",
                                           "system.observe",
                                           2,
                                           {MESH_KIND_WOODBURY, MESH_KIND_NUM_VECTOR},
                                           MESH_KIND_INTERVAL,
                                           MESH_PRECISION_ENCLOSED,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S50",
                                           "S50.ridge.v1",
                                           "optimization.ridge_solve",
                                           1,
                                           {MESH_KIND_DESIGN_LOW_RANK},
                                           MESH_KIND_NUM_VECTOR,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S50",
                                           "S50.loss.v1",
                                           "optimization.loss",
                                           2,
                                           {MESH_KIND_DESIGN_LOW_RANK, MESH_KIND_NUM_VECTOR},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S50",
                                           "S50.loss.interval.v1",
                                           "optimization.loss",
                                           2,
                                           {MESH_KIND_DESIGN_LOW_RANK, MESH_KIND_NUM_VECTOR},
                                           MESH_KIND_INTERVAL,
                                           MESH_PRECISION_ENCLOSED,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S40",
                                           "S40.interpolate.v1",
                                           "polynomial.interpolate",
                                           2,
                                           {MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR},
                                           MESH_KIND_INTERPOLANT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S40",
                                           "S40.evaluate.v1",
                                           "polynomial.evaluate",
                                           2,
                                           {MESH_KIND_INTERPOLANT, MESH_KIND_NUM_Q},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S40",
                                           "S40.evaluate.interval.v1",
                                           "polynomial.evaluate",
                                           2,
                                           {MESH_KIND_INTERPOLANT, MESH_KIND_INTERVAL},
                                           MESH_KIND_INTERVAL,
                                           MESH_PRECISION_ENCLOSED,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S40",
                                           "S40.monomial.v1",
                                           "polynomial.to_monomial",
                                           1,
                                           {MESH_KIND_INTERPOLANT},
                                           MESH_KIND_UNIVARIATE,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S41",
                                           "S41.ntt.v1",
                                           "spectral.ntt",
                                           1,
                                           {MESH_KIND_FIELD_MOD},
                                           MESH_KIND_FIELD_MOD,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false},
                                          {"S41",
                                           "S41.convolve.v1",
                                           "signal.convolve",
                                           2,
                                           {MESH_KIND_FIELD_MOD, MESH_KIND_FIELD_MOD},
                                           MESH_KIND_FIELD_MOD,
                                           MESH_PRECISION_EXACT,
                                           &mesh_structured_numeric_module,
                                           false}};
static MeshApiStatus structured_import(MeshContext *ctx, const char *id, const void *input, size_t size,
                                       MeshValue **out)
{
    if (!strcmp(id, "system.woodbury@1"))
        return mesh_structured_numeric_wood_import(ctx, input, size, out);
    if (!strcmp(id, "system.woodbury@1/enclosed-input")) {
        MeshValue *value = NULL;
        MeshApiStatus s = mesh_structured_numeric_wood_import(ctx, input, size, &value);
        if (s != MESH_OK)
            return s;
        MeshNum *a = value->data.native.payload;
        for (size_t i = 0; s == MESH_OK && i < value->meta.layout[MESH_NUMERIC_CELLS]; i++) {
            MeshInterval enclosure;
            s = mesh_num_enclose(ctx, &a[i], &enclosure);
            if (s == MESH_OK) {
                mesh_num_clear(ctx, &a[i]);
                a[i].interval = enclosure;
            }
        }
        if (s == MESH_OK) {
            value->meta.info.domain = MESH_DOMAIN_INTERVAL;
            value->meta.info.guarantee = MESH_PRECISION_ENCLOSED;
            value->meta.info.coefficient_bits_upper = 64;
            value->meta.integer_entries = false;
            if (!mesh_api_add_size(sizeof *value, value->data.native.bytes, &value->meta.retained_bytes))
                s = MESH_BUDGET;
        }
        if (s == MESH_OK)
            *out = value;
        else
            mesh_value_release(value);
        return s;
    }
    if (!strcmp(id, "polynomial.newton@1"))
        return mesh_structured_numeric_interp_import(ctx, input, size, out);
    if (!strcmp(id, "linear.design_low_rank@1"))
        return mesh_structured_numeric_ridge_import(ctx, input, size, out);
    return mesh_structured_numeric_field_import(ctx, id, input, size, out);
}

static MeshApiStatus structured_probe(const MeshBuiltinRoute *r, const MeshMetadata *const *i,
                                      const MeshRequest *q, MeshMetadata *o, MeshApiBound *b)
{
    return !strcmp(r->specialist_id, "S28")   ? mesh_structured_numeric_wood_probe(r, i, q, o, b)
           : !strcmp(r->specialist_id, "S40") ? mesh_structured_numeric_interp_probe(r, i, q, o, b)
           : !strcmp(r->specialist_id, "S50") ? mesh_structured_numeric_ridge_probe(r, i, q, o, b)
                                              : mesh_structured_numeric_field_probe(r, i, q, o, b);
}

static MeshApiStatus structured_run(MeshContext *c, const MeshBuiltinRoute *r, const MeshValue *const *i,
                                    const MeshRequest *q, MeshValue **o)
{
    return !strcmp(r->specialist_id, "S28")   ? mesh_structured_numeric_wood_run(c, r, i, q, o)
           : !strcmp(r->specialist_id, "S40") ? mesh_structured_numeric_interp_run(c, r, i, q, o)
           : !strcmp(r->specialist_id, "S50") ? mesh_structured_numeric_ridge_run(c, r, i, q, o)
                                              : mesh_structured_numeric_field_run(c, r, i, q, o);
}

static void structured_destroy(MeshValue *v)
{
    if (v->meta.kind == MESH_KIND_INTERPOLANT)
        mesh_structured_numeric_interp_clear(v);
    else if (v->meta.kind == MESH_KIND_DESIGN_LOW_RANK || v->meta.kind == MESH_KIND_WOODBURY) {
        MeshNum *a = v->data.native.payload;
        for (size_t i = 0; i < v->meta.layout[MESH_NUMERIC_CELLS]; i++)
            mesh_num_clear(v->context, &a[i]);
    }
}

const MeshNativeModule mesh_structured_numeric_module = {.routes = routes,
                                                         .route_count = sizeof routes / sizeof routes[0],
                                                         .import = structured_import,
                                                         .probe = structured_probe,
                                                         .run = structured_run,
                                                         .export_value = field_export,
                                                         .destroy = structured_destroy};
