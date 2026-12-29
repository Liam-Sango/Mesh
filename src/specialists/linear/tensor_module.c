/* Coordinate Kronecker, tensor train and matrix product operations. Validate core shapes before
 * dispatching contractions. */
#include "specialists/linear/tensor_module.h"
#include "specialists/linear/tensor_work.h"

static MeshApiStatus tensor_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out);

bool mesh_tensor_supported(MeshDomain d)
{
    return d == MESH_DOMAIN_Z || d == MESH_DOMAIN_Q || d == MESH_DOMAIN_INTERVAL || d == MESH_DOMAIN_BOOL ||
           d == MESH_DOMAIN_NAT;
}

/* A reduced |n/d| is strictly below 2^(bits(n) - bits(d) + 1).
 * Absent denominators represent one. */
static size_t rational_magnitude_bits(const MeshNum *number)
{
    const MeshNum numerator = {.numerator = number->numerator};
    const MeshNum denominator = {.numerator = number->denominator};
    const size_t top = mesh_num_bits(MESH_DOMAIN_Q, &numerator);
    const size_t bottom = mesh_num_bits(MESH_DOMAIN_Q, &denominator);
    return !bottom ? top : top >= bottom ? top - bottom + 1 : 0;
}

static void tensor_destroy(MeshValue *v)
{
    if (!v->data.native.payload)
        return;
    if (v->meta.kind == MESH_KIND_MPO) {
        for (size_t i = 0; i < v->meta.layout[MESH_TRAIN_CELLS]; i++)
            mesh_num_clear(v->context, &mesh_tensor_mpo_cells(v)[i]);
    } else if (v->meta.kind == MESH_KIND_KRONECKER) {
        for (size_t i = 0; i < v->meta.layout[MESH_PRODUCT_TERMS] * v->meta.layout[MESH_PRODUCT_STRIDE]; i++)
            mesh_num_clear(v->context, &mesh_tensor_kron_cells(v)[i]);
    } else
        for (size_t i = 0; i < v->meta.layout[MESH_TRAIN_CELLS]; ++i)
            mesh_num_clear(v->context, &mesh_tensor_cells(v)[i]);
}

static MeshApiStatus tensor_axis(const MeshValue *v, const char *space, size_t i, MeshAxisGroup *out)
{
    if (!v || !space || !out || i >= v->meta.layout[MESH_AXIS_COUNT])
        return MESH_INVALID;
    if (v->meta.kind == MESH_KIND_MPO) {
        if (!strcmp(space, "output"))
            *out = (MeshAxisGroup){mesh_tensor_mpo_output_ids(v)[i], 1, mesh_tensor_mpo_rows(v)[i]};
        else if (!strcmp(space, "input"))
            *out = (MeshAxisGroup){mesh_tensor_mpo_input_ids(v)[i], 1, mesh_tensor_mpo_columns(v)[i]};
        else
            return MESH_INVALID;
        return MESH_OK;
    }
    if (v->meta.kind == MESH_KIND_KRONECKER) {
        if (!strcmp(space, "output"))
            *out = (MeshAxisGroup){mesh_tensor_kron_output_ids(v)[i], 1, mesh_tensor_kron_rows(v)[i]};
        else if (!strcmp(space, "input"))
            *out = (MeshAxisGroup){mesh_tensor_kron_input_ids(v)[i], 1, mesh_tensor_kron_columns(v)[i]};
        else
            return MESH_INVALID;
        return MESH_OK;
    }
    if (strcmp(space, "domain"))
        return MESH_INVALID;
    *out = (MeshAxisGroup){mesh_tensor_ids(v)[i], 1, mesh_tensor_dims(v)[i]};
    return MESH_OK;
}

