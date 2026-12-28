/* Dispatch low-rank, sparse and banded operations. CSC imports reuse CSR validation on the
 * transpose, then transpose once to canonical row storage. */
#include "specialists/linear/matrix_module.h"

static MeshApiStatus matrix_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                           const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound);
static MeshApiStatus matrix_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out);

static void matrix_destroy(MeshValue *v)
{
    if (!v->data.native.payload)
        return;
    if (v->meta.kind == MESH_KIND_CSR) {
        for (size_t i = 0; i < v->meta.layout[MESH_CSR_NNZ]; i++)
            mesh_num_clear(v->context, &mesh_matrix_csrvalues(v)[i]);
    } else {
        size_t n = v->meta.layout[MESH_MATRIX_CELLS];
        for (size_t i = 0; i < n; ++i)
            mesh_num_clear(v->context, &mesh_matrix_cells(v)[i]);
    }
}

bool mesh_matrix_supported(MeshDomain d)
{
    return d == MESH_DOMAIN_Z || d == MESH_DOMAIN_Q || d == MESH_DOMAIN_INTERVAL;
}

size_t mesh_matrix_fixed_coefficient_bits(MeshDomain domain)
{
    if (domain == MESH_DOMAIN_INTERVAL)
        return 64;
    return domain == MESH_DOMAIN_GF2 ? 1 : 0;
}

#define R(ID, OP, N, I1, OUT)                                                                                \
    {"S20", ID, OP, N, {MESH_KIND_LOW_RANK, I1}, OUT, MESH_PRECISION_EXACT, &mesh_matrix_module, false}

