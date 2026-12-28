/* Exact arithmetic baselines for recurrences, interpolation, series and jets. */
#include <mesh/formats/process.h>
#include "mathx_polynomial.h"

typedef enum { REC_TERM, REC_PREFIX, REC_STATE, TREE_BUILD, TREE_EVALUATE, TREE_INTERPOLATE,
               SERIES_ADD, SERIES_MULTIPLY, SERIES_INVERSE, SERIES_LOG, SERIES_EXP,
               CONVOLUTION_P1, CONVOLUTION_P2, CONVOLUTION_Z,
               JET_BUILD, JET_ADD, JET_MULTIPLY, JET_RECIPROCAL, JET_COMPOSE, JET_DERIVATIVE } Operation;

static const MathxRoute routes[] = {
    [REC_TERM] = {"S30.recurrence.term.v1", "sequence.term", "i64_sequential_recurrence"},
    [REC_PREFIX] = {"S30.recurrence.prefix_sum.v1", "sequence.prefix_sum", "i64_sequential_recurrence_prefix"},
    [REC_STATE] = {"S30.recurrence.advance.v1", "sequence.advance", "i64_sequential_recurrence_state"},
    [TREE_BUILD] = {"S76.tree.build.v1", "polynomial.tree_build", "rational_vandermonde_evaluation_table"},
    [TREE_EVALUATE] = {"S76.tree.evaluate.v1", "polynomial.tree_evaluate", "rational_repeated_direct_evaluation"},
    [TREE_INTERPOLATE] = {"S76.tree.interpolate.v1", "polynomial.tree_interpolate", "rational_lagrange_coefficients"},
    [SERIES_ADD] = {"S77.series.add.v1", "series.add", "rational_truncated_coefficient_addition"},
    [SERIES_MULTIPLY] = {"S77.series.multiply.v1", "series.multiply", "rational_truncated_schoolbook_product"},
    [SERIES_INVERSE] = {"S77.series.reciprocal.v1", "series.reciprocal", "i64_geometric_binomial_coefficient_sum"},
    [SERIES_LOG] = {"S77.series.log.v1", "series.log", "rational_alternating_logarithm_coefficients"},
    [SERIES_EXP] = {"S77.series.exp.v1", "series.exp", "rational_exponential_factorials"},
    [CONVOLUTION_P1] = {"S78.convolution.p2013265921.v1", "signal.convolve_p2013265921", "i64_schoolbook_then_residue"},
    [CONVOLUTION_P2] = {"S78.convolution.p1811939329.v1", "signal.convolve_p1811939329", "i64_schoolbook_then_residue"},
    [CONVOLUTION_Z] = {"S78.convolution.integer.v1", "signal.convolve_integer", "i64_signed_schoolbook"},
    [JET_BUILD] = {"S79.jet.build.v1", "jet.build", "i64_packed_bivariate_monomials"},
    [JET_ADD] = {"S79.jet.add.v1", "jet.add", "i64_packed_bivariate_coefficient_sum"},
    [JET_MULTIPLY] = {"S79.jet.multiply.v1", "jet.multiply", "i64_dense_bivariate_convolution"},
    [JET_RECIPROCAL] = {"S79.jet.reciprocal.v1", "jet.reciprocal", "i64_geometric_binomial_coefficients"},
    [JET_COMPOSE] = {"S79.jet.compose.v1", "jet.compose", "i64_bivariate_binomial_substitution"},
    [JET_DERIVATIVE] = {"S79.jet.derivative.v1", "jet.derivative", "i64_mixed_monomial_factorials"},
};

enum { MAX_SERIES = 16, MAX_TREE = 8, MAX_CONVOLUTION = 73, MAX_ORDER = 5, MAX_JET = 21 };

typedef struct { Operation operation; size_t index; } RecurrenceProblem;

static void recurrence_reference(const void *problem, void *answer)
{
    const RecurrenceProblem *input = problem;
    MathxRat *out = answer;
    int64_t left = 1, right = 2, sum = 0;
    for (size_t i = 0; i < input->index; ++i) {
        const int64_t next = left + right;
        if (input->operation == REC_PREFIX)
            sum += left;
        left = right;
        right = next;
    }
    out[0] = mathx_int(input->operation == REC_PREFIX ? sum : left);
    if (input->operation == REC_STATE)
        out[1] = mathx_int(right);
}

