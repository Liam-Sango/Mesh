/* Compare grouped products and tensor operators with explicit dense tables. */
#include <mesh/formats/legacy.h>
#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#include "linx.h"

enum { AXES = 5, DIM = 1 << AXES };
enum { RAYLEIGH, SUM, EVALUATE, CONTRACT, APPLIED, APPLY, COMPOSE, TRACE, TRANSPOSE, CONVERT };

typedef struct {
    LxRoute route;
    size_t operation;
    bool mpo;
} TensorRoute;

static const TensorRoute routes[] = {
    {{"S03.rayleigh.v1", "linear.rayleigh", "dense_rayleigh_quotient"}, RAYLEIGH, false},
    {{"S16.grouped.sum.v1", "function.sum", "dense_table_sum"}, SUM, false},
    {{"S16.grouped.evaluate_counts.v1", "function.evaluate_counts", "dense_direct_index"}, EVALUATE, false},
    {{"S16.grouped.contract.v1", "function.contract", "dense_dot_product"}, CONTRACT, false},
    {{"S17.kronecker.contract_applied.v1", "linear.contract_applied", "dense_bilinear_form"}, APPLIED, false},
    {{"S17.kronecker.apply.v1", "linear.apply", "dense_matrix_vector"}, APPLY, false},
    {{"S17.kronecker.compose.v1", "linear.compose", "dense_matrix_product"}, COMPOSE, false},
    {{"S17.kronecker.trace.v1", "linear.trace", "dense_trace"}, TRACE, false},
    {{"S17.kronecker.transpose.v1", "linear.transpose", "dense_transpose"}, TRANSPOSE, false},
    {{"S19.mpo.contract_applied.v1", "linear.contract_applied", "dense_bilinear_form"}, APPLIED, true},
    {{"B06.kronecker_to_mpo.v1", "convert.mpo", "dense_copy"}, CONVERT, true},
    {{"S19.mpo.apply.v1", "linear.apply", "dense_matrix_vector"}, APPLY, true},
    {{"S19.mpo.compose.v1", "linear.compose", "dense_matrix_product"}, COMPOSE, true},
    {{"S19.mpo.transpose.v1", "linear.transpose", "dense_transpose"}, TRANSPOSE, true},
    {{"S19.mpo.trace.v1", "linear.trace", "dense_trace"}, TRACE, true},
};

typedef struct {
    size_t n;
    uint64_t counts[4];
    double a[DIM * DIM], b[DIM * DIM], x[DIM], y[DIM];
} TensorData;

static const uint64_t ids[AXES] = {0, 1, 2, 3, 4};
static const uint64_t arities[AXES] = {2, 2, 2, 2, 2};

static size_t bit(size_t index, size_t axes, size_t axis)
{
    return (index >> (axes - axis - 1)) & 1;
}

static void tensor_reference(const void *data, size_t operation, double *out)
{
    const TensorData *d = data;
    const size_t n = d->n;
    switch (operation) {
    case RAYLEIGH:
    case APPLIED: {
        double product[DIM];
        lx_matvec(d->a, d->x, product, n, n);
        out[0] = operation == RAYLEIGH ? lx_dot(d->x, product, n) / lx_dot(d->x, d->x, n)
                                       : lx_dot(d->y, product, n);
        break;
    }
    case SUM:
        out[0] = 0;
        for (size_t i = 0; i < n; ++i)
            out[0] += d->x[i];
        break;
    case EVALUATE: {
        /* A canonical representative of each binary group has its ones last. */
        size_t point = 0;
        for (size_t i = 0; i < 4; i += 2) {
            point <<= d->counts[i] + d->counts[i + 1];
            point |= ((size_t)1 << d->counts[i + 1]) - 1;
        }
        out[0] = d->x[point];
        break;
    }
    case CONTRACT:
        out[0] = lx_dot(d->x, d->y, n);
        break;
    case APPLY:
        lx_matvec(d->a, d->x, out, n, n);
        break;
    case COMPOSE:
        lx_product(d->a, d->b, out, n, n, n);
        break;
    case TRACE:
        out[0] = 0;
        for (size_t i = 0; i < n; ++i)
            out[0] += d->a[i * n + i];
        break;
    case TRANSPOSE:
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                out[j * n + i] = d->a[i * n + j];
        break;
    case CONVERT:
        memcpy(out, d->a, n * n * sizeof *out);
        break;
    }
}

static MeshValue *vector_tensor(MeshContext *ctx, size_t axes, bool tt, const int64_t *factor)
{
    if (tt) {
        const uint64_t ranks[AXES + 1] = {1, 1, 1, 1, 1, 1};
        const MeshTtI64Input input = {ids, arities, ranks, axes, factor, 2 * axes};
        return lx_import(ctx, "function.tt@1", &input, sizeof input);
    }
    const MeshCpI64Input input = {ids, arities, axes, 1, factor, 2 * axes};
    return lx_import(ctx, "function.cp@1", &input, sizeof input);
}

