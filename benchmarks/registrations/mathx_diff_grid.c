/* Independent product expansion and explicit derivatives. */
#include <mesh/families/calculus.h>
#include <mesh/formats/expression.h>
#include "mathx.h"

typedef enum { SENSITIVITY, EVAL, FORWARD, GRADIENT, VJP, INTERVAL_VJP, HVP, IMPLICIT } Operation;

static const MathxRoute routes[] = {
    [SENSITIVITY] = {"S07.sensitivity.v1", "calculus.log_derivative_at_zero", "expanded_product_constant_and_linear_coefficients"},
    [EVAL] = {"S45.expression.evaluate.v1", "expression.evaluate", "i64_expanded_polynomial"},
    [FORWARD] = {"S45.expression.forward.v1", "calculus.directional_derivative", "i64_expanded_polynomial_directional"},
    [GRADIENT] = {"S46.expression.gradient.v1", "calculus.gradient", "i64_explicit_polynomial_gradient"},
    [VJP] = {"S46.expression.vjp.v1", "calculus.vjp", "i64_explicit_gradient_times_seed"},
    [INTERVAL_VJP] = {"S46.expression.vjp.interval.v1", "calculus.vjp", "i64_explicit_gradient_seed_endpoints"},
    [HVP] = {"S86.expression.hvp.v1", "calculus.hvp", "i64_explicit_hessian_matvec"},
    [IMPLICIT] = {"S87.implicit.directional.v1", "implicit.directional", "rational_implicit_branch_substitution"},
};

enum { MAX_AXES = 8, MAX_GROUPS = 8 };

typedef struct {
    Operation operation;
    size_t size;
    int64_t x[MAX_AXES], direction[MAX_AXES];
    MeshCalculusGroup groups[MAX_GROUPS];
} Problem;

static void sensitivity_reference(const void *problem, void *answer)
{
    const Problem *input = problem;
    double constant = 1, linear = 0;
    for (size_t i = 0; i < input->size; ++i) {
        const MeshCalculusGroup factor = input->groups[i];
        for (uint64_t j = 0; j < factor.count; ++j) {
            linear = constant * factor.slope + linear * factor.base;
            constant *= factor.base;
        }
    }
    *(double *)answer = linear / constant;
}

/* The DAG uses adjacent products and squares. The comparator expands
 * f(x) = sum_i (x_i^2 + x_i x_(i+1)) and differentiates the monomials. */
static void expression_reference(const void *problem, void *answer)
{
    const Problem *input = problem;
    MathxRat *out = answer;
    const size_t n = input->size;
    const int64_t *x = input->x, *v = input->direction;
    const Operation op = input->operation;
    if (op == EVAL || op == FORWARD) {
        int64_t value = 0, tangent = 0;
        for (size_t i = 0; i < n; ++i) {
            const size_t j = (i + 1) % n;
            value += x[i] * x[i] + x[i] * x[j];
            if (op == FORWARD)
                tangent += 2 * x[i] * v[i] + x[i] * v[j] + v[i] * x[j];
        }
        out[0] = mathx_int(value);
        if (op == FORWARD)
            out[1] = mathx_int(tangent);
        return;
    }

    for (size_t i = 0; i < n; ++i) {
        const size_t previous = (i + n - 1) % n, next = (i + 1) % n;
        if (op == HVP) {
            int64_t hv = 0;
            for (size_t j = 0; j < n; ++j) {
                const int64_t hessian_entry = 2 * (i == j) + (j == previous) + (j == next);
                hv += hessian_entry * v[j];
            }
            out[i] = mathx_int(hv);
        } else {
            const int64_t gradient = 2 * x[i] + x[previous] + x[next];
            out[i] = mathx_int(op == GRADIENT ? gradient : -2 * gradient);
            if (op == INTERVAL_VJP) {
                const MathxRat other = mathx_int(-gradient);
                out[n + i] = out[i].numerator <= other.numerator ? other : out[i];
                if (other.numerator < out[i].numerator)
                    out[i] = other;
            }
        }
    }
}

/* F_i(z,t) = z_i^2 + z_(i-1) - t_i. Its positive branch is the
 * nested radical z_i = sqrt(t_i - z_(i-1)), with z_(-1) = 0. */
