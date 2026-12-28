/* Independent dense checks for model reduction, hierarchies and optimization. */
#include <mesh/formats/tensor.h>
#include "linx.h"

enum { LIMIT = 8, CELLS = LIMIT * LIMIT, AXES = 5, TENSOR_SIZE = 1 << AXES };
enum { COMPRESS, TRAIN, ERROR, DENSE, FACTOR, HSTACK, VSTACK, ADD, MULTIPLY, MATVEC,
       PROJECT_RESIDUAL, PROJECT_APPLY, BUILD, STATE, LIFT, DEFECT, QUADRATIC, LP_POINT, LP_VALUE, PROXIMAL };

static const LxRoute routes[] = {
    {"S81.rounding.compress.v1", "rounding.compress", "dense_orthogonal_slice_truncation"},
    {"S81.rounding.train.v1", "rounding.train", "dense_approximation_copy"},
    {"S81.rounding.error.v1", "rounding.error", "dense_squared_loss_copy"},
    {"S82.hmatrix.dense.v1", "hmatrix.dense", "dense_matrix_copy"},
    {"S82.hmatrix.factor.v1", "hmatrix.factor", "dense_factor_product"},
    {"S82.hmatrix.hstack.v1", "hmatrix.hstack", "dense_horizontal_concatenation"},
    {"S82.hmatrix.vstack.v1", "hmatrix.vstack", "dense_vertical_concatenation"},
    {"S82.hmatrix.add.v1", "hmatrix.add", "dense_matrix_sum"},
    {"S82.hmatrix.multiply.v1", "hmatrix.multiply", "dense_matrix_product"},
    {"S82.hmatrix.matvec.v1", "hmatrix.matvec", "dense_matrix_vector_product"},
    {"S83.projection.residual.v1", "projection.residual", "dense_projector_residual"},
    {"S83.projection.apply.v1", "projection.apply", "dense_projector_product"},
    {"S85.reduced.build.v1", "reduced.build", "dense_galerkin_model"},
    {"S85.reduced.state.v1", "reduced.state", "dense_reduced_iteration"},
    {"S85.reduced.lift.v1", "reduced.lift", "dense_lifted_iteration"},
    {"S85.reduced.error.v1", "reduced.error", "dense_full_step_defect_bound"},
    {"S88.quadratic.optimality.v1", "quadratic.optimality", "dense_active_constraint_kkt_solve"},
    {"S89.lp.maximize.v1", "lp.maximize", "bounded_knapsack_greedy_point"},
    {"S89.lp.value.v1", "lp.value", "bounded_knapsack_greedy_value"},
    {"S90.proximal.solve.v1", "proximal.solve", "separable_subgradient_bisection"},
};

typedef struct {
    size_t n, rank, steps;
    double a[2 * CELLS], b[CELLS], u[CELLS], v[CELLS], w[CELLS], x[CELLS], y[CELLS];
    double model[2 * CELLS + 1];
} ModelData;

static double inf_norm(const double *x, size_t n)
{
    double result = 0;
    for (size_t i = 0; i < n; ++i)
        result = fmax(result, fabs(x[i]));
    return result;
}

static void dense_build(const ModelData *d, double *out)
{
    const size_t n = d->n, r = d->rank;
    double av[CELLS];
    lx_product(d->a, d->v, av, n, n, r);
    for (size_t i = 0; i < r; ++i)
        for (size_t j = 0; j < r; ++j) {
            double total = 0;
            for (size_t k = 0; k < n; ++k)
                total += d->w[k * r + i] * av[k * r + j];
            out[i * r + j] = total;
        }
    double *defect = out + r * r;
    lx_product(d->v, out, defect, n, r, r);
    for (size_t i = 0; i < n * r; ++i)
        defect[i] = av[i] - defect[i];
    double norm = 0;
    for (size_t i = 0; i < n; ++i) {
        double sum = 0;
        for (size_t j = 0; j < n; ++j)
            sum += fabs(d->a[i * n + j]);
        norm = fmax(norm, sum);
    }
    out[r * r + n * r] = norm;
}