static MeshApiStatus tensor_import(MeshContext *ctx, const char *id, const void *p, size_t sz,
                                   MeshValue **out)
{
    if (!strcmp(id, "linear.mpo@1"))
        return mesh_tensor_import_mpo(ctx, p, sz, out);
    if (!strcmp(id, "linear.kronecker_sum@1"))
        return mesh_tensor_import_kronecker(ctx, p, sz, out);
    if (strcmp(id, "function.tt@1"))
        return MESH_UNSUPPORTED;
    if (!p || !out)
        return MESH_INVALID;
    const uint64_t *a, *d, *r;
    const MeshNumberInput *nc = NULL;
    const int64_t *ic = NULL;
    size_t n, count;
    MeshDomain domain;
    if (sz == sizeof(MeshTtInput)) {
        const MeshTtInput *x = p;
        a = x->axis_ids;
        d = x->arities;
        r = x->ranks;
        n = x->axis_count;
        count = x->coefficient_count;
        nc = x->coefficients;
        domain = x->domain;
    } else if (sz == sizeof(MeshTtI64Input)) {
        const MeshTtI64Input *x = p;
        a = x->axis_ids;
        d = x->arities;
        r = x->ranks;
        n = x->axis_count;
        count = x->coefficient_count;
        ic = x->coefficients;
        domain = MESH_DOMAIN_Z;
    } else
        return MESH_INVALID;
    if (!mesh_tensor_supported(domain) || (n && (!a || !d)) || !r || (count && !nc && !ic))
        return MESH_INVALID;
    size_t scan, expected = n ? 0 : 1, maxrank = 1, bytes, tmp;
    if (!mesh_api_mul_size(n, n, &scan) || !mesh_api_add_size(scan, count, &scan) ||
        !mesh_api_add_size(scan, 1, &scan))
        return MESH_RANGE;
    MeshApiStatus s = mesh_api_charge(ctx, scan);
    if (s != MESH_OK)
        return s;
    if (r[0] != 1 || r[n] != 1)
        return MESH_INVALID;
    for (size_t i = 0; i < n; i++) {
        if (!d[i] || d[i] > SIZE_MAX || !r[i] || r[i] > SIZE_MAX || !r[i + 1] || r[i + 1] > SIZE_MAX)
            return MESH_INVALID;
        for (size_t j = 0; j < i; j++)
            if (a[i] == a[j])
                return MESH_INVALID;
        if (!mesh_api_mul_size((size_t)r[i], (size_t)d[i], &tmp) ||
            !mesh_api_mul_size(tmp, (size_t)r[i + 1], &tmp) || !mesh_api_add_size(expected, tmp, &expected))
            return MESH_RANGE;
        if (r[i + 1] > maxrank)
            maxrank = (size_t)r[i + 1];
    }
    if (expected != count)
        return MESH_INVALID;
    if (!mesh_api_mul_size(n, 3, &tmp) || !mesh_api_add_size(tmp, 1, &tmp) ||
        !mesh_api_mul_size(tmp, sizeof(uint64_t), &bytes) ||
        !mesh_api_mul_size(count, sizeof(MeshNum), &tmp) || !mesh_api_add_size(bytes, tmp, &bytes))
        return MESH_RANGE;
    MeshMetadata m = mesh_api_metadata(MESH_KIND_TT, bytes, n, n);
    m.layout[MESH_TRAIN_AXES] = n;
    m.layout[MESH_TRAIN_CELLS] = count;
    m.layout[MESH_TRAIN_MAX_RANK] = maxrank;
    m.info.domain = domain;
    m.info.rank_upper = maxrank;
    m.info.coefficient_bits_upper = 0;
    m.info.guarantee = domain == MESH_DOMAIN_INTERVAL ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
    s = mesh_api_check_metadata(ctx, &m);
    if (s != MESH_OK)
        return s;
    MeshValue *v = NULL;
    s = mesh_native_new(ctx, &m, bytes, &v);
    if (s != MESH_OK)
        return s;
    if (n) {
        memcpy(mesh_tensor_ids(v), a, n * sizeof *a);
        memcpy(mesh_tensor_dims(v), d, n * sizeof *d);
    }
    memcpy(mesh_tensor_ranks(v), r, (n + 1) * sizeof *r);
    const size_t cores = n ? n : 1;
    const bool v2 = mesh_api_v2(ctx);
    const bool integral = domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_NAT;
    size_t offset = 0, lifted = 1;
    for (size_t k = 0; k < cores; ++k) {
        const size_t local_count = n ? (size_t)r[k] * (size_t)d[k] * (size_t)r[k + 1] : 1;
        MeshDenominatorBound denominator = {.lcm = 1};
        size_t magnitude = 0;
        for (size_t j = 0; j < local_count; ++j) {
            const size_t i = offset + j;
            MeshNum *entry = &mesh_tensor_cells(v)[i];
            s = ic ? mesh_num_i64(ctx, domain, ic[i], entry) : mesh_num_import(ctx, domain, &nc[i], entry);
            if (s != MESH_OK)
                goto fail;
            const size_t bits = mesh_num_bits(domain, entry);
            if (bits > v->meta.info.coefficient_bits_upper)
                v->meta.info.coefficient_bits_upper = bits;
            if (!mesh_api_add_size(v->meta.retained_bytes, mesh_num_heap_bytes(entry),
                                   &v->meta.retained_bytes)) {
                s = MESH_RANGE;
                goto fail;
            }
            if (v2 && integral) {
                s = mesh_api_charge(ctx, 2);
                if (s != MESH_OK)
                    goto fail;
                if (bits > magnitude)
                    magnitude = bits;
            }
            if (domain == MESH_DOMAIN_Q) {
                /* Charge the word-sized GCD and width scans before inspecting the reduced fraction. */
                s = mesh_api_charge(ctx, 1024);
                if (s != MESH_OK)
                    goto fail;
                const size_t bound = rational_magnitude_bits(entry);
                if (bound > magnitude)
                    magnitude = bound;
                mesh_num_denominator_add(&denominator, entry);
            }
        }
        offset += local_count;
        if (domain == MESH_DOMAIN_Q || (v2 && integral)) {
            size_t paths;
            if (v2 && n) {
                s = mesh_api_charge(ctx, 2 * sizeof(size_t) * CHAR_BIT + 8);
                if (s != MESH_OK)
                    goto fail;
                /* A prefix already fixes its entering bond. A path chooses
                 * a physical coordinate and the outgoing bond at each core. */
                paths = mesh_api_ceil_log2((size_t)d[k]) + mesh_api_ceil_log2((size_t)r[k + 1]);
            } else {
                paths = mesh_api_ceil_log2(local_count);
            }
            if (!mesh_api_add_size(lifted, mesh_num_denominator_log2(denominator), &lifted) ||
                !mesh_api_add_size(lifted, magnitude, &lifted) ||
                !mesh_api_add_size(lifted, paths, &lifted))
                lifted = SIZE_MAX;
        }
    }
    /* One path uses one coefficient per core. The product of the local
     * common denominators also serves all partial transfer sums, and the
     * route through the coordinates and outgoing bonds bounds the number
     * of paths. */
    if ((domain == MESH_DOMAIN_Q || (v2 && integral)) && lifted != SIZE_MAX)
        v->meta.layout[MESH_TT_LIFTED_WIDTH] = lifted;
    *out = v;
    return MESH_OK;
fail:
    mesh_value_release(v);
    return s;
}