static MeshValue *operator_tensor(MeshContext *ctx, size_t axes, bool mpo, size_t seed, double *dense)
{
    int64_t factors[8 * AXES];
    for (size_t t = 0; t < 2; ++t)
        for (size_t k = 0; k < axes; ++k)
            for (size_t i = 0; i < 2; ++i)
                for (size_t j = 0; j < 2; ++j)
                    factors[(t * axes + k) * 4 + i * 2 + j] =
                        (int64_t)((seed + (k + 1) * (t + 1) + 3 * i + 2 * j) % 5) - 2;

    const size_t n = (size_t)1 << axes;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j)
            for (size_t t = 0; t < 2; ++t) {
                double value = 1;
                for (size_t k = 0; k < axes; ++k)
                    value *= factors[(t * axes + k) * 4 + 2 * bit(i, axes, k) + bit(j, axes, k)];
                dense[i * n + j] += value;
            }
    if (!mpo) {
        const MeshKroneckerI64Input input = {ids, ids, arities, arities, axes, 2, factors, axes * 8};
        return lx_import(ctx, "linear.kronecker_sum@1", &input, sizeof input);
    }

    int64_t coeff[16 * AXES] = {0};
    uint64_t ranks[AXES + 1] = {1, 2, 2, 2, 2, 1};
    ranks[axes] = 1;
    size_t offset = 0;
    for (size_t k = 0; k < axes; ++k) {
        for (size_t t = 0; t < 2; ++t)
            for (size_t entry = 0; entry < 4; ++entry)
                coeff[offset + ((k ? t : 0) * 4 + entry) * ranks[k + 1] + (k + 1 < axes ? t : 0)] =
                    factors[(t * axes + k) * 4 + entry];
        offset += 4 * ranks[k] * ranks[k + 1];
    }
    const MeshMpoI64Input input = {ids, ids, arities, arities, ranks, axes, coeff, offset};
    return lx_import(ctx, "linear.mpo@1", &input, sizeof input);
}

static void check_tensor(MeshContext *ctx, const MeshValue *value, size_t axes, const double *expected)
{
    MeshValueInfo info;
    lx_ok(ctx, mesh_value_describe(value, &info), "tensor description");
    lx_require(info.logical_axis_count_known && info.logical_axis_count == axes, "wrong tensor axes");
    for (size_t i = 0; i < ((size_t)1 << axes); ++i) {
        uint64_t indices[AXES];
        for (size_t k = 0; k < axes; ++k)
            indices[k] = bit(i, axes, k);
        const MeshAttr attr = LX_LIST("indices", indices, axes);
        MeshValue *entry = lx_call(ctx, NULL, "function.evaluate", &attr, 1, value, NULL, NULL);
        lx_equal(lx_read(ctx, entry), expected[i]);
        mesh_value_release(entry);
    }
}

static void check_operator(MeshContext *ctx, const MeshValue *mat, size_t axes, bool mpo, const double *dense)
{
    const size_t n = (size_t)1 << axes;
    for (size_t j = 0; j < n; ++j) {
        int64_t factor[2 * AXES] = {0};
        double column[DIM];
        for (size_t k = 0; k < axes; ++k)
            factor[2 * k + bit(j, axes, k)] = 1;
        for (size_t i = 0; i < n; ++i)
            column[i] = dense[i * n + j];
        MeshValue *basis = vector_tensor(ctx, axes, mpo, factor);
        MeshValue *result = lx_call(ctx, NULL, "linear.apply", NULL, 0, mat, basis, NULL);
        check_tensor(ctx, result, axes, column);
        mesh_value_release(result);
        mesh_value_release(basis);
    }
}