static void reduced_query(const ModelData *d, size_t op, double *out)
{
    const size_t n = d->n, r = d->rank;
    double z[LIMIT], next[LIMIT];
    memcpy(z, d->y, r * sizeof *z);
    if (op == DEFECT) {
        double lifted[LIMIT], discrepancy[LIMIT], full_step[LIMIT], lifted_next[LIMIT];
        lx_matvec(d->v, z, lifted, n, r);
        for (size_t i = 0; i < n; ++i)
            discrepancy[i] = d->x[i] - lifted[i];
        double error = inf_norm(discrepancy, n);
        for (size_t step = 0; step < d->steps; ++step) {
            lx_matvec(d->model, z, next, r, r);
            lx_matvec(d->a, lifted, full_step, n, n);
            lx_matvec(d->v, next, lifted_next, n, r);
            for (size_t i = 0; i < n; ++i)
                discrepancy[i] = full_step[i] - lifted_next[i];
            error = d->model[r * r + n * r] * error + inf_norm(discrepancy, n);
            memcpy(lifted, lifted_next, n * sizeof *lifted);
            memcpy(z, next, r * sizeof *z);
        }
        out[0] = error;
        return;
    }
    for (size_t step = 0; step < d->steps; ++step) {
        lx_matvec(d->model, z, next, r, r);
        memcpy(z, next, r * sizeof *z);
    }
    if (op == STATE)
        memcpy(out, z, r * sizeof *z);
    else
        lx_matvec(d->v, z, out, n, r);
}

static void rounding_reference(const ModelData *d, size_t op, double *out)
{
    const size_t n = d->n;
    if (op == TRAIN) {
        memcpy(out, d->model, n * sizeof *out);
    } else if (op == ERROR) {
        out[0] = d->model[n];
    } else {
        /* Fixture unfoldings have two orthogonal one-entry rows. Retaining the
         * largest row is rank one for every bond, with loss measured by subtraction. */
        const size_t half = n / 2;
        const size_t dominant = lx_dot(d->a, d->a, half) < lx_dot(d->a + half, d->a + half, half);
        double error = 0;
        for (size_t i = 0; i < n; ++i) {
            out[i] = i / half == dominant ? d->a[i] : 0;
            const double residual = d->a[i] - out[i];
            error += residual * residual;
        }
        out[n] = error;
    }
}

static void model_reference(const void *input, size_t op, double *out)
{
    const ModelData *d = input;
    const size_t n = d->n, r = d->rank;
    switch (op) {
    case COMPRESS: case TRAIN: case ERROR:
        rounding_reference(d, op, out);
        break;
    case DENSE:
        memcpy(out, d->a, n * n * sizeof *out);
        break;
    case FACTOR:
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                out[i * n + j] = lx_dot(d->u + i * r, d->v + j * r, r);
        break;
    case HSTACK:
        for (size_t i = 0; i < n; ++i) {
            memcpy(out + 2 * i * n, d->a + i * n, n * sizeof *out);
            memcpy(out + (2 * i + 1) * n, d->b + i * n, n * sizeof *out);
        }
        break;
    case VSTACK:
        memcpy(out, d->a, n * n * sizeof *out);
        memcpy(out + n * n, d->b, n * n * sizeof *out);
        break;
    case ADD:
        for (size_t i = 0; i < n * n; ++i)
            out[i] = d->a[i] + d->b[i];
        break;
    case MULTIPLY:
        lx_product(d->a, d->b, out, n, n, n);
        break;
    case MATVEC:
        lx_matvec(d->a, d->x, out, n, 2 * n);
        break;
    case PROJECT_APPLY: case PROJECT_RESIDUAL: {
        double projector[CELLS], projected[2 * LIMIT];
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                projector[i * n + j] = lx_dot(d->u + i * r, d->u + j * r, r);
        lx_product(projector, d->a, projected, n, n, 2);
        if (op == PROJECT_APPLY) {
            memcpy(out, projected, 2 * n * sizeof *out);
        } else {
            out[0] = 0;
            for (size_t i = 0; i < 2 * n; ++i) {
                const double residual = d->a[i] - projected[i];
                out[0] += residual * residual;
            }
        }
        break;
    }
    case BUILD:
        dense_build(d, out);
        break;
    case STATE: case LIFT: case DEFECT:
        reduced_query(d, op, out);
        break;
    case QUADRATIC: {
        /* For this fixture one inequality is active. Solve its equality KKT
         * system independently rather than reading the supplied witness. */
        const size_t order = n + 1, stride = order + 1;
        double system[(LIMIT + 1) * (LIMIT + 2)], point[LIMIT + 1], hpoint[LIMIT];
        for (size_t i = 0; i < n; ++i) {
            memcpy(system + i * stride, d->a + i * n, n * sizeof *system);
            system[i * stride + n] = d->y[i];
            system[i * stride + order] = -d->x[i];
        }
        memcpy(system + n * stride, d->y, n * sizeof *system);
        system[n * stride + n] = 0;
        system[n * stride + order] = d->y[n];
        lx_eliminate(system, order, stride);
        lx_backsolve(system, order, stride, order, point);
        lx_require(point[n] > 0, "quadratic fixture has wrong active set");
        lx_matvec(d->a, point, hpoint, n, n);
        out[0] = lx_dot(point, hpoint, n) / 2 + lx_dot(d->x, point, n);
        break;
    }
    case LP_POINT: case LP_VALUE: {
        double remaining = d->y[n], point[LIMIT];
        bool used[LIMIT];
        memset(used, 0, n * sizeof *used);
        for (size_t i = 0; i < n; ++i) {
            size_t highest = n;
            for (size_t j = 0; j < n; ++j)
                if (!used[j] && (highest == n || d->x[j] > d->x[highest]))
                    highest = j;
            used[highest] = true;
            point[highest] = fmin(d->y[highest], remaining);
            remaining -= point[highest];
        }
        if (op == LP_POINT)
            memcpy(out, point, n * sizeof *out);
        else
            out[0] = lx_dot(d->x, point, n);
        break;
    }
    case PROXIMAL:
        for (size_t i = 0; i < n; ++i) {
            const double v = d->x[2 * i], penalty = d->x[2 * i + 1];
            const double curvature = d->y[2 * i], slope = d->y[2 * i + 1];
            double lo = fmin(v, 0), hi = fmax(v, 0);
            for (size_t step = 0; step < 56; ++step) {
                const double z = (lo + hi) / 2;
                const double derivative = (curvature + penalty) * z - penalty * v + (z < 0 ? -slope : slope);
                if (derivative < 0)
                    lo = z;
                else
                    hi = z;
            }
            out[2 * i] = (lo + hi) / 2;
            out[2 * i + 1] = penalty * (v - out[2 * i]);
        }
        break;
    }
}

