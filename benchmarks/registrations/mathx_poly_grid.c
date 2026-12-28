/* Inspect structured polynomial results through exact public evaluations. */
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/structured_numeric.h>
#include "mathx_polynomial.h"

typedef enum {
    UNI_EVAL, UNI_EVAL_INTERVAL, UNI_ADD, UNI_MULTIPLY, UNI_PARTIAL, UNI_INTEGRAL, UNI_INTEGRAL_INTERVAL,
    CP_EVAL, CP_ADD, CP_MULTIPLY, CP_PARTIAL, CP_INTEGRAL,
    NEWTON_FIT, NEWTON_EVAL, NEWTON_INTERVAL, NEWTON_MONOMIAL,
    PIECE_EVAL, PIECE_EVAL_INTERVAL, PIECE_INTEGRAL, PIECE_INTEGRAL_INTERVAL, PIECE_PARTIAL,
} Operation;

static const MathxRoute routes[] = {
    [UNI_EVAL] = {"S25.poly.evaluate.v1", "polynomial.evaluate", "rational_direct_power_sum"},
    [UNI_EVAL_INTERVAL] = {"S25.poly.evaluate.interval.v1", "polynomial.evaluate", "rational_point_power_sum"},
    [UNI_ADD] = {"S25.poly.add.v1", "math.add", "rational_dense_coefficient_addition"},
    [UNI_MULTIPLY] = {"S25.poly.multiply.v1", "math.multiply", "rational_schoolbook_coefficient_product"},
    [UNI_PARTIAL] = {"S25.poly.derivative.v1", "calculus.partial", "rational_coefficient_differentiation"},
    [UNI_INTEGRAL] = {"S25.poly.integral.v1", "calculus.definite_integral", "rational_direct_antiderivative_sum"},
    [UNI_INTEGRAL_INTERVAL] = {"S25.poly.integral.interval.v1", "calculus.definite_integral", "rational_point_antiderivative_sum"},
    [CP_EVAL] = {"S26.cp.evaluate.v1", "function.evaluate", "i64_dense_bivariate_evaluation"},
    [CP_ADD] = {"S26.cp.add.v1", "function.add", "i64_dense_bivariate_addition"},
    [CP_MULTIPLY] = {"S26.cp.multiply.v1", "function.multiply", "i64_dense_bivariate_convolution"},
    [CP_PARTIAL] = {"S26.cp.derivative.v1", "calculus.partial", "i64_dense_bivariate_partial"},
    [CP_INTEGRAL] = {"S26.cp.integral.v1", "calculus.box_integral", "rational_dense_bivariate_antiderivative"},
    [NEWTON_FIT] = {"S40.interpolate.v1", "polynomial.interpolate", "rational_lagrange_coefficients"},
    [NEWTON_EVAL] = {"S40.evaluate.v1", "polynomial.evaluate", "rational_forward_newton_basis_sum"},
    [NEWTON_INTERVAL] = {"S40.evaluate.interval.v1", "polynomial.evaluate", "rational_point_newton_basis_sum"},
    [NEWTON_MONOMIAL] = {"S40.monomial.v1", "polynomial.to_monomial", "rational_newton_samples_lagrange_fit"},
    [PIECE_EVAL] = {"S42.piecewise.evaluate.q.v1", "function.evaluate", "rational_linear_cell_scan_power_sum"},
    [PIECE_EVAL_INTERVAL] = {"S42.piecewise.evaluate.interval.v1", "function.evaluate", "rational_point_cell_scan_power_sum"},
    [PIECE_INTEGRAL] = {"S42.piecewise.integral.q.v1", "calculus.definite_integral", "rational_clipped_cell_antiderivative_sum"},
    [PIECE_INTEGRAL_INTERVAL] = {"S42.piecewise.integral.interval.v1", "calculus.definite_integral", "rational_point_cell_antiderivative_sum"},
    [PIECE_PARTIAL] = {"S42.piecewise.partial.v1", "calculus.partial", "rational_cellwise_coefficient_differentiation"},
};