#define ROUTE(ID, OP)                                                                                        \
    {"S18", ID, OP, 1, {MESH_KIND_TT, 0, 0}, MESH_KIND_NUM_Z, MESH_PRECISION_EXACT, &mesh_tensor_module,     \
     false}
static const MeshBuiltinRoute routes[] = {{"S18",
                                           "S18.tt.normalize.v1",
                                           "distribution.normalize",
                                           1,
                                           {MESH_KIND_TT, 0, 0},
                                           MESH_KIND_TT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S18",
                                           "S18.tt.expectation.v1",
                                           "distribution.expectation",
                                           2,
                                           {MESH_KIND_TT, MESH_KIND_TT, 0},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S18",
                                           "S18.tt.expectation_unit_mass.v1",
                                           MESH_UNIT_MASS_EXPECTATION,
                                           2,
                                           {MESH_KIND_TT, MESH_KIND_TT, 0},
                                           MESH_KIND_NUM_Q,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S19",
                                           "S19.mpo.contract_applied.v1",
                                           "linear.contract_applied",
                                           3,
                                           {MESH_KIND_TT, MESH_KIND_MPO, MESH_KIND_TT},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S17",
                                           "S17.kronecker.contract_applied.v1",
                                           "linear.contract_applied",
                                           3,
                                           {MESH_KIND_CP, MESH_KIND_KRONECKER, MESH_KIND_CP},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S19",
                                           "B06.kronecker_to_mpo.v1",
                                           "convert.mpo",
                                           1,
                                           {MESH_KIND_KRONECKER, 0, 0},
                                           MESH_KIND_MPO,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S19",
                                           "S19.mpo.apply.v1",
                                           "linear.apply",
                                           2,
                                           {MESH_KIND_MPO, MESH_KIND_TT, 0},
                                           MESH_KIND_TT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S19",
                                           "S19.mpo.compose.v1",
                                           "linear.compose",
                                           2,
                                           {MESH_KIND_MPO, MESH_KIND_MPO, 0},
                                           MESH_KIND_MPO,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S19",
                                           "S19.mpo.transpose.v1",
                                           "linear.transpose",
                                           1,
                                           {MESH_KIND_MPO, 0, 0},
                                           MESH_KIND_MPO,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S19",
                                           "S19.mpo.trace.v1",
                                           "linear.trace",
                                           1,
                                           {MESH_KIND_MPO, 0, 0},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S17",
                                           "S17.kronecker.apply.v1",
                                           "linear.apply",
                                           2,
                                           {MESH_KIND_KRONECKER, MESH_KIND_CP, 0},
                                           MESH_KIND_CP,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S17",
                                           "S17.kronecker.compose.v1",
                                           "linear.compose",
                                           2,
                                           {MESH_KIND_KRONECKER, MESH_KIND_KRONECKER, 0},
                                           MESH_KIND_KRONECKER,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S17",
                                           "S17.kronecker.trace.v1",
                                           "linear.trace",
                                           1,
                                           {MESH_KIND_KRONECKER, 0, 0},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S17",
                                           "S17.kronecker.transpose.v1",
                                           "linear.transpose",
                                           1,
                                           {MESH_KIND_KRONECKER, 0, 0},
                                           MESH_KIND_KRONECKER,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          ROUTE("S18.tt.evaluate.v1", "function.evaluate"),
                                          ROUTE("S18.tt.sum.v1", "function.sum"),
                                          ROUTE("S18.tt.sum_conditioned.v1", "function.sum_conditioned"),
                                          {"S18",
                                           "S18.tt.condition.v1",
                                           "function.condition",
                                           1,
                                           {MESH_KIND_TT, 0, 0},
                                           MESH_KIND_TT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S18",
                                           "S18.tt.add.v1",
                                           "function.add",
                                           2,
                                           {MESH_KIND_TT, MESH_KIND_TT, 0},
                                           MESH_KIND_TT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S18",
                                           "S18.tt.multiply.v1",
                                           "function.multiply",
                                           2,
                                           {MESH_KIND_TT, MESH_KIND_TT, 0},
                                           MESH_KIND_TT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S18",
                                           "B05.cp_to_tt.v1",
                                           "convert.tt",
                                           1,
                                           {MESH_KIND_CP, 0, 0},
                                           MESH_KIND_TT,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false},
                                          {"S18",
                                           "S18.tt.contract.v1",
                                           "function.contract",
                                           2,
                                           {MESH_KIND_TT, MESH_KIND_TT, 0},
                                           MESH_KIND_NUM_Z,
                                           MESH_PRECISION_EXACT,
                                           &mesh_tensor_module,
                                           false}};
#undef ROUTE

static MeshApiStatus tensor_probe_for(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    if (mesh_tensor_is_tt_distribution(route))
        return mesh_tensor_probe_tt_distribution(ctx, route, in, req, out, bound);
    if (route->input_count == 3 && route->inputs[0] == MESH_KIND_TT)
        return mesh_tensor_probe_mpo_transfer(ctx, in, req, out, bound);
    if (route->input_count == 3)
        return mesh_tensor_probe_contract_applied(in, req, out, bound);
    if (route->inputs[0] == MESH_KIND_MPO)
        return mesh_tensor_probe_mpo(route, in, req, out, bound);
    if (route->inputs[0] == MESH_KIND_KRONECKER && route->output == MESH_KIND_MPO)
        return mesh_tensor_probe_k_to_mpo(in[0], req, out, bound);
    if (route->inputs[0] == MESH_KIND_KRONECKER)
        return mesh_tensor_probe_kronecker(route, in, req, out, bound);
    if (route->inputs[0] == MESH_KIND_CP)
        return mesh_tensor_probe_cp_to_tt(in[0], req, out, bound);
    if (!strcmp(route->operation_id, "function.condition"))
        return mesh_tensor_probe_tt_condition(in[0], req, out, bound);
    if (route->output == MESH_KIND_TT)
        return mesh_tensor_probe_transform(route, in, req, out, bound);
    if (route->input_count == 2)
        return mesh_tensor_probe_contract(ctx, in, req, out, bound);
    const size_t n = in[0]->layout[MESH_TRAIN_AXES], count = in[0]->layout[MESH_TRAIN_CELLS],
                 rank = in[0]->layout[MESH_TRAIN_MAX_RANK];
    size_t bits, visits = count, ops, sw, scratch, heap, twice_rank;
    const bool conditioned = !strcmp(route->operation_id, "function.sum_conditioned");
    size_t selection_bytes = 0, selection_work = 0;
    if (!strcmp(route->operation_id, "function.evaluate")) {
        const MeshAttr *a = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
        if (!a || req->attr_count != 1 || a->as.u64_list.length != n || (n && !a->as.u64_list.data))
            return MESH_INVALID;
        /* One coordinate per core, with rank-one boundary bonds. */
        if (n == 1) {
            visits = 1;
        } else if (n > 1) {
            size_t pair, interior, endpoint, selected;
            if (mesh_tensor_local_bond_pairs(in[0], &pair) &&
                mesh_api_mul_size(n - 2, pair, &interior) && mesh_api_mul_size(rank, 2, &endpoint) &&
                mesh_api_add_size(interior, endpoint, &selected) && selected < visits)
                visits = selected;
        }
    } else if (conditioned) {
        const MeshAttr *axes, *indices;
        if (!mesh_tensor_tt_condition_attributes(req, n, &axes, &indices))
            return MESH_INVALID;
        const size_t fixed = axes->as.u64_list.length;
        if (fixed && (!mesh_api_mul_size(n, sizeof(size_t), &selection_bytes) ||
                      !mesh_api_mul_size(n, fixed, &selection_work) ||
                      !mesh_api_add_size(selection_work, n, &selection_work) ||
                      !mesh_api_mul_size(selection_work, 4, &selection_work) ||
                      !mesh_api_add_size(selection_work, selection_bytes, &selection_work)))
            return MESH_RANGE;
    } else if (req->attr_count)
        return MESH_INVALID;
    const MeshDomain domain = in[0]->info.domain;
    if (domain == MESH_DOMAIN_INTERVAL || domain == MESH_DOMAIN_BOOL) {
        bits = domain == MESH_DOMAIN_INTERVAL ? 64 : 1;
    } else {
        if (!mesh_tensor_tt_effective_bits(in[0], &bits))
            return MESH_RANGE;
        if (n && !bits)
            bits = 1; /* Initial transfer boundary. */
    }
    /* mesh_num_bound takes the width of the reduced operands. It
     * already allows for cross-products during fraction reduction. */
    if (!mesh_api_mul_size(rank, 2, &twice_rank) ||
        !mesh_num_bound(domain, bits, &sw, &scratch) || !mesh_api_mul_size(visits, 3, &ops) ||
        !mesh_api_add_size(ops, 2, &ops) || !mesh_api_mul_size(ops, sw, &bound->work) ||
        !mesh_api_add_size(bound->work, visits, &bound->work) ||
        !mesh_api_add_size(bound->work, selection_work, &bound->work) ||
        !mesh_api_add_size(bound->work, 4096, &bound->work) ||
        !mesh_api_mul_size(rank, 2 * sizeof(MeshNum), &heap) || !mesh_api_add_size(scratch, heap, &scratch) ||
        !mesh_num_heap_bound(in[0]->info.domain, bits, twice_rank, &heap) ||
        !mesh_api_add_size(scratch, heap, &scratch) ||
        !mesh_api_add_size(scratch, selection_bytes, &scratch) ||
        !mesh_api_add_size(scratch, 4096, &bound->live_bytes))
        return MESH_RANGE;
    /* For each core the right, left and departing-bond visits each
     * fit within its nonempty cell iteration. Fixed axes also pay for
     * every shape test and offset step. Selection has its own bound. */
    if (mesh_api_v2(ctx) &&
        (!tensor_transfer_work(visits, 9, n, 10, &bound->work) ||
         !tensor_scratch_work(rank, &bound->work)))
        return MESH_RANGE;
    *out = mesh_native_scalar_metadata(in[0]->info.domain, bits);
    if (conditioned && !mesh_api_add_size(bound->live_bytes, out->retained_bytes, &bound->live_bytes))
        return MESH_RANGE;
    return MESH_OK;
}

static MeshApiStatus tensor_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return tensor_probe_for(NULL, route, in, req, out, bound);
}