static MeshValue *rounding_input(MeshContext *ctx, ModelData *d, size_t axes)
{
    const uint64_t ids[AXES] = {0, 1, 2, 3, 4}, dim[AXES] = {2, 2, 2, 2, 2};
    uint64_t ranks[AXES + 1] = {1, 2, 2, 2, 2, 1};
    ranks[axes] = 1;
    double core[8 * AXES] = {0};
    size_t count = 0;
    for (size_t k = 0; k < axes; ++k) {
        const size_t length = 2 * ranks[k] * ranks[k + 1];
        core[count] = k ? 1 : 5;
        core[count + length - 1] = 1;
        count += length;
    }
    d->a[0] = 5;
    d->a[d->n - 1] = 1;
    MeshNumberInput numbers[8 * AXES];
    uint32_t limbs[16 * AXES];
    lx_numbers(core, count, numbers, limbs);
    const MeshTtInput input = {MESH_DOMAIN_Q, ids, dim, ranks, axes, numbers, count};
    return lx_import(ctx, "function.tt@1", &input, sizeof input);
}

static void check_train(MeshContext *ctx, const MeshValue *train, size_t axes, const double *expected)
{
    MeshValueInfo info;
    lx_ok(ctx, mesh_value_describe(train, &info), "train description");
    lx_require(info.rank_upper == 1 && info.logical_axis_count_known && info.logical_axis_count == axes,
               "wrong rounded train shape");
    for (size_t i = 0; i < ((size_t)1 << axes); ++i) {
        uint64_t indices[AXES];
        for (size_t j = 0; j < axes; ++j)
            indices[j] = (i >> (axes - 1 - j)) & 1;
        const MeshAttr attr = LX_LIST("indices", indices, axes);
        MeshValue *sample = lx_call(ctx, NULL, "function.evaluate", &attr, 1, train, NULL, NULL);
        lx_equal(lx_read(ctx, sample), expected[i]);
        mesh_value_release(sample);
    }
}

static MeshValue *hierarchy(MeshContext *ctx, const char *operation, const MeshAttr *attribute,
                            const double *a, size_t a_count, const double *b, size_t b_count)
{
    MeshValue *left = lx_vector(ctx, MESH_DOMAIN_Q, a, a_count);
    MeshValue *right = b ? lx_vector(ctx, MESH_DOMAIN_Q, b, b_count) : NULL;
    MeshValue *value = lx_call(ctx, NULL, operation, attribute, 1, left, right, NULL);
    mesh_value_release(right);
    mesh_value_release(left);
    return value;
}

