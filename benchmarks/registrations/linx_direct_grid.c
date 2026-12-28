/* Dense comparisons for direct linear systems, Sylvester equations and networks. */
#include <mesh/formats/blocks.h>
#include <mesh/formats/laplacian.h>
#include <mesh/formats/schur.h>
#include "linx.h"

enum { LIMIT = 9, CELLS = LIMIT * LIMIT };
enum { BAND, BLOCK, BAREISS, SCHUR, SPECTRUM, NETWORK };
enum { APPLY, TRANSPOSE, COMPOSE, SOLVE, TRACE, DETERMINANT, CONDENSE, PREPARE, POTENTIAL, ENERGY, RESISTANCE };

typedef struct {
    LxRoute route;
    size_t family, op;
} DirectRoute;

static const DirectRoute routes[] = {
    {{"S22.banded.apply.v1", "linear.apply", "dense_matrix_vector"}, BAND, APPLY},
    {{"S22.banded.transpose.v1", "linear.transpose", "dense_transpose"}, BAND, TRANSPOSE},
    {{"S22.banded.compose.v1", "linear.compose", "dense_matrix_product"}, BAND, COMPOSE},
    {{"S22.banded.solve.v1", "linear.solve_tridiagonal", "dense_gaussian_solve"}, BAND, SOLVE},
    {{"S64.blocks.apply.v1", "linear.block_apply", "dense_matrix_vector"}, BLOCK, APPLY},
    {{"S64.blocks.solve.v1", "linear.solve", "dense_gaussian_solve"}, BLOCK, SOLVE},
    {{"S64.blocks.trace.v1", "linear.block_trace", "dense_trace"}, BLOCK, TRACE},
    {{"S64.blocks.determinant.v1", "linear.determinant", "dense_gaussian_determinant"}, BLOCK, DETERMINANT},
    {{"S71.bareiss.solve.v1", "linear.solve", "dense_gaussian_solve"}, BAREISS, SOLVE},
    {{"S71.bareiss.determinant.v1", "linear.determinant", "dense_gaussian_determinant"}, BAREISS, DETERMINANT},
    {{"S72.schur.condense.v1", "linear.condense", "dense_interior_elimination"}, SCHUR, CONDENSE},
    {{"S72.schur.solve.v1", "linear.schur_solve", "dense_gaussian_solve"}, SCHUR, SOLVE},
    {{"S73.sylvester.prepare.v1", "sylvester.prepare", "dense_eigensystem_identity_checks"}, SPECTRUM, PREPARE},
    {{"S73.sylvester.solve.v1", "sylvester.solve", "vectorized_dense_gaussian_solve"}, SPECTRUM, SOLVE},
    {{"S75.network.potential.v1", "network.potential", "grounded_dense_gaussian_solve"}, NETWORK, POTENTIAL},
    {{"S75.network.energy.v1", "network.energy", "grounded_dense_gaussian_energy"}, NETWORK, ENERGY},
    {{"S75.network.resistance.v1", "network.resistance", "grounded_dense_unit_current_solve"}, NETWORK, RESISTANCE},
};

typedef struct {
    size_t n;
    double a[CELLS], b[CELLS], x[CELLS], u[CELLS], v[CELLS], eig[LIMIT];
} DirectData;