extern const MeshNativeModule mesh_matrix_module;
static const MeshBuiltinRoute routes[] = {
    R("S20.low_rank.apply.v1", "linear.apply", 2, MESH_KIND_NUM_VECTOR, MESH_KIND_NUM_VECTOR),
    R("S20.low_rank.transpose.v1", "linear.transpose", 1, MESH_KIND_LOW_RANK, MESH_KIND_LOW_RANK),
    R("S20.low_rank.add.v1", "linear.add", 2, MESH_KIND_LOW_RANK, MESH_KIND_LOW_RANK),
    R("S20.low_rank.compose.v1", "linear.compose", 2, MESH_KIND_LOW_RANK, MESH_KIND_LOW_RANK),
    R("S20.low_rank.trace.v1", "linear.trace", 1, MESH_KIND_LOW_RANK, MESH_KIND_NUM_Z),
    {"S21",
     "S21.csr.apply.v1",
     "linear.apply",
     2,
     {MESH_KIND_CSR, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S21",
     "S21.csr.transpose.v1",
     "linear.transpose",
     1,
     {MESH_KIND_CSR},
     MESH_KIND_CSR,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S21",
     "S21.csr.add.v1",
     "linear.add",
     2,
     {MESH_KIND_CSR, MESH_KIND_CSR},
     MESH_KIND_CSR,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S21",
     "S21.csr.compose.v1",
     "linear.compose",
     2,
     {MESH_KIND_CSR, MESH_KIND_CSR},
     MESH_KIND_CSR,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S22",
     "S22.banded.apply.v1",
     "linear.apply",
     2,
     {MESH_KIND_BANDED, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S22",
     "S22.banded.transpose.v1",
     "linear.transpose",
     1,
     {MESH_KIND_BANDED},
     MESH_KIND_BANDED,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S22",
     "S22.banded.compose.v1",
     "linear.compose",
     2,
     {MESH_KIND_BANDED, MESH_KIND_BANDED},
     MESH_KIND_BANDED,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false},
    {"S22",
     "S22.banded.solve.v1",
     "linear.solve_tridiagonal",
     2,
     {MESH_KIND_BANDED, MESH_KIND_NUM_VECTOR},
     MESH_KIND_NUM_VECTOR,
     MESH_PRECISION_EXACT,
     &mesh_matrix_module,
     false}};

MeshApiStatus mesh_matrix_add_product(MeshContext *ctx, MeshDomain d, MeshNum *acc, const MeshNum *x,
                                      const MeshNum *y)
{
    MeshNum p = {0}, sum = {0};
    MeshApiStatus s = mesh_num_mul(ctx, d, x, y, &p);
    if (s == MESH_OK)
        s = mesh_num_add(ctx, d, acc, &p, &sum);
    mesh_num_clear(ctx, &p);
    if (s == MESH_OK) {
        mesh_num_clear(ctx, acc);
        *acc = sum;
    } else
        mesh_num_clear(ctx, &sum);
    return s;
}

static MeshApiStatus matrix_import(MeshContext *ctx, const char *id, const void *p, size_t sz,
                                   MeshValue **out)
{
    if (!strcmp(id, "linear.csc@1")) {
        if (!p || sz != sizeof(MeshCscInput))
            return MESH_INVALID;
        const MeshCscInput *x = p;
        MeshCsrInput transposed = {x->domain,
                                   x->columns,
                                   x->rows,
                                   x->nnz,
                                   x->column_offsets,
                                   x->row_indices,
                                   x->column_offset_count,
                                   x->row_index_count,
                                   x->values,
                                   x->value_count};
        MeshValue *tmp = NULL;
        MeshApiStatus s = mesh_matrix_import_csr(ctx, "linear.csr@1", &transposed, sizeof transposed, &tmp);
        if (s != MESH_OK)
            return s;
        const MeshValue *args[] = {tmp};
        MeshRequest req = {"linear.transpose", NULL, 0};
        const MeshBuiltinRoute *r = NULL;
        for (size_t i = 0; i < sizeof routes / sizeof routes[0]; i++)
            if (!strcmp(routes[i].implementation_id, "S21.csr.transpose.v1")) {
                r = &routes[i];
                break;
            }
        s = r ? mesh_matrix_run_csr(ctx, r, args, &req, out) : MESH_INTERNAL;
        mesh_value_release(tmp);
        return s;
    }
    MeshApiStatus s = mesh_matrix_import_lr(ctx, id, p, sz, out);
    if (s == MESH_UNSUPPORTED)
        s = mesh_matrix_import_csr(ctx, id, p, sz, out);
    return s == MESH_UNSUPPORTED ? mesh_matrix_import_band(ctx, id, p, sz, out) : s;
}

static MeshApiStatus matrix_probe_metered(MeshContext *ctx, const MeshBuiltinRoute *route,
                                         const MeshMetadata *const *in, const MeshRequest *req,
                                         MeshMetadata *out, MeshApiBound *bound)
{
    if (route->inputs[0] == MESH_KIND_BANDED)
        return mesh_matrix_probe_band(ctx, route, in, req, out, bound);
    if (route->inputs[0] == MESH_KIND_CSR)
        return mesh_matrix_probe_csr(route, in, req, out, bound);
    return mesh_matrix_probe_low_rank(route, in, req, out, bound);
}

const MeshNativeModule mesh_matrix_module = {
    routes, sizeof routes / sizeof routes[0], matrix_import, matrix_probe, matrix_run, NULL, NULL, matrix_destroy,
    matrix_probe_metered};

static MeshApiStatus matrix_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                  const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    return matrix_probe_metered(NULL, route, in, req, out, bound);
}

static MeshApiStatus matrix_run(MeshContext *ctx, const MeshBuiltinRoute *route, const MeshValue *const *in,
                         const MeshRequest *req, MeshValue **out)
{
    if (route->inputs[0] == MESH_KIND_BANDED)
        return mesh_matrix_run_band(ctx, route, in, req, out);
    if (route->inputs[0] == MESH_KIND_CSR)
        return mesh_matrix_run_csr(ctx, route, in, req, out);
    return mesh_matrix_run_low_rank(ctx, route, in, req, out);
}