static void check_built_model(MeshContext *ctx, const MeshValue *result, ModelData *d, const double *expected)
{
    const size_t n = d->n, r = d->rank;
    for (size_t j = 0; j < r; ++j) {
        double z[LIMIT] = {0}, wanted[LIMIT];
        z[j] = 1;
        for (size_t i = 0; i < r; ++i)
            wanted[i] = expected[i * r + j];
        const MeshAttr steps = LX_U64("steps", 1);
        MeshValue *x = lx_vector(ctx, MESH_DOMAIN_Q, d->x, n);
        MeshValue *seed = lx_vector(ctx, MESH_DOMAIN_Q, z, r);
        MeshValue *state = lx_call(ctx, NULL, "reduced.state", &steps, 1, result, x, seed);
        lx_check_vector(ctx, state, wanted, r);
        mesh_value_release(state);
        mesh_value_release(seed);
        mesh_value_release(x);
    }
    memcpy(d->model, expected, (r * r + n * r + 1) * sizeof *expected);
    MeshValue *x = lx_vector(ctx, MESH_DOMAIN_Q, d->x, n);
    MeshValue *z = lx_vector(ctx, MESH_DOMAIN_Q, d->y, r);
    const MeshAttr steps = LX_U64("steps", d->steps);
    double bound[1], lifted[LIMIT];
    reduced_query(d, DEFECT, bound);
    reduced_query(d, LIFT, lifted);
    MeshValue *value = lx_call(ctx, NULL, "reduced.error", &steps, 1, result, x, z);
    lx_equal(lx_read(ctx, value), bound[0]);
    mesh_value_release(value);
    value = lx_call(ctx, NULL, "reduced.lift", &steps, 1, result, x, z);
    lx_check_vector(ctx, value, lifted, n);
    mesh_value_release(value);
    mesh_value_release(z);
    mesh_value_release(x);
}