static void implicit_reference(const void *problem, void *answer)
{
    const Problem *input = problem;
    MathxRat *out = answer;
    MathxRat previous = mathx_int(0);
    for (size_t i = 0; i < input->size; ++i) {
        const MathxRat numerator = mathx_add(mathx_int(input->direction[i]), mathx_neg(previous));
        previous = mathx_div(numerator, mathx_int(2 * input->x[i]));
        out[i] = previous;
    }
}

static void run_sensitivity(size_t scale)
{
    const Problem problems[] = {
        {.size = 2, .groups = {{2, 2, 3}, {3, 4, -5}}},
        {.size = 4, .groups = {{5, 2, 3}, {7, 4, -5}, {3, 1, 2}, {4, 4, -2}}},
        {.size = 8, .groups = {{6, 2, 3}, {8, 4, -5}, {5, 1, 2}, {10, 4, -2},
                              {7, 2, -1}, {5, 1, 3}, {3, 4, 7}, {2, 2, 1}}},
    };
    const Problem *input = &problems[scale];
    const MathxRoute *route = &routes[SENSITIVITY];
    MeshContext *ctx = mathx_context();
    const MeshCalculusModel model = {input->groups, input->size};
    MeshValue *value = mathx_import(ctx, "legacy.calculus_groups@1", &model, sizeof model);
    const MeshValue *args[] = {value};
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, 1, true);
    double expected, actual;
    sensitivity_reference(input, &expected);
    mathx_expect_interval(ctx, result, expected, expected, 1e-10L);
    mathx_report(route, scale, "factor_groups", input->size, sensitivity_reference, input,
                 &expected, &actual, sizeof actual, 2 * sizeof(double));
    mesh_value_release(result);
    mesh_value_release(value);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

static MeshValue *expression(MeshContext *ctx, size_t n, MeshDomain domain)
{
    MeshExpressionNode nodes[5 * MAX_AXES];
    for (size_t i = 0; i < n; ++i)
        nodes[i] = (MeshExpressionNode){.op = MESH_EXPR_INPUT, .slot = i};
    size_t count = n, sum = 0;
    for (size_t i = 0; i < n; ++i) {
        const size_t square = count, product = count + 1, term = count + 2;
        nodes[count++] = (MeshExpressionNode){.op = MESH_EXPR_POWER, .left = i, .exponent = 2};
        nodes[count++] = (MeshExpressionNode){.op = MESH_EXPR_MULTIPLY, .left = i, .right = (i + 1) % n};
        nodes[count++] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = square, .right = product};
        if (i) {
            nodes[count] = (MeshExpressionNode){.op = MESH_EXPR_ADD, .left = sum, .right = term};
            sum = count++;
        } else {
            sum = term;
        }
    }
    const MeshExpressionInput source = {domain, n, count, sum, NULL, nodes};
    return mathx_import(ctx, "expression.dag@1", &source, sizeof source);
}

static void run_expression(Operation op, size_t scale)
{
    const size_t sizes[] = {2, 4, MAX_AXES};
    const size_t n = sizes[scale];
    const bool enclosed = op == INTERVAL_VJP;
    const MeshDomain domain = enclosed ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q;
    const MathxRoute *route = &routes[op];
    Problem input = {.operation = op, .size = n};
    MathxRat x[MAX_AXES], tangent[MAX_AXES];
    for (size_t i = 0; i < n; ++i) {
        input.x[i] = (int64_t)(i % 5) - 2;
        input.direction[i] = (int64_t)(i % 3) + 1;
        x[i] = mathx_int(input.x[i]);
        tangent[i] = mathx_int(input.direction[i]);
    }
    MeshContext *ctx = mathx_context();
    MeshValue *program = expression(ctx, n, domain), *point = mathx_vector(ctx, domain, n, x), *third = NULL;
    if (op == FORWARD || op == HVP)
        third = mathx_vector(ctx, domain, n, tangent);
    else if (op == VJP)
        third = mathx_scalar(ctx, mathx_int(-2));
    else if (enclosed)
        third = mathx_interval(ctx, -2, -1);
    const MeshValue *args[] = {program, point, third};
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, third ? 3 : 2, enclosed);
    MathxRat expected[2 * MAX_AXES], answer[2 * MAX_AXES];
    expression_reference(&input, expected);
    size_t count = n;
    if (op == EVAL) {
        count = 1;
        mathx_expect_rat(ctx, result, expected[0]);
    } else if (op == FORWARD) {
        count = 2;
        size_t arity;
        mathx_check(ctx, mesh_tuple_size(result, &arity), "read directional derivative arity");
        mathx_require(arity == count, "directional derivative must contain value and tangent");
        for (size_t i = 0; i < count; ++i) {
            MeshValue *member = NULL;
            mathx_check(ctx, mesh_tuple_get(ctx, result, i, &member), "read directional derivative tuple");
            mathx_expect_rat(ctx, member, expected[i]);
            mesh_value_release(member);
        }
    } else if (enclosed) {
        count = 2 * n;
        for (size_t i = 0; i < n; ++i) {
            MeshValue *value = mathx_entry(ctx, result, i, true);
            /* Each occurrence can propagate its own copy of the unit-width
             * seed. Only cancellation between opposite slopes widens the
             * exact interval, by half the difference of the two widths. */
            const long double prev = input.x[(i + n - 1) % n], next = input.x[(i + 1) % n];
            const long double self = 2 * input.x[i];
            const long double widening = (fabsl(self) + fabsl(prev) + fabsl(next) -
                                          fabsl(self + prev + next)) / 2;
            mathx_expect_interval(ctx, value, mathx_real(expected[i]), mathx_real(expected[n + i]),
                                  widening + 1e-10L);
            mesh_value_release(value);
        }
        MeshAxisGroup extra;
        mathx_require(mesh_value_axis_group(result, "domain", n, &extra) == MESH_RANGE,
                      "interval VJP contains additional coordinates");
    } else {
        mathx_expect_vector(ctx, result, expected, count, false);
    }
    mathx_report(route, scale, "expression_inputs", n, expression_reference, &input, expected, answer,
                 count * sizeof *answer, 0);
    mesh_value_release(result);
    mesh_value_release(third);
    mesh_value_release(point);
    mesh_value_release(program);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