static void run(const TensorRoute *route, size_t scale)
{
    const size_t axes = scale + 2, n = (size_t)1 << axes, op = route->operation;
    TensorData data = {.n = n, .counts = {axes - 2, 1, 0, 1}};
    MeshContext *ctx = lx_context();
    MeshValue *a = NULL, *b = NULL, *x = NULL, *y = NULL, *result;
    const MeshAttr count_attr = LX_LIST("counts", data.counts, 4);
    lx_variant(scale);
    if (op == RAYLEIGH) {
        MeshLinearAxisGroup groups[] = {{axes - 1, {1, 2}, {3, 1}, -1}, {1, {2, -1}, {1, 5}, 2}};
        const MeshLinearModel model = {groups, LX_COUNT(groups)};
        a = lx_import(ctx, "legacy.linear_groups@1", &model, sizeof model);
        for (size_t i = 0; i < n; ++i) {
            data.x[i] = 1;
            for (size_t k = 0; k < axes; ++k)
                data.x[i] *= groups[k + 1 == axes].vector[bit(i, axes, k)];
            for (size_t k = 0; k < axes; ++k) {
                const size_t j = i ^ ((size_t)1 << (axes - k - 1));
                const MeshLinearAxisGroup *group = &groups[k + 1 == axes];
                data.a[i * n + i] += group->diagonal[bit(i, axes, k)];
                data.a[i * n + j] = group->off_diagonal;
            }
        }
        result = lx_call(ctx, route->route.pin, route->route.operation, NULL, 0, a, NULL, NULL);
    } else if (op <= CONTRACT) {
        const MeshAxisGroup groups[] = {{0, axes - 1, 2}, {axes - 1, 1, 2}};
        const int64_t factor[] = {2, -1, 3, 2}, other[] = {1, 3, -2, 1};
        MeshGroupedProductI64Input input = {groups, LX_COUNT(groups), factor, LX_COUNT(factor)};
        a = lx_import(ctx, "function.grouped_product@1", &input, sizeof input);
        if (op == CONTRACT) {
            input.coefficients = other;
            b = lx_import(ctx, "function.grouped_product@1", &input, sizeof input);
        }
        for (size_t i = 0; i < n; ++i) {
            data.x[i] = data.y[i] = 1;
            for (size_t k = 0; k < axes; ++k) {
                const size_t slot = 2 * (k + 1 == axes) + bit(i, axes, k);
                data.x[i] *= factor[slot];
                data.y[i] *= other[slot];
            }
        }
        result = lx_call(ctx, route->route.pin, route->route.operation,
                         op == EVALUATE ? &count_attr : NULL, op == EVALUATE, a, b, NULL);
    } else {
        a = operator_tensor(ctx, axes, route->mpo && op != CONVERT, 1, data.a);
        if (op == COMPOSE)
            b = operator_tensor(ctx, axes, route->mpo, 3, data.b);
        if (op == APPLIED || op == APPLY) {
            int64_t xf[2 * AXES], yf[2 * AXES];
            for (size_t k = 0; k < axes; ++k) {
                xf[2 * k] = k % 2 ? 3 : 1;
                xf[2 * k + 1] = -2;
                yf[2 * k] = -1;
                yf[2 * k + 1] = 3;
            }
            for (size_t i = 0; i < n; ++i) {
                data.x[i] = data.y[i] = 1;
                for (size_t k = 0; k < axes; ++k) {
                    data.x[i] *= xf[2 * k + bit(i, axes, k)];
                    data.y[i] *= yf[2 * k + bit(i, axes, k)];
                }
            }
            x = vector_tensor(ctx, axes, route->mpo, xf);
            if (op == APPLIED)
                y = vector_tensor(ctx, axes, route->mpo, yf);
        }
        result = op == APPLIED
                     ? lx_call(ctx, route->route.pin, route->route.operation, NULL, 0, y, a, x)
                     : lx_call(ctx, route->route.pin, route->route.operation, NULL, 0, a, x ? x : b, NULL);
    }

    const bool matrix = op == COMPOSE || op == TRANSPOSE || op == CONVERT;
    const size_t cells = matrix ? n * n : op == APPLY ? n : 1;
    double expected[DIM * DIM];
    tensor_reference(&data, op, expected);
    if (op == RAYLEIGH) {
        MeshInterval interval;
        lx_ok(ctx, mesh_value_get_interval(ctx, result, &interval), "Rayleigh interval");
        lx_require(interval.lower <= expected[0] && expected[0] <= interval.upper, "Rayleigh outside enclosure");
        lx_equal(interval.upper, interval.lower);
    } else if (matrix) {
        check_operator(ctx, result, axes, route->mpo, expected);
    } else if (op == APPLY) {
        check_tensor(ctx, result, axes, expected);
    } else {
        lx_equal(lx_read(ctx, result), expected[0]);
    }

    lx_report(&route->route, scale, "binary_axes", axes, "decoded dense operands to mathematical result",
              (cells + (op == RAYLEIGH || op == APPLIED ? n : 0)) * sizeof *expected,
              cells, tensor_reference, &data, op, expected, cells);
    mesh_value_release(result);
    mesh_value_release(y);
    mesh_value_release(x);
    mesh_value_release(b);
    mesh_value_release(a);
    lx_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t i = 0; i < LX_COUNT(routes); ++i)
        for (size_t scale = 0; scale < LX_COUNT(lx_scales); ++scale)
            run(&routes[i], scale);
    return 0;
}