static void run(size_t op, size_t scale)
{
    if (!grid_selected_case(routes[op].pin, lx_scales[scale])) return;
    grid_variant(lx_scales[scale]);
    const size_t axes = scale + 2;
    const size_t n = op <= ERROR ? (size_t)1 << axes : op == LP_POINT || op == LP_VALUE ? scale + 2 : 4 + 2 * scale;
    const size_t r = scale + 1;
    ModelData data = {.n = n, .rank = r, .steps = 2 + scale};
    MeshContext *ctx = lx_context();
    MeshValue *a = NULL, *b = NULL, *c = NULL;
    MeshAttr attr;
    size_t attr_count = 0, cells = 1, scratch = 0, extra_bytes = 0, rows = n, cols = n;
    const char *axis = "matrix_rows", *scope = "decoded dense operands to mathematical result";
    if (op <= ERROR) {
        axis = "binary_axes";
        MeshValue *tt = rounding_input(ctx, &data, axes);
        MeshValue *limit = lx_scalar(ctx, 2);
        attr = LX_U64("rank", 1);
        if (op == COMPRESS) {
            a = tt;
            b = limit;
            attr_count = 1;
            cells = n + 1;
            scope = "decoded dense tensor to dominant rank-one slice and squared loss";
        } else {
            a = lx_call(ctx, NULL, "rounding.compress", &attr, 1, tt, limit, NULL);
            mesh_value_release(limit);
            mesh_value_release(tt);
            rounding_reference(&data, COMPRESS, data.model);
            cells = op == TRAIN ? n : 1;
            scope = "independently prepared approximation or loss to copied answer";
        }
    } else if (op <= MATVEC) {
        for (size_t i = 0; i < n * n; ++i)
            data.a[i] = (double)((i * 3 + 2) % 13) - 6;
        for (size_t i = 0; i < n * r; ++i) {
            data.u[i] = (double)((i + 1) % 5) - 2;
            data.v[i] = (double)((3 * i + 1) % 7) - 3;
        }
        for (size_t i = 0; i < n; ++i)
            data.x[i] = (double)((2 * i + 1) % 7) - 3;
        const MeshAttr columns = LX_U64("cols", n), rank = LX_U64("rank", r);
        cells = n * n;
        if (op == DENSE) {
            a = lx_vector(ctx, MESH_DOMAIN_Q, data.a, cells);
            attr = columns;
            attr_count = 1;
        } else if (op == FACTOR) {
            a = lx_vector(ctx, MESH_DOMAIN_Q, data.u, n * r);
            b = lx_vector(ctx, MESH_DOMAIN_Q, data.v, n * r);
            attr = rank;
            attr_count = 1;
        } else {
            a = hierarchy(ctx, "hmatrix.dense", &columns, data.a, cells, NULL, 0);
            model_reference(&data, FACTOR, data.b);
            MeshValue *factored = hierarchy(ctx, "hmatrix.factor", &rank, data.u, n * r, data.v, n * r);
            if (op == MATVEC) {
                /* Use an assembled hierarchy for the traversal observation. */
                MeshValue *stacked = lx_call(ctx, NULL, "hmatrix.hstack", NULL, 0, a, factored, NULL);
                mesh_value_release(a);
                mesh_value_release(factored);
                a = stacked;
                model_reference(&data, HSTACK, data.model);
                memcpy(data.a, data.model, 2 * cells * sizeof *data.a);
                for (size_t i = n; i < 2 * n; ++i)
                    data.x[i] = (double)(i % 3) - 1;
                b = lx_vector(ctx, MESH_DOMAIN_Q, data.x, 2 * n);
                cells = n;
            } else {
                b = factored;
                if (op == HSTACK)
                    cols *= 2;
                if (op == VSTACK)
                    rows *= 2;
                cells = rows * cols;
            }
        }
    } else if (op <= PROJECT_APPLY) {
        for (size_t i = 0; i < 4; ++i)
            for (size_t j = 0; j < r; ++j)
                data.u[i * r + j] = ((i & j) == 1 || (i & j) == 2) ? -0.5 : 0.5;
        for (size_t i = 0; i < 2 * n; ++i)
            data.a[i] = (double)((i * 5 + 3) % 11) - 5;
        a = lx_vector(ctx, MESH_DOMAIN_Q, data.u, n * r);
        b = lx_vector(ctx, MESH_DOMAIN_Q, data.a, 2 * n);
        attr = LX_U64("rows", n);
        attr_count = 1;
        scratch = n * n + 2 * n;
        cells = op == PROJECT_APPLY ? 2 * n : 1;
    } else if (op <= DEFECT) {
        for (size_t i = 0; i < n; ++i) {
            data.a[i * n + i] = 1;
            if (i)
                data.a[i * n + i - 1] = -1;
            if (i < r)
                data.v[i * r + i] = data.w[i * r + i] = 1;
            data.x[i] = (double)(i % 5) - 1;
        }
        data.w[r * r + r - 1] = 0.5;
        for (size_t i = 0; i < r; ++i)
            data.y[i] = (double)(i + 1);
        a = lx_csr(ctx, data.a, n, n);
        b = lx_csr(ctx, data.v, n, r);
        c = lx_csr(ctx, data.w, n, r);
        if (op == BUILD) {
            cells = r * r + n * r + 1;
            scratch = n * r;
        } else {
            MeshValue *model = lx_call(ctx, NULL, "reduced.build", NULL, 0, a, b, c);
            mesh_value_release(c);
            mesh_value_release(b);
            mesh_value_release(a);
            a = model;
            b = lx_vector(ctx, MESH_DOMAIN_Q, data.x, n);
            c = lx_vector(ctx, MESH_DOMAIN_Q, data.y, r);
            dense_build(&data, data.model);
            attr = LX_U64("steps", data.steps);
            attr_count = 1;
            cells = op == STATE ? r : op == LIFT ? n : 1;
            scratch = 2 * r + (op == DEFECT ? 4 * n : 0);
            scope = "independently prepared dense model and initial coordinates to observation";
        }
    } else if (op == QUADRATIC) {
        axis = "variables";
        double problem[CELLS + 2 * LIMIT + 1], witness[LIMIT + 1];
        for (size_t i = 0; i < n; ++i) {
            data.a[i * n + i] = 3 + (double)(i % 3);
            if (i + 1 < n)
                data.a[i * n + i + 1] = data.a[(i + 1) * n + i] = 1;
            witness[i] = (double)(i % 3) - 1;
            data.y[i] = i % 2 ? 2 : 1;
        }
        data.y[n] = lx_dot(data.y, witness, n);
        witness[n] = 2;
        lx_matvec(data.a, witness, data.x, n, n);
        for (size_t i = 0; i < n; ++i)
            data.x[i] = -data.x[i] - 2 * data.y[i];
        memcpy(problem, data.a, n * n * sizeof *problem);
        memcpy(problem + n * n, data.x, n * sizeof *problem);
        memcpy(problem + n * n + n, data.y, (n + 1) * sizeof *problem);
        a = lx_vector(ctx, MESH_DOMAIN_Q, problem, n * n + 2 * n + 1);
        b = lx_vector(ctx, MESH_DOMAIN_Q, witness, n + 1);
        attr = LX_U64("variables", n);
        attr_count = 1;
        scratch = (n + 1) * (n + 2) + 2 * n + 1;
        scope = "known active inequality to independently solved KKT objective";
    } else if (op == LP_POINT || op == LP_VALUE) {
        axis = "variables";
        double flat[3 * LIMIT + 1] = {0};
        for (size_t i = 0; i < n; ++i) {
            flat[n + i] = data.y[i] = (double)(1 + i % 3);
            flat[2 * n + i] = 1;
            data.x[i] = (double)((n + i - 1) % n + 1);
        }
        flat[3 * n] = data.y[n] = (double)n - 0.5;
        a = lx_vector(ctx, MESH_DOMAIN_Q, flat, 3 * n + 1);
        b = lx_vector(ctx, MESH_DOMAIN_Q, data.x, n);
        cells = op == LP_POINT ? n : 1;
        scratch = n;
        extra_bytes = n * sizeof(bool);
        scope = "box capacities and one shared constraint to exact greedy optimum";
    } else {
        axis = "coordinates";
        double pieces[16 * LIMIT];
        for (size_t i = 0; i < n; ++i) {
            data.x[2 * i] = (double)((i * 3 + 1) % 11) - 5;
            data.x[2 * i + 1] = i % 2 ? 2 : 1;
            data.y[2 * i] = (double)(i % 2);
            data.y[2 * i + 1] = (double)(1 + i % 3);
            const double a = data.y[2 * i], b = data.y[2 * i + 1];
            const double pair[] = {1, 1, 0, 0, 0, a, -b, 0, 0, 0, 0, 1, 0, a, b, 0};
            memcpy(pieces + 16 * i, pair, sizeof pair);
        }
        a = lx_vector(ctx, MESH_DOMAIN_Q, data.x, 2 * n);
        b = lx_vector(ctx, MESH_DOMAIN_Q, pieces, 16 * n);
        cells = 2 * n;
        scope = "decoded convex penalties and centers to minimizer and subgradient";
    }

    double expected[2 * CELLS];
    model_reference(&data, op, expected);
    lx_variant(scale);
    MeshValue *result = lx_call(ctx, routes[op].pin, routes[op].operation, &attr, attr_count, a, b, c);
    size_t checked = cells;
    if (op == COMPRESS) {
        MeshValue *train = lx_call(ctx, NULL, "rounding.train", NULL, 0, result, NULL, NULL);
        MeshValue *loss = lx_call(ctx, NULL, "rounding.error", NULL, 0, result, NULL, NULL);
        check_train(ctx, train, axes, expected);
        lx_equal(lx_read(ctx, loss), expected[n]);
        mesh_value_release(loss);
        mesh_value_release(train);
    } else if (op == TRAIN) {
        check_train(ctx, result, axes, expected);
    } else if (op >= DENSE && op <= MULTIPLY) {
        lx_check_matrix(ctx, result, "hmatrix.matvec", expected, rows, cols);
    } else if (op == BUILD) {
        check_built_model(ctx, result, &data, expected);
        checked = r * r + n + 1;
    } else if (op == ERROR || op == PROJECT_RESIDUAL || op == DEFECT || op == QUADRATIC || op == LP_VALUE) {
        lx_equal(lx_read(ctx, result), expected[0]);
    } else {
        lx_check_vector(ctx, result, expected, cells);
    }
    lx_report(&routes[op], scale, axis, op <= ERROR ? axes : n, scope, (scratch + cells) * sizeof *expected + extra_bytes,
              checked, model_reference, &data, op, expected, cells);
    mesh_value_release(result);
    mesh_value_release(c);
    mesh_value_release(b);
    mesh_value_release(a);
    lx_ok(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t op = 0; op < LX_COUNT(routes); ++op)
        for (size_t scale = 0; scale < LX_COUNT(lx_scales); ++scale)
            run(op, scale);
    return 0;
}