static MeshApiStatus tensor_probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route,
                                         const MeshMetadata *const *in, const MeshRequest *req,
                                         MeshMetadata *out, MeshApiBound *bound)
{
    if (route->input_count == 3 && route->inputs[0] != MESH_KIND_TT)
        return mesh_tensor_probe_applied_metered(ctx, in, req, out, bound);
    if (route->inputs[0] == MESH_KIND_TT && !strcmp(route->operation_id, "function.condition")) {
        const MeshApiStatus status = mesh_tensor_probe_condition_metered(ctx, in[0], req, out, bound);
        if (status != MESH_OK)
            return status;
        const MeshAttr *axes = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
        const size_t fixed = axes->as.u64_list.length;
        size_t extra, width_work;
        if (mesh_tensor_condition_outer_bound(in[0], fixed, &extra) != MESH_OK ||
            !mesh_api_mul_size(fixed, 3 * sizeof(size_t) * CHAR_BIT, &width_work) ||
            !mesh_api_add_size(extra, width_work, &extra) ||
            !mesh_api_add_size(bound->work, extra, &bound->work))
            return MESH_RANGE;
        return MESH_OK;
    }
    return tensor_probe_for(ctx, route, in, req, out, bound);
}

/* SIZE_MAX marks a physical axis to sum out. The caller owns the table as
 * soon as allocation succeeds, including when later validation fails. */