static void direct_reference(const void *input, size_t task, double *out)
{
    const DirectData *d = input;
    const DirectRoute *route = &routes[task];
    const size_t n = d->n;
    switch (route->op) {
    case APPLY:
        lx_matvec(d->a, d->x, out, n, n);
        break;
    case TRANSPOSE:
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                out[j * n + i] = d->a[i * n + j];
        break;
    case COMPOSE:
        lx_product(d->a, d->b, out, n, n, n);
        break;
    case TRACE:
        out[0] = 0;
        for (size_t i = 0; i < n; ++i)
            out[0] += d->a[i * n + i];
        break;
    case DETERMINANT:
        out[0] = lx_solve(d->a, NULL, n, NULL);
        break;
    case PREPARE: {
        double uv[CELLS], au[CELLS];
        lx_product(d->u, d->v, uv, n, n, n);
        lx_product(d->a, d->u, au, n, n, n);
        out[0] = 1;
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                if (uv[i * n + j] != (i == j) || au[i * n + j] != d->u[i * n + j] * d->eig[j])
                    out[0] = 0;
        break;
    }
    case SOLVE:
        if (route->family == SPECTRUM) {
            const size_t order = n * n, stride = order + 1;
            double system[LX_MAX_SYSTEM * (LX_MAX_SYSTEM + 1)];
            for (size_t i = 0; i < n; ++i)
                for (size_t j = 0; j < n; ++j) {
                    double *row = system + (i * n + j) * stride;
                    for (size_t k = 0; k < n; ++k)
                        for (size_t l = 0; l < n; ++l)
                            row[k * n + l] = (l == j ? d->a[i * n + k] : 0) +
                                             (i == k ? d->b[l * n + j] : 0);
                    row[order] = d->x[i * n + j];
                }
            lx_eliminate(system, order, stride);
            lx_backsolve(system, order, stride, order, out);
        } else if (route->family == SCHUR) {
            double full[LIMIT];
            lx_solve(d->a, d->x, n, full);
            memcpy(out, full, 2 * sizeof *out);
        } else {
            lx_solve(d->a, d->x, n, out);
        }
        break;
    case CONDENSE: {
        /* Eliminate the trailing variables in a single dense augmented system. */
        const size_t stride = n + 1;
        double aug[LIMIT * (LIMIT + 1)];
        for (size_t i = 0; i < n; ++i) {
            memcpy(aug + i * stride, d->a + i * n, n * sizeof *aug);
            aug[i * stride + n] = d->x[i];
        }
        for (size_t k = 2; k < n; ++k)
            for (size_t i = 0; i < n; ++i) {
                if (i == k)
                    continue;
                const double ratio = aug[i * stride + k] / aug[k * stride + k];
                for (size_t j = 0; j < stride; ++j)
                    aug[i * stride + j] -= ratio * aug[k * stride + j];
            }
        for (size_t i = 0; i < 2; ++i) {
            out[3 * i] = aug[i * stride];
            out[3 * i + 1] = aug[i * stride + 1];
            out[3 * i + 2] = aug[i * stride + n];
        }
        break;
    }
    case POTENTIAL: case ENERGY: case RESISTANCE: {
        double solution[LIMIT];
        lx_solve(d->a, d->x, n, solution);
        out[0] = route->op == ENERGY ? lx_dot(solution, d->x, n) : solution[n - 1];
        break;
    }
    }
}

static size_t direct_scratch(const DirectRoute *route, size_t n)
{
    switch (route->op) {
    case DETERMINANT: return n * n;
    case PREPARE: return 2 * n * n;
    case CONDENSE: return n * (n + 1);
    case POTENTIAL: case ENERGY: case RESISTANCE: return n + n * (n + 1);
    case SOLVE:
        if (route->family == SPECTRUM)
            return n * n * (n * n + 1);
        return n * (n + 1) + (route->family == SCHUR ? n : 0);
    default: return 0;
    }
}

static MeshValue *banded(MeshContext *ctx, size_t n, const double *dense, size_t lower, size_t upper)
{
    const size_t width = 1 + lower + upper;
    double band[LIMIT * 5] = {0};
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j)
            if (j + lower >= i && i + upper >= j)
                band[i * width + j + lower - i] = dense[i * n + j];
    MeshNumberInput values[LIMIT * 5];
    uint32_t limbs[2 * LIMIT * 5];
    lx_numbers(band, n * width, values, limbs);
    const MeshBandedInput input = {MESH_DOMAIN_Q, n, lower, upper, values, n * width};
    return lx_import(ctx, "linear.banded@1", &input, sizeof input);
}

static MeshValue *block_matrix(MeshContext *ctx, DirectData *data)
{
    const size_t n = data->n;
    double blocks[CELLS] = {0}, transform[CELLS] = {0};
    size_t offsets[LIMIT + 1] = {0}, count = 1;
    for (size_t i = 0; i < n; ++i) {
        data->u[i * n + i] = data->v[i * n + i] = 1;
        blocks[i * n + i] = (double)(4 + i % 3);
        if (i % 2 == 0 && i + 1 < n) {
            blocks[i * n + i + 1] = 1;
            blocks[(i + 1) * n + i] = -1;
        }
        if (i % 2 || i + 1 == n)
            offsets[count++] = i + 1;
        if (i % 2 && i + 1 < n) {
            data->u[i * n + i + 1] = 1;
            data->v[i * n + i + 1] = -1;
        }
    }
    lx_product(data->u, blocks, transform, n, n, n);
    lx_product(transform, data->v, data->a, n, n, n);

    MeshNumberInput a[CELLS], u[CELLS], v[CELLS];
    uint32_t al[2 * CELLS], ul[2 * CELLS], vl[2 * CELLS];
    lx_numbers(data->a, n * n, a, al);
    lx_numbers(data->u, n * n, u, ul);
    lx_numbers(data->v, n * n, v, vl);
    const MeshBlocksInput input = {n, a, u, v, n * n, offsets, count};
    return lx_import(ctx, "linear.blocks@1", &input, sizeof input);
}