static void run_recurrence(Operation op, size_t scale)
{
    const RecurrenceProblem input = {op, (size_t[]){12, 24, 42}[scale]};
    MathxLimbs limbs[4];
    const MeshNumberInput coefficients[] = {{.numerator = mathx_integer_input(1, limbs[0].numerator)},
                                            {.numerator = mathx_integer_input(1, limbs[1].numerator)}};
    const MeshNumberInput initial[] = {{.numerator = mathx_integer_input(1, limbs[2].numerator)},
                                       {.numerator = mathx_integer_input(2, limbs[3].numerator)}};
    const MeshRecurrenceInput recurrence = {MESH_DOMAIN_Z, 2, coefficients, initial};
    MeshContext *ctx = mathx_context();
    MeshValue *model = mathx_import(ctx, "sequence.linear_recurrence@1", &recurrence, sizeof recurrence);
    const MeshValue *args[] = {model};
    const MeshAttr n = {"n", MESH_ATTR_U64, {.u64 = input.index}};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, &n, 1, args, 1, false);
    MathxRat expected[2], answer[2];
    recurrence_reference(&input, expected);
    if (op == REC_STATE)
        mathx_expect_vector(ctx, result, expected, 2, false);
    else
        mathx_expect_rat(ctx, result, expected[0]);
    mathx_report(route, scale, "recurrence_index", input.index, recurrence_reference, &input,
                 expected, answer, (op == REC_STATE ? 2 : 1) * sizeof *answer, 3 * sizeof(int64_t));
    mesh_value_release(result);
    mesh_value_release(model);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    Operation operation;
    size_t size;
    MathxRat nodes[MAX_TREE], coefficients[MAX_TREE], values[MAX_TREE];
} TreeProblem;

static void tree_reference(const void *problem, void *answer)
{
    const TreeProblem *input = problem;
    MathxRat *out = answer;
    const size_t n = input->size;
    if (input->operation == TREE_INTERPOLATE) {
        MathxRat basis[MAX_TREE];
        mathx_lagrange(input->nodes, input->values, n, basis, out);
        return;
    }
    for (size_t row = 0; row < n; ++row) {
        if (input->operation == TREE_EVALUATE) {
            out[row] = mathx_direct_polynomial(input->coefficients, n, input->nodes[row]);
        } else {
            out[row * n] = mathx_int(1);
            for (size_t j = 1; j < n; ++j)
                out[row * n + j] = mathx_mul(out[row * n + j - 1], input->nodes[row]);
        }
    }
}

static void check_tree(MeshContext *ctx, MeshValue *tree, const MathxRat *expected, size_t n)
{
    MeshValueInfo info;
    mathx_check(ctx, mesh_value_describe(tree, &info), "describe polynomial tree");
    mathx_require(!strcmp(info.format_id, "polynomial.tree@1") && info.domain == MESH_DOMAIN_Q,
                  "polynomial tree descriptor differs");
    for (size_t j = 0; j < n; ++j) {
        MathxRat basis[MAX_TREE], column[MAX_TREE];
        for (size_t i = 0; i < n; ++i) {
            basis[i] = mathx_int(i == j);
            column[i] = expected[i * n + j];
        }
        MeshValue *coefficients = mathx_vector(ctx, MESH_DOMAIN_Q, n, basis);
        const MeshValue *args[] = {tree, coefficients};
        MeshValue *values = mathx_call(ctx, NULL, "polynomial.tree_evaluate", NULL, 0, args, 2, false);
        mathx_expect_vector(ctx, values, column, n, false);
        mesh_value_release(values);
        mesh_value_release(coefficients);
    }
}