enum { MAX_UNI = 8, CP_WIDTH = 4, CP_PRODUCT = 2 * CP_WIDTH - 1, MAX_RANK = 6,
       MAX_NODES = 8, MAX_CELLS = 12, CELL_WIDTH = 3 };

static MeshNumberInput number(MeshDomain domain, MathxRat value, MathxLimbs *limbs)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        const double x = (double)mathx_real(value);
        return (MeshNumberInput){.interval = {x, x}};
    }
    return mathx_number(value, limbs);
}

static MeshValue *point(MeshContext *ctx, bool enclosed, MathxRat x)
{
    const double d = (double)mathx_real(x);
    return enclosed ? mathx_interval(ctx, d, d) : mathx_scalar(ctx, x);
}

static MeshUnivariateInput univariate_input(MeshDomain domain, const MathxRat *coefficients,
                                           size_t count, MeshPolynomialTermInput *terms, MathxLimbs *limbs)
{
    size_t length = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!coefficients[i].numerator)
            continue;
        terms[length] = (MeshPolynomialTermInput){i, number(domain, coefficients[i], &limbs[length])};
        ++length;
    }
    return (MeshUnivariateInput){domain, length, terms};
}

static MeshValue *univariate(MeshContext *ctx, MeshDomain domain, const MathxRat *coefficients, size_t n)
{
    MeshPolynomialTermInput terms[MAX_UNI];
    MathxLimbs limbs[MAX_UNI];
    const MeshUnivariateInput input = univariate_input(domain, coefficients, n, terms, limbs);
    return mathx_import(ctx, "polynomial.univariate@1", &input, sizeof input);
}

static MathxRat integral(const MathxRat *coefficients, size_t n, MathxRat lower, MathxRat upper)
{
    MathxRat value = mathx_int(0), lo_power = lower, hi_power = upper;
    for (size_t i = 0; i < n; ++i) {
        const MathxRat span = mathx_add(hi_power, mathx_neg(lo_power));
        value = mathx_add(value, mathx_mul(span, mathx_div(coefficients[i], mathx_int((int64_t)i + 1))));
        if (i + 1 < n) {
            lo_power = mathx_mul(lo_power, lower);
            hi_power = mathx_mul(hi_power, upper);
        }
    }
    return value;
}

static void expect_scalar(MeshContext *ctx, MeshValue *value, MathxRat expected, bool enclosed)
{
    if (enclosed) {
        const long double real = mathx_real(expected);
        mathx_expect_interval(ctx, value, real, real, (1 + fabsl(real)) * 1e-9L);
    } else {
        mathx_expect_rat(ctx, value, expected);
    }
}

static void check_univariate(MeshContext *ctx, MeshValue *result, const MathxRat *coefficients, size_t count,
                             const char *format)
{
    MeshValueInfo info;
    mathx_check(ctx, mesh_value_describe(result, &info), "describe polynomial result");
    mathx_require(info.domain == MESH_DOMAIN_Q && !strcmp(info.format_id, format),
                  "polynomial kind or domain differs");
    /* The full interpolation stencil identifies all coefficients through degree count-1. */
    for (size_t i = 0; i < count; ++i) {
        const MathxRat x = mathx_int((int64_t)i - (int64_t)(count / 2));
        MeshValue *argument = mathx_scalar(ctx, x);
        const MeshValue *args[] = {result, argument};
        MeshValue *at = mathx_call(ctx, NULL, "polynomial.evaluate", NULL, 0, args, 2, false);
        mathx_expect_rat(ctx, at, mathx_direct_polynomial(coefficients, count, x));
        mesh_value_release(at);
        mesh_value_release(argument);
    }
}

typedef struct {
    Operation operation;
    size_t size;
    MathxRat a[MAX_UNI], b[MAX_UNI], lower, upper;
} UniProblem;