static MeshValue *schur(MeshContext *ctx, DirectData *data)
{
    const size_t n = data->n;
    double packed[CELLS] = {6, -1, 1, 7};
    data->a[0] = 6;
    data->a[1] = -1;
    data->a[n] = 1;
    data->a[n + 1] = 7;
    size_t sizes[LIMIT], cells = 4;
    for (size_t i = 2; i < n; ++i) {
        sizes[i - 2] = 1;
        packed[cells++] = data->a[i * n + i] = (double)(3 + i % 3);
        packed[cells++] = data->a[i * n] = 1;
        packed[cells++] = data->a[i * n + 1] = -1;
        packed[cells++] = data->a[i] = i % 2 ? -1 : 1;
        packed[cells++] = data->a[n + i] = 2;
    }
    MeshNumberInput entries[CELLS];
    uint32_t limbs[2 * CELLS];
    lx_numbers(packed, cells, entries, limbs);
    const MeshSchurInput input = {2, n - 2, sizes, entries, cells};
    return lx_import(ctx, "linear.schur@1", &input, sizeof input);
}

static MeshValue *spectrum_vector(MeshContext *ctx, size_t n, size_t seed, double *mat,
                                   double *u, double *v, double *eig)
{
    const size_t cells = n * n;
    double input[3 * CELLS + LIMIT] = {0}, ud[CELLS];
    for (size_t i = 0; i < n; ++i) {
        u[i * n + i] = v[i * n + i] = 1;
        eig[i] = (double)(seed + i);
        if (i % 2 == 0 && i + 1 < n) {
            u[i * n + i + 1] = 1;
            v[i * n + i + 1] = -1;
        }
    }
    for (size_t i = 0; i < cells; ++i)
        ud[i] = u[i] * eig[i % n];
    lx_product(ud, v, mat, n, n, n);
    memcpy(input, mat, cells * sizeof *input);
    memcpy(input + cells, u, cells * sizeof *input);
    memcpy(input + 2 * cells, v, cells * sizeof *input);
    memcpy(input + 3 * cells, eig, n * sizeof *input);
    return lx_vector(ctx, MESH_DOMAIN_Q, input, 3 * cells + n);
}

static MeshValue *network(MeshContext *ctx, DirectData *data)
{
    const size_t n = data->n;
    size_t from[LIMIT * 2], to[LIMIT * 2], count = 0;
    double conductance[LIMIT * 2];
    for (size_t i = 0; i <= n; ++i)
        for (size_t j = i + 1; j <= n && j <= i + 2; ++j) {
            const double weight = (double)(1 + (i + 2 * j) % 3);
            from[count] = i;
            to[count] = j;
            conductance[count++] = weight;
            data->a[(j - 1) * n + j - 1] += weight;
            if (i) {
                data->a[(i - 1) * n + i - 1] += weight;
                data->a[(i - 1) * n + j - 1] -= weight;
                data->a[(j - 1) * n + i - 1] -= weight;
            }
        }
    MeshNumberInput values[LIMIT * 2];
    uint32_t limbs[4 * LIMIT];
    lx_numbers(conductance, count, values, limbs);
    const MeshLaplacianInput input = {n + 1, count, 0, from, to, values};
    return lx_import(ctx, "linear.laplacian@1", &input, sizeof input);
}