static void run_tree(Operation op, size_t scale)
{
    const size_t n = (size_t[]){3, 5, MAX_TREE}[scale];
    TreeProblem input = {.operation = op, .size = n};
    for (size_t i = 0; i < n; ++i) {
        input.nodes[i] = mathx_int((int64_t)i - 3);
        input.coefficients[i] = mathx_int((int64_t)((i * 3 + 1) % 7) - 3);
    }
    for (size_t i = 0; i < n; ++i)
        input.values[i] = mathx_direct_polynomial(input.coefficients, n, input.nodes[i]);
    MeshContext *ctx = mathx_context();
    MeshValue *points = mathx_vector(ctx, MESH_DOMAIN_Q, n, input.nodes);
    const MeshValue *point_args[] = {points};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *tree = mathx_call(ctx, op == TREE_BUILD ? route->pin : NULL, "polynomial.tree_build",
                                 NULL, 0, point_args, 1, false);
    MathxRat expected[MAX_TREE * MAX_TREE], answer[MAX_TREE * MAX_TREE];
    tree_reference(&input, expected);
    if (op == TREE_BUILD) {
        check_tree(ctx, tree, expected, n);
    } else {
        MeshValue *operand = mathx_vector(ctx, MESH_DOMAIN_Q, n,
                                          op == TREE_EVALUATE ? input.coefficients : input.values);
        const MeshValue *args[] = {tree, operand};
        MeshValue *out = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, 2, false);
        mathx_expect_vector(ctx, out, expected, n, false);
        mesh_value_release(out);
        mesh_value_release(operand);
    }
    const size_t scratch = op == TREE_INTERPOLATE ? (MAX_TREE + 2) * sizeof(MathxRat)
                           : op == TREE_EVALUATE ? 2 * sizeof(MathxRat) : 0;
    mathx_report(route, scale, "interpolation_nodes", n, tree_reference, &input,
                 expected, answer, (op == TREE_BUILD ? n * n : n) * sizeof *answer, scratch);
    mesh_value_release(tree);
    mesh_value_release(points);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    Operation operation;
    size_t size;
    MathxRat left[MAX_SERIES], right[MAX_SERIES];
} SeriesProblem;

static void series_reference(const void *problem, void *answer)
{
    const SeriesProblem *input = problem;
    MathxRat *out = answer;
    const size_t n = input->size;
    const Operation op = input->operation;
    for (size_t k = 0; k < n; ++k) {
        if (op == SERIES_ADD) {
            out[k] = mathx_add(input->left[k], input->right[k]);
        } else if (op == SERIES_MULTIPLY) {
            out[k] = mathx_int(0);
            for (size_t i = 0; i <= k; ++i)
                out[k] = mathx_add(out[k], mathx_mul(input->left[i], input->right[k - i]));
        } else if (op == SERIES_INVERSE) {
            /* Coefficient of x^k in sum_j x^j (1+x)^j. */
            int64_t coefficient = 0;
            for (size_t j = (k + 1) / 2; j <= k; ++j)
                coefficient += mathx_choose(j, k - j);
            out[k] = mathx_int(coefficient);
        } else if (op == SERIES_LOG) {
            out[k] = k ? mathx_rat(k % 2 ? 1 : -1, (int64_t)k) : mathx_int(0);
        } else {
            out[k] = mathx_rat(1, mathx_factorial(k));
        }
    }
}

static void run_series(Operation op, size_t scale)
{
    const size_t n = (size_t[]){4, 8, MAX_SERIES}[scale];
    const bool binary = op == SERIES_ADD || op == SERIES_MULTIPLY;
    SeriesProblem input = {.operation = op, .size = n};
    for (size_t i = 0; i < n; ++i) {
        input.left[i] = mathx_int((int64_t)((3 * i + 5) % 9) - 4);
        input.right[i] = mathx_int((int64_t)((5 * i + 1) % 7) - 3);
        if (op == SERIES_INVERSE)
            input.left[i] = mathx_int(!i ? 1 : i <= 2 ? -1 : 0);
        if (op == SERIES_LOG)
            input.left[i] = mathx_int(i <= 1);
        if (op == SERIES_EXP)
            input.left[i] = mathx_int(i == 1);
    }
    MeshContext *ctx = mathx_context();
    MeshValue *left = mathx_vector(ctx, MESH_DOMAIN_Q, n, input.left);
    MeshValue *right = binary ? mathx_vector(ctx, MESH_DOMAIN_Q, n, input.right) : NULL;
    const MeshValue *args[] = {left, right};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, binary ? 2 : 1, false);
    MathxRat expected[MAX_SERIES], answer[MAX_SERIES];
    series_reference(&input, expected);
    mathx_expect_vector(ctx, result, expected, n, false);
    mathx_report(route, scale, "series_coefficients", n, series_reference, &input,
                 expected, answer, n * sizeof *answer,
                 op == SERIES_INVERSE || op == SERIES_EXP ? sizeof(int64_t) : 0);
    mesh_value_release(result);
    mesh_value_release(right);
    mesh_value_release(left);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    size_t left_length, right_length;
    int64_t left[MAX_CONVOLUTION], right[MAX_CONVOLUTION], modulus;
} ConvProblem;