static MeshApiStatus tensor_scalar_selection(MeshContext *ctx, const MeshValue *v, size_t n,
                                             const MeshAttr *axes, const MeshAttr *indices,
                                             size_t **selection, size_t *selection_bytes)
{
    MeshApiStatus s = tensor_step(ctx, 1);
    if (s != MESH_OK)
        return s;
    if (!mesh_api_mul_size(n, sizeof **selection, selection_bytes))
        return MESH_RANGE;
    *selection = mesh_api_alloc_storage(ctx, *selection_bytes, &s);
    if (s != MESH_OK)
        return s;
    s = tensor_step(ctx, n);
    if (s != MESH_OK)
        return s;
    for (size_t k = 0; k < n; k++)
        (*selection)[k] = SIZE_MAX;
    for (size_t i = 0; i < axes->as.u64_list.length; i++) {
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        size_t k = 0;
        for (; k < n; k++) {
            s = tensor_step(ctx, 2);
            if (s != MESH_OK)
                return s;
            if (mesh_tensor_ids(v)[k] == axes->as.u64_list.data[i])
                break;
        }
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (k == n)
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if ((*selection)[k] != SIZE_MAX)
            return MESH_INVALID;
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            return s;
        if (indices->as.u64_list.data[i] >= mesh_tensor_dims(v)[k])
            return MESH_INVALID;
        (*selection)[k] = (size_t)indices->as.u64_list.data[i];
    }
    return MESH_OK;
}