static void uni_reference(const void *problem, void *answer)
{
    const UniProblem *input = problem;
    MathxRat *out = answer;
    const size_t n = input->size;
    switch (input->operation) {
    case UNI_EVAL:
    case UNI_EVAL_INTERVAL:
        out[0] = mathx_direct_polynomial(input->a, n, input->lower);
        break;
    case UNI_ADD:
        for (size_t i = 0; i < n; ++i)
            out[i] = mathx_add(input->a[i], input->b[i]);
        break;
    case UNI_MULTIPLY:
        for (size_t i = 0; i < 2 * n - 1; ++i)
            out[i] = mathx_int(0);
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                out[i + j] = mathx_add(out[i + j], mathx_mul(input->a[i], input->b[j]));
        break;
    case UNI_PARTIAL:
        for (size_t i = 1; i < n; ++i)
            out[i - 1] = mathx_mul(mathx_int((int64_t)i), input->a[i]);
        break;
    case UNI_INTEGRAL:
    case UNI_INTEGRAL_INTERVAL:
        out[0] = integral(input->a, n, input->lower, input->upper);
        break;
    default:
        mathx_require(false, "invalid univariate reference operation");
    }
}

static void run_univariate(Operation op, size_t scale)
{
    if (!grid_selected_case(routes[op].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t n = (size_t[]){3, 5, MAX_UNI}[scale];
    const bool enclosed = op == UNI_EVAL_INTERVAL || op == UNI_INTEGRAL_INTERVAL;
    const bool both_polynomials = op == UNI_ADD || op == UNI_MULTIPLY;
    const bool integrates = op == UNI_INTEGRAL || op == UNI_INTEGRAL_INTERVAL;
    const bool polynomial_result = both_polynomials || op == UNI_PARTIAL;
    const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    UniProblem input = {.operation = op, .size = n, .lower = {-1, 2}, .upper = {1, 1}};
    for (size_t i = 0; i < n; ++i) {
        input.a[i] = mathx_int((i % 2 ? -1 : 1) * (int64_t)(1 + (3 * i) % 7));
        input.b[i] = mathx_int((int64_t)(1 + (5 * i) % 9));
    }
    MeshContext *ctx = mathx_context();
    MeshValue *left = univariate(ctx, domain, input.a, n), *right = NULL, *upper = NULL;
    if (both_polynomials)
        right = univariate(ctx, domain, input.b, n);
    else if (op != UNI_PARTIAL)
        right = point(ctx, enclosed, input.lower);
    if (integrates)
        upper = point(ctx, enclosed, input.upper);
    const MeshValue *args[] = {left, right, upper};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *out = mathx_call(ctx, route->pin, route->operation, NULL, 0, args,
                                upper ? 3 : right ? 2 : 1, enclosed);
    MathxRat expected[2 * MAX_UNI], answer[2 * MAX_UNI];
    uni_reference(&input, expected);
    const size_t count = op == UNI_ADD ? n : op == UNI_MULTIPLY ? 2 * n - 1 : op == UNI_PARTIAL ? n - 1 : 1;
    if (polynomial_result)
        check_univariate(ctx, out, expected, count, "polynomial.univariate@1");
    else
        expect_scalar(ctx, out, expected[0], enclosed);
    mathx_report(route, scale, "univariate_coefficients", n, uni_reference, &input, expected, answer,
                 count * sizeof *answer, integrates ? 4 * sizeof(MathxRat) : polynomial_result ? 0 : 2 * sizeof(MathxRat));
    mesh_value_release(out);
    mesh_value_release(upper);
    mesh_value_release(right);
    mesh_value_release(left);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    Operation operation;
    size_t width;
    int64_t a[CP_WIDTH * CP_WIDTH], b[CP_WIDTH * CP_WIDTH];
    int64_t x, y;
} CpProblem;

static int64_t ipow(int64_t base, size_t exponent)
{
    int64_t power = 1;
    for (size_t i = 0; i < exponent; ++i)
        power *= base;
    return power;
}

static int64_t dense_bivariate(const int64_t *coefficient, size_t width, int64_t x, int64_t y)
{
    int64_t sum = 0;
    for (size_t i = 0; i < width; ++i)
        for (size_t j = 0; j < width; ++j)
            sum += coefficient[i * width + j] * ipow(x, i) * ipow(y, j);
    return sum;
}

static void cp_reference(const void *problem, void *answer)
{
    const CpProblem *input = problem;
    int64_t *out = answer;
    const size_t width = input->width;
    const size_t product = input->operation == CP_MULTIPLY ? 2 * width - 1 : width;
    if (input->operation == CP_EVAL) {
        out[0] = dense_bivariate(input->a, width, input->x, input->y);
        return;
    }
    if (input->operation == CP_INTEGRAL) {
        MathxRat value = mathx_int(0);
        for (size_t i = 0; i < width; ++i)
            for (size_t j = 0; j < width; ++j)
                value = mathx_add(value, mathx_rat(input->a[i * width + j], (int64_t)((i + 1) * (j + 1))));
        *(MathxRat *)answer = value;
        return;
    }
    memset(out, 0, product * product * sizeof *out);
    for (size_t i = 0; i < width; ++i) {
        for (size_t j = 0; j < width; ++j) {
            if (input->operation == CP_ADD) {
                out[i * product + j] = input->a[i * width + j] + input->b[i * width + j];
            } else if (input->operation == CP_PARTIAL) {
                if (j)
                    out[i * product + j - 1] = (int64_t)j * input->a[i * width + j];
            } else {
                for (size_t k = 0; k < width; ++k)
                    for (size_t l = 0; l < width; ++l)
                        out[(i + k) * product + j + l] += input->a[i * width + j] * input->b[k * width + l];
            }
        }
    }
}

static MeshValue *continuous(MeshContext *ctx, size_t rank, size_t width, size_t seed, int64_t *dense)
{
    MeshPolynomialTermInput terms[2 * MAX_RANK][CP_WIDTH];
    MathxLimbs limbs[2 * MAX_RANK][CP_WIDTH];
    MeshUnivariateInput factors[2 * MAX_RANK];
    for (size_t k = 0; k < rank; ++k) {
        MathxRat x[CP_WIDTH], y[CP_WIDTH];
        for (size_t i = 0; i < width; ++i) {
            x[i] = mathx_int((int64_t)((i + 3 * k + seed) % 8) - 4);
            y[i] = mathx_int((int64_t)((3 * i + k + 2 * seed) % 7) - 3);
        }
        for (size_t i = 0; i < width; ++i)
            for (size_t j = 0; j < width; ++j)
                dense[i * width + j] += x[i].numerator * y[j].numerator;
        factors[2 * k] = univariate_input(MESH_DOMAIN_Q, x, width, terms[2 * k], limbs[2 * k]);
        factors[2 * k + 1] = univariate_input(MESH_DOMAIN_Q, y, width, terms[2 * k + 1], limbs[2 * k + 1]);
    }
    const uint64_t ids[] = {0, 1};
    const MeshContinuousCpInput input = {MESH_DOMAIN_Q, 2, rank, ids, factors, 2 * rank, NULL, NULL};
    return mathx_import(ctx, "function.continuous_cp@1", &input, sizeof input);
}

static MeshValue *coordinate(MeshContext *ctx, int64_t x, int64_t y)
{
    const MathxRat entries[] = {mathx_int(x), mathx_int(y)};
    return mathx_vector(ctx, MESH_DOMAIN_Q, 2, entries);
}

static void check_cp(MeshContext *ctx, MeshValue *out, const int64_t *expected, size_t width)
{
    const int64_t half = (int64_t)(width / 2);
    for (int64_t x = -half; x <= half; ++x)
        for (int64_t y = -half; y <= half; ++y) {
            MeshValue *position = coordinate(ctx, x, y);
            const MeshValue *args[] = {out, position};
            MeshValue *value = mathx_call(ctx, NULL, "function.evaluate", NULL, 0, args, 2, false);
            mathx_expect_rat(ctx, value, mathx_int(dense_bivariate(expected, width, x, y)));
            mesh_value_release(value);
            mesh_value_release(position);
        }
}

static void run_cp(Operation op, size_t scale)
{
    if (!grid_selected_case(routes[op].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t rank = (size_t[]){2, 4, MAX_RANK}[scale];
    const bool polynomial = op == CP_ADD || op == CP_MULTIPLY || op == CP_PARTIAL;
    const size_t width = scale + 2, product = op == CP_MULTIPLY ? 2 * width - 1 : width;
    CpProblem input = {.operation = op, .width = width, .x = -2, .y = 3};
    MeshContext *ctx = mathx_context();
    MeshValue *left = continuous(ctx, rank, width, 1, input.a), *right = NULL, *upper = NULL;
    if (op == CP_ADD || op == CP_MULTIPLY)
        right = continuous(ctx, rank, width, 3, input.b);
    if (op == CP_EVAL)
        right = coordinate(ctx, input.x, input.y);
    if (op == CP_INTEGRAL) {
        right = coordinate(ctx, 0, 0);
        upper = coordinate(ctx, 1, 1);
    }
    const MeshValue *args[] = {left, right, upper};
    const MeshAttr axis = {"axis", MESH_ATTR_U64, {.u64 = 1}};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *out = mathx_call(ctx, route->pin, route->operation, op == CP_PARTIAL ? &axis : NULL,
                                op == CP_PARTIAL, args, upper ? 3 : right ? 2 : 1, false);
    int64_t expected[CP_PRODUCT * CP_PRODUCT], answer[CP_PRODUCT * CP_PRODUCT];
    MathxRat expected_integral, answer_integral;
    if (op != CP_INTEGRAL) {
        cp_reference(&input, expected);
        if (polynomial)
            check_cp(ctx, out, expected, product);
        else
            mathx_expect_rat(ctx, out, mathx_int(expected[0]));
        mathx_report(route, scale, "separated_terms", rank, cp_reference, &input, expected, answer,
                     (polynomial ? product * product : 1) * sizeof *answer,
                     polynomial ? 0 : sizeof(int64_t));
    } else {
        cp_reference(&input, &expected_integral);
        mathx_expect_rat(ctx, out, expected_integral);
        mathx_report(route, scale, "separated_terms", rank, cp_reference, &input,
                     &expected_integral, &answer_integral, sizeof answer_integral, sizeof(MathxRat));
    }
    mesh_value_release(out);
    mesh_value_release(upper);
    mesh_value_release(right);
    mesh_value_release(left);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    Operation operation;
    size_t size;
    MathxRat nodes[MAX_NODES], coefficients[MAX_NODES], values[MAX_NODES], point;
} NewtonProblem;

static MathxRat evaluate_newton(const NewtonProblem *input, MathxRat x)
{
    MathxRat sum = mathx_int(0), product = mathx_int(1);
    for (size_t i = 0; i < input->size; ++i) {
        sum = mathx_add(sum, mathx_mul(product, input->coefficients[i]));
        if (i + 1 < input->size)
            product = mathx_mul(product, mathx_add(x, mathx_neg(input->nodes[i])));
    }
    return sum;
}

static void newton_reference(const void *problem, void *answer)
{
    const NewtonProblem *input = problem;
    MathxRat *out = answer;
    if (input->operation == NEWTON_EVAL || input->operation == NEWTON_INTERVAL) {
        out[0] = evaluate_newton(input, input->point);
        return;
    }
    MathxRat basis[MAX_NODES];
    if (input->operation == NEWTON_MONOMIAL) {
        MathxRat values[MAX_NODES];
        for (size_t i = 0; i < input->size; ++i)
            values[i] = evaluate_newton(input, input->nodes[i]);
        mathx_lagrange(input->nodes, values, input->size, basis, out);
    } else {
        mathx_lagrange(input->nodes, input->values, input->size, basis, out);
    }
}

static MeshValue *newton_input(MeshContext *ctx, const NewtonProblem *data, MeshDomain domain)
{
    MeshNumberInput nodes[MAX_NODES], coefficients[MAX_NODES];
    MathxLimbs limbs[2 * MAX_NODES];
    for (size_t i = 0; i < data->size; ++i) {
        nodes[i] = number(domain, data->nodes[i], &limbs[i]);
        coefficients[i] = number(domain, data->coefficients[i], &limbs[MAX_NODES + i]);
    }
    const MeshNewtonPolynomialInput spec = {domain, data->size, nodes, coefficients};
    return mathx_import(ctx, "polynomial.newton@1", &spec, sizeof spec);
}

static void run_newton(Operation op, size_t scale)
{
    if (!grid_selected_case(routes[op].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t n = (size_t[]){3, 5, MAX_NODES}[scale];
    const bool enclosed = op == NEWTON_INTERVAL, fit = op == NEWTON_FIT, monomial = op == NEWTON_MONOMIAL;
    NewtonProblem input = {.operation = op, .size = n, .point = {1, 2}};
    MathxRat ordinary[MAX_NODES];
    for (size_t i = 0; i < n; ++i) {
        input.nodes[i] = mathx_int((int64_t)i - 2);
        input.coefficients[i] = mathx_int((int64_t)((i * 3 + 2) % 7) - 3);
        ordinary[i] = mathx_int((int64_t)(i % 4) - 2);
    }
    for (size_t i = 0; fit && i < n; ++i)
        input.values[i] = mathx_direct_polynomial(ordinary, n, input.nodes[i]);
    MeshContext *ctx = mathx_context();
    MeshValue *a = NULL, *b = NULL;
    if (fit) {
        a = mathx_vector(ctx, MESH_DOMAIN_Q, n, input.nodes);
        b = mathx_vector(ctx, MESH_DOMAIN_Q, n, input.values);
    } else {
        a = newton_input(ctx, &input, enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q);
        if (!monomial)
            b = point(ctx, enclosed, input.point);
    }
    const MeshValue *args[] = {a, b};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *out = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, b ? 2 : 1, enclosed);
    MathxRat expected[MAX_NODES], answer[MAX_NODES];
    newton_reference(&input, expected);
    if (fit || monomial) {
        if (fit)
            mathx_require(!memcmp(ordinary, expected, n * sizeof *expected), "Lagrange did not recover source");
        check_univariate(ctx, out, expected, n, fit ? "polynomial.newton@1" : "polynomial.univariate@1");
    } else {
        expect_scalar(ctx, out, expected[0], enclosed);
    }
    mathx_report(route, scale, "newton_nodes", n, newton_reference, &input, expected, answer,
                 (fit || monomial ? n : 1) * sizeof *answer,
                 (monomial ? 2 * MAX_NODES + 2 : fit ? MAX_NODES + 2 : 2) * sizeof(MathxRat));
    mesh_value_release(out);
    mesh_value_release(b);
    mesh_value_release(a);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    Operation operation;
    size_t size;
    MathxRat coefficient[MAX_CELLS][CELL_WIDTH];
    int64_t lower_twice, upper_twice;
} PieceProblem;

static void piece_reference(const void *problem, void *answer)
{
    const PieceProblem *input = problem;
    MathxRat *out = answer;
    const size_t n = input->size;
    if (input->operation == PIECE_PARTIAL) {
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 1; j < CELL_WIDTH; ++j)
                out[(CELL_WIDTH - 1) * i + j - 1] = mathx_mul(mathx_int((int64_t)j), input->coefficient[i][j]);
    } else if (input->operation == PIECE_EVAL || input->operation == PIECE_EVAL_INTERVAL) {
        size_t i = 0;
        while (i + 1 < n && (int64_t)(2 * i + 2) <= input->upper_twice)
            ++i;
        out[0] = mathx_direct_polynomial(input->coefficient[i], CELL_WIDTH, mathx_rat(input->upper_twice, 2));
    } else {
        out[0] = mathx_int(0);
        for (size_t i = 0; i < n; ++i) {
            const int64_t first = (int64_t)(2 * i), last = first + 2;
            const int64_t lo = input->lower_twice > first ? input->lower_twice : first;
            const int64_t hi = input->upper_twice < last ? input->upper_twice : last;
            if (lo < hi)
                out[0] = mathx_add(out[0], integral(input->coefficient[i], CELL_WIDTH, mathx_rat(lo, 2), mathx_rat(hi, 2)));
        }
    }
}

static MeshValue *piecewise_input(MeshContext *ctx, const PieceProblem *data, MeshDomain domain)
{
    MeshNumberInput breaks[MAX_CELLS + 1];
    MeshUnivariateInput cells[MAX_CELLS];
    MeshPolynomialTermInput terms[MAX_CELLS][CELL_WIDTH];
    MathxLimbs breaks_limbs[MAX_CELLS + 1], terms_limbs[MAX_CELLS][CELL_WIDTH];
    for (size_t i = 0; i <= data->size; ++i) {
        breaks[i] = number(domain, mathx_int((int64_t)i), &breaks_limbs[i]);
        if (i < data->size)
            cells[i] = univariate_input(domain, data->coefficient[i], CELL_WIDTH, terms[i], terms_limbs[i]);
    }
    const MeshPiecewisePolynomialInput input = {domain, data->size, breaks, cells};
    return mathx_import(ctx, "field.piecewise_polynomial@1", &input, sizeof input);
}

static void check_piecewise(MeshContext *ctx, MeshValue *out, const MathxRat *coefficients, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        for (int64_t quarter = 1; quarter <= 3; quarter += 2) {
            const MathxRat x = mathx_rat(4 * (int64_t)i + quarter, 4);
            MeshValue *position = mathx_scalar(ctx, x);
            const MeshValue *args[] = {out, position};
            MeshValue *value = mathx_call(ctx, NULL, "function.evaluate", NULL, 0, args, 2, false);
            const MathxRat *cell = coefficients + i * (CELL_WIDTH - 1);
            mathx_expect_rat(ctx, value, mathx_direct_polynomial(cell, CELL_WIDTH - 1, x));
            mesh_value_release(value);
            mesh_value_release(position);
        }
}

static void run_piecewise(Operation op, size_t scale)
{
    if (!grid_selected_case(routes[op].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t n = (size_t[]){3, 6, MAX_CELLS}[scale];
    const bool enclosed = op == PIECE_EVAL_INTERVAL || op == PIECE_INTEGRAL_INTERVAL;
    const bool integrates = op == PIECE_INTEGRAL || op == PIECE_INTEGRAL_INTERVAL;
    PieceProblem input = {.operation = op, .size = n, .lower_twice = 1, .upper_twice = (int64_t)(2 * n - 1)};
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < CELL_WIDTH; ++j)
            input.coefficient[i][j] = mathx_int((int64_t)((i * 5 + j * 2 + 1) % 7) - 3);
    MeshContext *ctx = mathx_context();
    MeshValue *field = piecewise_input(ctx, &input, enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q);
    MeshValue *hi = op == PIECE_PARTIAL ? NULL : point(ctx, enclosed, mathx_rat(input.upper_twice, 2));
    MeshValue *lo = integrates ? point(ctx, enclosed, mathx_rat(input.lower_twice, 2)) : NULL;
    const MeshValue *args[] = {field, lo ? lo : hi, lo ? hi : NULL};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *out = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, lo ? 3 : hi ? 2 : 1, enclosed);
    MathxRat expected[MAX_CELLS * (CELL_WIDTH - 1)], answer[MAX_CELLS * (CELL_WIDTH - 1)];
    piece_reference(&input, expected);
    if (op == PIECE_PARTIAL)
        check_piecewise(ctx, out, expected, n);
    else
        expect_scalar(ctx, out, expected[0], enclosed);
    mathx_report(route, scale, "piecewise_cells", n, piece_reference, &input, expected, answer,
                 (op == PIECE_PARTIAL ? n * (CELL_WIDTH - 1) : 1) * sizeof *answer,
                 integrates ? 4 * sizeof(MathxRat) : op == PIECE_PARTIAL ? 0 : 2 * sizeof(MathxRat));
    mesh_value_release(out);
    mesh_value_release(lo);
    mesh_value_release(hi);
    mesh_value_release(field);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t scale = 0; scale < sizeof mathx_scales / sizeof *mathx_scales; ++scale) {
        for (Operation op = UNI_EVAL; op <= UNI_INTEGRAL_INTERVAL; ++op)
            run_univariate(op, scale);
        for (Operation op = CP_EVAL; op <= CP_INTEGRAL; ++op)
            run_cp(op, scale);
        for (Operation op = NEWTON_FIT; op <= NEWTON_MONOMIAL; ++op)
            run_newton(op, scale);
        for (Operation op = PIECE_EVAL; op <= PIECE_PARTIAL; ++op)
            run_piecewise(op, scale);
    }
    return 0;
}