static void monomial(MathxRat *row, size_t n, size_t output, int64_t coefficient,
                      size_t variable, int64_t exponent)
{
    for (size_t i = 0; i < 2 + 2 * n; ++i)
        row[i] = mathx_int(0);
    row[0] = mathx_int((int64_t)output);
    row[1] = mathx_int(coefficient);
    row[2 + variable] = mathx_int(exponent);
}

static void run_implicit(size_t scale)
{
    const size_t sizes[] = {2, 4, MAX_AXES};
    const size_t n = sizes[scale], width = 2 * n + 2;
    const MathxRoute *route = &routes[IMPLICIT];
    Problem input = {.operation = IMPLICIT, .size = n};
    MathxRat position[MAX_AXES], params[2 * MAX_AXES], terms[3 * MAX_AXES * (2 * MAX_AXES + 2)];
    size_t length = 0;
    for (size_t i = 0; i < n; ++i) {
        input.x[i] = (int64_t)(i % 3) + 1;
        input.direction[i] = (int64_t)(i % 3) - 1;
        position[i] = mathx_int(input.x[i]);
        params[i] = mathx_int(input.x[i] * input.x[i] + (i ? input.x[i - 1] : 0));
        params[n + i] = mathx_int(input.direction[i]);
        monomial(terms + length, n, i, 1, i, 2);
        length += width;
        if (i) {
            monomial(terms + length, n, i, 1, i - 1, 1);
            length += width;
        }
        monomial(terms + length, n, i, -1, n + i, 1);
        length += width;
    }
    MeshContext *ctx = mathx_context();
    MeshValue *model = mathx_vector(ctx, MESH_DOMAIN_Q, length, terms);
    MeshValue *point = mathx_vector(ctx, MESH_DOMAIN_Q, n, position);
    MeshValue *pair = mathx_vector(ctx, MESH_DOMAIN_Q, 2 * n, params);
    const MeshValue *args[] = {model, point, pair};
    const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 2}};
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, &degree, 1, args, 3, false);
    MathxRat expected[MAX_AXES], answer[MAX_AXES];
    implicit_reference(&input, expected);
    mathx_expect_vector(ctx, result, expected, n, false);
    mathx_report(route, scale, "implicit_state_dimension", n, implicit_reference, &input,
                 expected, answer, n * sizeof *answer, sizeof(MathxRat));
    mesh_value_release(result);
    mesh_value_release(pair);
    mesh_value_release(point);
    mesh_value_release(model);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t scale = 0; scale < sizeof mathx_scales / sizeof *mathx_scales; ++scale) {
        run_sensitivity(scale);
        for (Operation op = EVAL; op <= HVP; ++op)
            run_expression(op, scale);
        run_implicit(scale);
    }
    return 0;
}