/* Summing or fixing each physical index leaves one boundary vector per bond.
 * The final bond has rank one, so its only entry is the requested scalar. */
static MeshApiStatus tensor_run_tt_scalar(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *v,
                                         const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *im[] = {&v->meta};
    MeshMetadata m;
    MeshApiBound b;
    MeshApiStatus s = tensor_probe(route, im, req, &m, &b);
    if (s != MESH_OK)
        return s;
    size_t n = v->meta.layout[MESH_TRAIN_AXES], maxrank = v->meta.layout[MESH_TRAIN_MAX_RANK], bytes = 0;
    const MeshAttr *axes = mesh_native_attr(req, "axes", MESH_ATTR_U64_LIST);
    const MeshAttr *indices = mesh_native_attr(req, "indices", MESH_ATTR_U64_LIST);
    const MeshAttr *ix = axes ? NULL : indices;
    if (mesh_api_v2(ctx))
        mesh_api_work_stage(ctx, "tensor transfer shape");
    if (ix) {
        for (size_t i = 0; i < n; i++) {
            s = tensor_step(ctx, 2);
            if (s != MESH_OK)
                return s;
            if (ix->as.u64_list.data[i] >= mesh_tensor_dims(v)[i])
                return MESH_INVALID;
        }
    }
    const bool metered = mesh_api_v2(ctx);
    s = mesh_api_admit(ctx, metered ? 0 : b.work, b.live_bytes);
    if (s != MESH_OK)
        return s;
    if (!metered) {
        s = mesh_api_begin_kernel(ctx, b.work);
        if (s != MESH_OK)
            return s;
    } else {
        mesh_api_work_stage(ctx, "tensor transfer setup");
    }
    MeshNum *a = NULL, *c = NULL, product = {0}, temp = {0};
    size_t *selection = NULL, selection_bytes = 0;
    MeshDomain domain = v->meta.info.domain;
    if (axes && axes->as.u64_list.length) {
        s = tensor_scalar_selection(ctx, v, n, axes, indices, &selection, &selection_bytes);
        if (s != MESH_OK)
            goto done;
    }
    s = tensor_step(ctx, 1);
    if (s != MESH_OK)
        goto done;
    if (!mesh_api_mul_size(maxrank, sizeof(MeshNum), &bytes)) {
        s = MESH_RANGE;
        goto done;
    }
    s = tensor_zero_scratch(ctx, maxrank, bytes, &a);
    if (s != MESH_OK)
        goto done;
    s = tensor_zero_scratch(ctx, maxrank, bytes, &c);
    if (s != MESH_OK)
        goto done;
    s = tensor_step(ctx, 1);
    if (s != MESH_OK)
        goto done;
    s = n ? mesh_num_i64(ctx, domain, 1, &a[0]) : mesh_num_copy(ctx, &mesh_tensor_cells(v)[0], &a[0]);
    if (s != MESH_OK)
        goto done;
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer cells");
    size_t offset = 0;
    for (size_t k = 0; k < n; k++) {
        s = tensor_step(ctx, 2);
        if (s != MESH_OK)
            goto done;
        size_t left = (size_t)mesh_tensor_ranks(v)[k], right = (size_t)mesh_tensor_ranks(v)[k + 1],
               d = (size_t)mesh_tensor_dims(v)[k];
        size_t coordinate = SIZE_MAX;
        if (ix) {
            coordinate = (size_t)ix->as.u64_list.data[k];
        } else {
            s = tensor_step(ctx, 1);
            if (s != MESH_OK)
                goto done;
            if (selection)
                coordinate = selection[k];
        }
        s = tensor_step(ctx, 1);
        if (s != MESH_OK)
            goto done;
        size_t begin = 0, end = d;
        if (coordinate != SIZE_MAX) {
            s = tensor_step(ctx, 1);
            if (s != MESH_OK)
                goto done;
            begin = coordinate;
            end = coordinate + 1;
        }
        for (size_t j = 0; j < right; j++) {
            s = tensor_step(ctx, 1);
            if (s != MESH_OK)
                goto done;
            s = mesh_num_i64(ctx, domain, 0, &c[j]);
            if (s != MESH_OK)
                goto done;
            for (size_t i = 0; i < left; i++) {
                s = tensor_step(ctx, 1);
                if (s != MESH_OK)
                    goto done;
                for (size_t x = begin; x < end; x++) {
                    /* Visit and five scalar operations for the core index. */
                    s = tensor_step(ctx, 6);
                    if (s != MESH_OK)
                        goto done;
                    s = mesh_num_mul(ctx, domain, &a[i],
                                     &mesh_tensor_cells(v)[offset + (i * d + x) * right + j], &product);
                    if (s != MESH_OK)
                        goto done;
                    s = mesh_num_add(ctx, domain, &c[j], &product, &temp);
                    mesh_num_clear(ctx, &product);
                    if (s != MESH_OK)
                        goto done;
                    mesh_num_clear(ctx, &c[j]);
                    c[j] = temp;
                    temp = (MeshNum){0};
                }
            }
        }
        s = tensor_step(ctx, left);
        if (s != MESH_OK)
            goto done;
        for (size_t i = 0; i < left; i++)
            mesh_num_clear(ctx, &a[i]);
        MeshNum *swap = a;
        a = c;
        c = swap;
        s = tensor_step(ctx, 3);
        if (s != MESH_OK)
            goto done;
        offset += left * d * right;
    }
    if (metered)
        mesh_api_work_stage(ctx, "tensor transfer result");
    s = mesh_native_number(ctx, domain, &a[0], out);
done:
    mesh_num_clear(ctx, &product);
    mesh_num_clear(ctx, &temp);
    mesh_api_free(ctx, selection, selection_bytes);
    if (a) {
        for (size_t i = 0; i < maxrank; i++)
            mesh_num_clear(ctx, &a[i]);
        mesh_api_free(ctx, a, bytes);
    }
    if (c) {
        for (size_t i = 0; i < maxrank; i++)
            mesh_num_clear(ctx, &c[i]);
        mesh_api_free(ctx, c, bytes);
    }
    if (!metered)
        mesh_api_end_kernel(ctx);
    return s;
}