static void run(size_t task, size_t scale)
{
    const DirectRoute *route = &routes[task];
    if (!grid_selected_case(route->route.pin, lx_scales[scale])) return;
    grid_variant(lx_scales[scale]);
    const size_t family = route->family, op = route->op;
    const size_t n = family == SPECTRUM ? 2 + scale : 3 + 2 * scale;
    const size_t n2 = n * n;
    DirectData data = {.n = n};
    for (size_t i = 0; i < n2; ++i)
        data.x[i] = (double)((i * 3 + 1) % 7) - 3;

    MeshContext *ctx = lx_context();
    MeshValue *a = NULL, *b = NULL, *c = NULL, *result;
    MeshAttr attrs[2];
    size_t attr_count = 0, cells = 1;
    if (family == BAND || family == BAREISS) {
        for (size_t i = 0; i < n; ++i) {
            data.a[i * n + i] = (double)(4 + i % 3);
            data.b[i * n + i] = 2;
            if (i + 1 < n) {
                data.a[i * n + i + 1] = 1;
                data.a[(i + 1) * n + i] = -1;
                data.b[(i + 1) * n + i] = (double)(1 + i % 2);
            }
            if (op != SOLVE && i + 2 < n && scale)
                data.a[i * n + i + 2] = -2;
        }
        if (family == BAND) {
            a = banded(ctx, n, data.a, 1, op != SOLVE && scale ? 2 : 1);
            if (op == COMPOSE)
                b = banded(ctx, n, data.b, 1, 0);
        } else {
            MeshNumberInput numbers[CELLS];
            uint32_t limbs[2 * CELLS];
            /* Require pivoting in the independent determinant and solve. */
            for (size_t i = 0; i < n; ++i) {
                const double tmp = data.a[i];
                data.a[i] = data.a[n + i];
                data.a[n + i] = tmp;
            }
            lx_numbers(data.a, n2, numbers, limbs);
            const MeshBareissInput input = {n, numbers, n2};
            a = lx_import(ctx, "linear.bareiss@1", &input, sizeof input);
        }
        if (op == TRANSPOSE || op == COMPOSE)
            cells = n2;
    } else if (family == BLOCK) {
        a = block_matrix(ctx, &data);
    } else if (family == SCHUR) {
        a = schur(ctx, &data);
        b = lx_vector(ctx, MESH_DOMAIN_Q, data.x, n);
        cells = op == SOLVE ? 2 : 6;
    } else if (family == SPECTRUM) {
        a = spectrum_vector(ctx, n, 1, data.a, data.u, data.v, data.eig);
        attrs[0] = LX_U64("size", n);
        if (op == PREPARE) {
            attr_count = 1;
        } else {
            double u[CELLS] = {0}, v[CELLS] = {0}, eig[LIMIT];
            MeshValue *right = spectrum_vector(ctx, n, 3, data.b, u, v, eig);
            MeshValue *left = lx_call(ctx, NULL, "sylvester.prepare", attrs, 1, a, NULL, NULL);
            b = lx_call(ctx, NULL, "sylvester.prepare", attrs, 1, right, NULL, NULL);
            mesh_value_release(right);
            mesh_value_release(a);
            a = left;
            c = lx_vector(ctx, MESH_DOMAIN_Q, data.x, n2);
            cells = n2;
        }
    } else {
        a = network(ctx, &data);
        if (op == RESISTANCE) {
            memset(data.x, 0, n * sizeof *data.x);
            data.x[n - 1] = 1;
            attrs[0] = LX_U64("source", n);
            attrs[1] = LX_U64("sink", 0);
            attr_count = 2;
        } else {
            double rhs[LIMIT + 1] = {0};
            for (size_t i = 0; i < n; ++i) {
                rhs[i + 1] = data.x[i];
                rhs[0] -= data.x[i];
            }
            b = lx_vector(ctx, MESH_DOMAIN_Q, rhs, n + 1);
            if (op == POTENTIAL) {
                attrs[0] = LX_U64("vertex", n);
                attr_count = 1;
            }
        }
    }

    if ((family == BAND || family == BLOCK || family == BAREISS) && (op == APPLY || op == SOLVE)) {
        b = lx_vector(ctx, MESH_DOMAIN_Q, data.x, n);
        cells = n;
    }
    double expected[CELLS];
    direct_reference(&data, task, expected);
    lx_variant(scale);
    result = lx_call(ctx, route->route.pin, route->route.operation, attrs, attr_count, a, b, c);
    size_t checked = cells;
    if (op == PREPARE) {
        lx_require(expected[0] == 1, "independent dense eigensystem verification");
        /* Observe the prepared operator through a solve of A X + X [1] = C. */
        const MeshAttr scalar_size = LX_U64("size", 1);
        MeshValue *spec = lx_vector(ctx, MESH_DOMAIN_Q, (double[]){1, 1, 1, 1}, 4);
        MeshValue *identity = lx_call(ctx, NULL, "sylvester.prepare", &scalar_size, 1, spec, NULL, NULL);
        double shifted[CELLS], want[LIMIT];
        memcpy(shifted, data.a, n2 * sizeof *shifted);
        for (size_t i = 0; i < n; ++i)
            shifted[i * n + i] += 1;
        lx_solve(shifted, data.x, n, want);
        MeshValue *rhs = lx_vector(ctx, MESH_DOMAIN_Q, data.x, n);
        MeshValue *observed = lx_call(ctx, NULL, "sylvester.solve", NULL, 0, result, identity, rhs);
        lx_check_vector(ctx, observed, want, n);
        mesh_value_release(observed);
        mesh_value_release(rhs);
        mesh_value_release(identity);
        mesh_value_release(spec);
        checked += n;
    } else if (op == COMPOSE || op == TRANSPOSE) {
        lx_check_matrix(ctx, result, "linear.apply", expected, n, n);
    } else if (op == APPLY || op == SOLVE || op == CONDENSE) {
        lx_check_vector(ctx, result, expected, cells);
    } else {
        lx_equal(lx_read(ctx, result), expected[0]);
    }

    lx_report(&route->route, scale, family == NETWORK ? "vertices" : "matrix_order",
              family == NETWORK ? n + 1 : n, "decoded dense operands to mathematical result",
              (direct_scratch(route, n) + cells) * sizeof *expected, checked,
              direct_reference, &data, task, expected, cells);
    mesh_value_release(result);
    mesh_value_release(c);
    mesh_value_release(b);
    mesh_value_release(a);
    lx_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t task = 0; task < LX_COUNT(routes); ++task)
        for (size_t scale = 0; scale < LX_COUNT(lx_scales); ++scale)
            run(task, scale);
    return 0;
}