static void convolution_reference(const void *problem, void *answer)
{
    const ConvProblem *input = problem;
    int64_t *out = answer;
    const size_t n = input->left_length + input->right_length - 1;
    memset(out, 0, n * sizeof *out);
    for (size_t i = 0; i < input->left_length; ++i)
        for (size_t j = 0; j < input->right_length; ++j)
            out[i + j] += input->left[i] * input->right[j];
    if (input->modulus)
        for (size_t i = 0; i < n; ++i) {
            out[i] %= input->modulus;
            if (out[i] < 0)
                out[i] += input->modulus;
        }
}

static void run_convolution(Operation op, size_t scale)
{
    const size_t a = (size_t[]){8, 24, MAX_CONVOLUTION}[scale], b = a - 3, n = a + b - 1;
    const int64_t modulus = op == CONVOLUTION_P1 ? 2013265921 : op == CONVOLUTION_P2 ? 1811939329 : 0;
    ConvProblem input = {.left_length = a, .right_length = b, .modulus = modulus};
    MathxRat x[MAX_CONVOLUTION], y[MAX_CONVOLUTION];
    for (size_t i = 0; i < a; ++i) {
        input.left[i] = ((int64_t)((5 * i + 1) % 23) - 11) * 10007;
        x[i] = mathx_int(input.left[i]);
        if (i < b) {
            input.right[i] = ((int64_t)((7 * i + 3) % 29) - 14) * 19997;
            y[i] = mathx_int(input.right[i]);
        }
    }
    MeshContext *ctx = mathx_context();
    MeshValue *left = mathx_vector(ctx, MESH_DOMAIN_Z, a, x);
    MeshValue *right = mathx_vector(ctx, MESH_DOMAIN_Z, b, y);
    const MeshValue *args[] = {left, right};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, 2, false);
    int64_t expected[2 * MAX_CONVOLUTION], answer[2 * MAX_CONVOLUTION];
    convolution_reference(&input, expected);
    MeshBlob data = {0};
    mathx_check(ctx, mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &data), "export convolution");
    mathx_require(data.size == n * sizeof *answer && !memcmp(data.data, expected, data.size),
                  "convolution coefficients differ");
    mesh_blob_release(ctx, &data);
    mathx_report(route, scale, "left_convolution_length", a, convolution_reference, &input,
                 expected, answer, n * sizeof *answer, 0);
    mesh_value_release(result);
    mesh_value_release(right);
    mesh_value_release(left);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    Operation operation;
    size_t order;
    int64_t left[MAX_JET], right[MAX_JET];
} JetProblem;

static size_t packed(size_t x, size_t y)
{
    return (x + y) * (x + y + 1) / 2 + y;
}

static void jet_reference(const void *problem, void *answer)
{
    const JetProblem *input = problem;
    int64_t *out = answer;
    const size_t degree = input->order, count = packed(0, degree) + 1;
    const Operation op = input->operation;
    if (op == JET_DERIVATIVE) {
        const size_t x = degree / 2, y = degree - x;
        out[0] = input->left[packed(x, y)] * mathx_factorial(x) * mathx_factorial(y);
        return;
    }
    memset(out, 0, count * sizeof *out);
    for (size_t x = 0; x <= degree; ++x)
        for (size_t y = 0; y <= degree - x; ++y) {
            const size_t i = packed(x, y);
            if (op == JET_BUILD) {
                out[i] = input->left[i];
            } else if (op == JET_ADD) {
                out[i] = input->left[i] + input->right[i];
            } else if (op == JET_MULTIPLY) {
                for (size_t u = 0; u <= x; ++u)
                    for (size_t v = 0; v <= y; ++v)
                        out[i] += input->left[packed(u, v)] * input->right[packed(x - u, y - v)];
            } else if (op == JET_RECIPROCAL) {
                out[i] = mathx_choose(x + y, y);
            } else {
                /* Replace y with x+2y in each monomial. */
                for (size_t k = 0; k <= y; ++k)
                    out[packed(x + y - k, k)] += input->left[i] * mathx_choose(y, k) * (INT64_C(1) << k);
            }
        }
}