static MeshApiStatus tensor_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                                const MeshRequest *req, MeshValue **out)
{
    if (mesh_tensor_is_tt_distribution(route))
        return mesh_tensor_run_tt_distribution(ctx, route, in, req, out);
    if (route->input_count == 3 && route->inputs[0] == MESH_KIND_TT)
        return mesh_tensor_run_mpo_transfer(ctx, in, req, out);
    if (route->input_count == 3)
        return mesh_tensor_run_contract_applied(ctx, in, req, out);
    if (route->inputs[0] == MESH_KIND_MPO)
        return mesh_tensor_run_mpo(ctx, route, in, req, out);
    if (route->inputs[0] == MESH_KIND_KRONECKER && route->output == MESH_KIND_MPO)
        return mesh_tensor_run_k_to_mpo(ctx, in[0], req, out);
    if (route->inputs[0] == MESH_KIND_KRONECKER)
        return mesh_tensor_run_kronecker(ctx, route, in, req, out);
    if (route->inputs[0] == MESH_KIND_CP)
        return mesh_tensor_run_cp_to_tt(ctx, in[0], req, out);
    if (!strcmp(route->operation_id, "function.condition"))
        return mesh_tensor_run_tt_condition(ctx, in[0], req, out);
    if (route->output == MESH_KIND_TT)
        return mesh_tensor_run_transform(ctx, route, in[0], in[1], req, out);
    if (route->input_count == 2)
        return mesh_tensor_run_contract(ctx, in[0], in[1], req, out);
    return tensor_run_tt_scalar(ctx, route, in[0], req, out);
}

static MeshApiStatus tensor_export_value(MeshContext *ctx, const MeshValue *v, const char *target,
                                  const MeshAttr *attrs, size_t count, MeshBlob *out)
{
    (void)ctx;
    (void)v;
    (void)target;
    (void)attrs;
    (void)count;
    (void)out;
    return MESH_UNSUPPORTED;
}

const MeshNativeModule mesh_tensor_module = {
    routes, sizeof routes / sizeof routes[0], tensor_import, tensor_probe, tensor_run, tensor_axis, tensor_export_value, tensor_destroy,
    .probe_metered = tensor_probe_metered};