static void check_jet(MeshContext *ctx, MeshValue *jet, const int64_t *expected, size_t degree)
{
    MeshValueInfo info;
    mathx_check(ctx, mesh_value_describe(jet, &info), "describe Taylor jet");
    mathx_require(info.terms_upper == packed(0, degree) + 1 && info.domain == MESH_DOMAIN_Q
                  && !strcmp(info.format_id, "algebra.jet@1"), "jet descriptor differs");
    const MeshValue *args[] = {jet};
    for (size_t x = 0; x <= degree; ++x)
        for (size_t y = 0; y <= degree - x; ++y) {
            const size_t i = packed(x, y);
            const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = i}};
            MeshValue *value = mathx_call(ctx, NULL, "jet.derivative", &index, 1, args, 1, false);
            mathx_expect_rat(ctx, value, mathx_int(expected[i] * mathx_factorial(x) * mathx_factorial(y)));
            mesh_value_release(value);
        }
}

static void run_jet(Operation op, size_t scale)
{
    const size_t degree = (size_t[]){2, 3, MAX_ORDER}[scale], count = packed(0, degree) + 1;
    const bool binary = op == JET_ADD || op == JET_MULTIPLY || op == JET_COMPOSE;
    JetProblem input = {.operation = op, .order = degree};
    MathxRat x[MAX_JET], y[MAX_JET];
    for (size_t i = 0; i < count; ++i) {
        input.left[i] = (int64_t)((3 * i + 2) % 7) - 3;
        input.right[i] = (int64_t)((2 * i + 1) % 5) - 2;
        if (op == JET_RECIPROCAL)
            input.left[i] = !i ? 1 : i <= 2 ? -1 : 0;
        if (op == JET_COMPOSE)
            input.right[i] = i == 1 ? 1 : i == 2 ? 2 : 0;
        x[i] = mathx_int(input.left[i]);
        y[i] = mathx_int(input.right[i]);
    }
    MeshContext *ctx = mathx_context();
    MeshValue *coefficients = mathx_vector(ctx, MESH_DOMAIN_Q, count, x);
    const MeshValue *build_args[] = {coefficients};
    const MeshAttr shape[] = {{"dimensions", MESH_ATTR_U64, {.u64 = 2}}, {"order", MESH_ATTR_U64, {.u64 = degree}}};
    const MathxRoute *route = &routes[op];
    mathx_variant(scale);
    MeshValue *left = mathx_call(ctx, op == JET_BUILD ? route->pin : NULL, "jet.build", shape, 2, build_args, 1, false);
    int64_t expected[MAX_JET], answer[MAX_JET];
    jet_reference(&input, expected);
    if (op == JET_BUILD) {
        check_jet(ctx, left, expected, degree);
    } else {
        MeshValue *right_coefficients = binary ? mathx_vector(ctx, MESH_DOMAIN_Q, count, y) : NULL;
        const MeshValue *rhs_args[] = {right_coefficients};
        MeshValue *right = binary ? mathx_call(ctx, NULL, "jet.build", shape, 2, rhs_args, 1, false) : NULL;
        const MeshValue *args[] = {left, right};
        const size_t x_order = degree / 2;
        const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = packed(x_order, degree - x_order)}};
        const MeshAttr axis = {"axis", MESH_ATTR_U64, {.u64 = 1}};
        const MeshAttr *attrs = op == JET_DERIVATIVE ? &index : op == JET_COMPOSE ? &axis : NULL;
        MeshValue *result = mathx_call(ctx, route->pin, route->operation, attrs, attrs != NULL,
                                       args, binary ? 2 : 1, false);
        if (op == JET_DERIVATIVE)
            mathx_expect_rat(ctx, result, mathx_int(expected[0]));
        else
            check_jet(ctx, result, expected, degree);
        mesh_value_release(result);
        mesh_value_release(right);
        mesh_value_release(right_coefficients);
    }
    mathx_report(route, scale, "jet_order", degree, jet_reference, &input, expected, answer,
                 (op == JET_DERIVATIVE ? 1 : count) * sizeof *answer, 0);
    mesh_value_release(left);
    mesh_value_release(coefficients);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t scale = 0; scale < sizeof mathx_scales / sizeof *mathx_scales; ++scale) {
        for (Operation op = REC_TERM; op <= REC_STATE; ++op)
            run_recurrence(op, scale);
        for (Operation op = TREE_BUILD; op <= TREE_INTERPOLATE; ++op)
            run_tree(op, scale);
        for (Operation op = SERIES_ADD; op <= SERIES_EXP; ++op)
            run_series(op, scale);
        for (Operation op = CONVOLUTION_P1; op <= CONVOLUTION_Z; ++op)
            run_convolution(op, scale);
        for (Operation op = JET_BUILD; op <= JET_DERIVATIVE; ++op)
            run_jet(op, scale);
    }
    return 0;
}
