/* Compare interval boxes and certified calculations with small exact models. */
#include <mesh/formats/bounds.h>
#include "mathx.h"

typedef enum { INTERSECT, DOT, AFFINE, ENDPOINT, EMPTY, CHEBYSHEV, QUADRATURE,
               CONTRACTION, POINT, TAYLOR } Operation;
static const MathxRoute routes[] = {
    [INTERSECT] = {"S43.box.intersect.v1", "bounds.intersect", "i64_pairwise_interval_intersection"},
    [DOT] = {"S43.box.dot.v1", "bounds.dot", "i64_exhaustive_vertex_pair_dot"},
    [AFFINE] = {"S43.box.affine.v1", "bounds.affine", "i64_exhaustive_affine_vertices"},
    [ENDPOINT] = {"S43.box.endpoint.v1", "bounds.endpoint", "i64_box_endpoint_index"},
    [EMPTY] = {"S43.box.empty.v1", "bounds.is_empty", "i64_scan_for_inverted_interval"},
    [CHEBYSHEV] = {"S84.chebyshev.evaluate.v1", "chebyshev.evaluate", "rational_forward_chebyshev_sum"},
    [QUADRATURE] = {"S96.quadrature.integrate.v1", "quadrature.integrate", "i64_tensor_simpson_rule"},
    [CONTRACTION] = {"S97.contraction.enclose.v1", "contraction.enclose", "rational_scalar_image_lipschitz_bounds"},
    [POINT] = {"S97.contraction.point.v1", "contraction.point", "i64_triangular_substitution"},
    [TAYLOR] = {"S98.taylor.advance.v1", "taylor.advance", "rational_closed_form_flow"},
};

enum { MAX_AXES = 6, MAX_COEFFS = 10, AFFINE_ROWS = 3, QUAD_TERMS = 2, MAX_FACTORS = 2 * QUAD_TERMS * MAX_AXES };

typedef struct {
    Operation operation;
    size_t size;
    int64_t a[MAX_AXES][2], b[MAX_AXES][2], coefficient[AFFINE_ROWS][MAX_AXES], bias[AFFINE_ROWS];
} BoxProblem;

static void box_reference(const void *problem, void *answer)
{
    const BoxProblem *input = problem;
    int64_t *out = answer;
    const size_t n = input->size;
    switch (input->operation) {
    case INTERSECT:
        for (size_t i = 0; i < n; ++i) {
            out[2 * i] = input->a[i][0] > input->b[i][0] ? input->a[i][0] : input->b[i][0];
            out[2 * i + 1] = input->a[i][1] < input->b[i][1] ? input->a[i][1] : input->b[i][1];
        }
        break;
    case DOT:
    case AFFINE: {
        const bool dot = input->operation == DOT;
        const size_t rows = dot ? 1 : AFFINE_ROWS, corners = (size_t)1 << (dot ? 2 * n : n);
        for (size_t row = 0; row < rows; ++row) {
            out[2 * row] = INT64_MAX;
            out[2 * row + 1] = INT64_MIN;
            for (size_t choice = 0; choice < corners; ++choice) {
                int64_t value = dot ? 0 : input->bias[row];
                for (size_t j = 0; j < n; ++j) {
                    const int64_t x = input->a[j][(choice >> j) & 1];
                    const int64_t y = dot ? input->b[j][(choice >> (j + n)) & 1] : input->coefficient[row][j];
                    value += x * y;
                }
                if (value < out[2 * row])
                    out[2 * row] = value;
                if (value > out[2 * row + 1])
                    out[2 * row + 1] = value;
            }
        }
        break;
    }
    case ENDPOINT:
        out[0] = input->a[n - 1][1];
        break;
    case EMPTY:
        out[0] = 0;
        for (size_t i = 0; i < n; ++i)
            out[0] |= input->a[i][0] > input->a[i][1];
        break;
    default:
        mathx_require(false, "invalid box reference operation");
    }
}

static MeshValue *make_box(MeshContext *ctx, size_t n, int64_t endpoints[][2])
{
    MeshNumberInput low[MAX_AXES], high[MAX_AXES];
    MathxLimbs limbs[2 * MAX_AXES];
    for (size_t i = 0; i < n; ++i) {
        low[i] = mathx_number(mathx_int(endpoints[i][0]), &limbs[2 * i]);
        high[i] = mathx_number(mathx_int(endpoints[i][1]), &limbs[2 * i + 1]);
    }
    const MeshBoxInput box = {MESH_DOMAIN_Q, n, low, high};
    return mathx_import(ctx, "bounds.box@1", &box, sizeof box);
}

static MeshValue *make_affine(MeshContext *ctx, const BoxProblem *data)
{
    MeshNumberInput coefficients[AFFINE_ROWS * MAX_AXES], biases[AFFINE_ROWS];
    MathxLimbs limbs[AFFINE_ROWS * (MAX_AXES + 1)];
    const size_t n = data->size;
    for (size_t i = 0; i < AFFINE_ROWS; ++i) {
        for (size_t j = 0; j < n; ++j) {
            const size_t k = i * n + j;
            coefficients[k] = mathx_number(mathx_int(data->coefficient[i][j]), &limbs[k]);
        }
        biases[i] = mathx_number(mathx_int(data->bias[i]), &limbs[AFFINE_ROWS * n + i]);
    }
    const MeshAffineBoundsInput map = {MESH_DOMAIN_Q, AFFINE_ROWS, n, coefficients, biases, AFFINE_ROWS * n, AFFINE_ROWS};
    return mathx_import(ctx, "bounds.affine_map@1", &map, sizeof map);
}

static void check_box(MeshContext *ctx, MeshValue *result, const int64_t *expected, size_t n)
{
    const MeshValue *args[] = {result};
    MeshValue *empty = mathx_call(ctx, NULL, "bounds.is_empty", NULL, 0, args, 1, false);
    int64_t flag = 1;
    mathx_check(ctx, mesh_value_get_i64(ctx, empty, &flag), "read box emptiness");
    mathx_require(flag == 0, "reference box is nonempty");
    mesh_value_release(empty);
    for (size_t i = 0; i < n; ++i) {
        for (size_t upper = 0; upper < 2; ++upper) {
            const MeshAttr attrs[] = {{"axis", MESH_ATTR_U64, {.u64 = i}}, {"upper", MESH_ATTR_BOOL, {.boolean = upper != 0}}};
            MeshValue *value = mathx_call(ctx, NULL, "bounds.endpoint", attrs, 2, args, 1, false);
            mathx_expect_rat(ctx, value, mathx_int(expected[2 * i + upper]));
            mesh_value_release(value);
        }
    }
}

static void run_box(Operation op, size_t scale)
{
    if (!grid_selected_case(routes[op].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t sizes[] = {2, 4, MAX_AXES};
    const size_t n = sizes[scale];
    const MathxRoute *route = &routes[op];
    BoxProblem input = {.operation = op, .size = n};
    for (size_t i = 0; i < n; ++i) {
        input.a[i][0] = (int64_t)(i % 4) - 3;
        input.a[i][1] = (int64_t)(i % 5) + 2;
        input.b[i][0] = (int64_t)(i % 3) - 2;
        input.b[i][1] = (int64_t)(i % 5) + 1;
        for (size_t j = 0; j < AFFINE_ROWS; ++j)
            input.coefficient[j][i] = (int64_t)((5 * i + 2 * j) % 7) - 3;
    }
    for (size_t j = 0; j < AFFINE_ROWS; ++j)
        input.bias[j] = (int64_t)j - 1;
    MeshContext *ctx = mathx_context();
    MeshValue *left = make_box(ctx, n, input.a), *right = NULL;
    if (op == INTERSECT || op == DOT)
        right = make_box(ctx, n, input.b);
    if (op == AFFINE)
        right = make_affine(ctx, &input);
    const MeshValue *args[] = {op == AFFINE ? right : left, op == AFFINE ? left : right};
    const MeshAttr attrs[] = {{"axis", MESH_ATTR_U64, {.u64 = n - 1}}, {"upper", MESH_ATTR_BOOL, {.boolean = true}}};
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, attrs, op == ENDPOINT ? 2 : 0,
                                   args, right ? 2 : 1, false);
    int64_t expected[2 * MAX_AXES], answer[2 * MAX_AXES];
    box_reference(&input, expected);
    const size_t rows = op == INTERSECT ? n : op == DOT ? 1 : AFFINE_ROWS;
    const bool box = op != ENDPOINT && op != EMPTY;
    if (box) {
        check_box(ctx, result, expected, rows);
    } else {
        int64_t got;
        mathx_check(ctx, mesh_value_get_i64(ctx, result, &got), route->pin);
        mathx_require(got == expected[0], "box scalar differs");
    }
    mathx_report(route, scale, "box_dimension", n, box_reference, &input, expected, answer,
                 (box ? 2 * rows : 1) * sizeof *answer, op == AFFINE || op == DOT ? sizeof(int64_t) : 0);
    mesh_value_release(result);
    mesh_value_release(right);
    mesh_value_release(left);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    size_t size;
    MathxRat point, coefficient[MAX_COEFFS], error[MAX_COEFFS];
} ChebProblem;

static void cheb_reference(const void *problem, void *answer)
{
    const ChebProblem *input = problem;
    MathxRat *out = answer;
    const MathxRat twice = mathx_mul(mathx_int(2), input->point);
    MathxRat previous = mathx_int(1), current = input->point;
    MathxRat value = input->coefficient[0], radius = input->error[0];
    for (size_t i = 1; i < input->size; ++i) {
        value = mathx_add(value, mathx_mul(input->coefficient[i], current));
        radius = mathx_add(radius, input->error[i]);
        const MathxRat next = mathx_add(mathx_mul(twice, current), mathx_neg(previous));
        previous = current;
        current = next;
    }
    radius = mathx_add(radius, mathx_rat(1, INT64_C(1) << (input->size - 1)));
    out[0] = mathx_add(value, mathx_neg(radius));
    out[1] = mathx_add(value, radius);
}

static bool rat_le(MathxRat a, MathxRat b)
{
    return a.numerator * b.denominator <= b.numerator * a.denominator;
}

static void run_cheb(size_t scale)
{
    if (!grid_selected_case(routes[CHEBYSHEV].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t sizes[] = {3, 6, MAX_COEFFS};
    const size_t n = sizes[scale];
    ChebProblem input = {.size = n, .point = {1, 4}};
    MathxRat cells[4 + 2 * MAX_COEFFS] = {{-1, 1}, {1, 1}, {1, 1}, {-1, 2}};
    for (size_t i = 0; i < n; ++i) {
        input.error[i] = i == n / 2 ? mathx_rat(1, 8) : mathx_int(0);
        input.coefficient[i] = mathx_add(mathx_rat(i % 2 ? -1 : 1, INT64_C(1) << i), input.error[i]);
        cells[4 + 2 * i] = input.coefficient[i];
        cells[5 + 2 * i] = input.error[i];
    }
    MeshContext *ctx = mathx_context();
    MeshValue *model = mathx_vector(ctx, MESH_DOMAIN_Q, 4 + 2 * n, cells);
    MeshValue *point = mathx_vector(ctx, MESH_DOMAIN_Q, 1, &input.point);
    const MeshValue *args[] = {model, point};
    const MathxRoute *route = &routes[CHEBYSHEV];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, NULL, 0, args, 2, false);
    MathxRat expected[2], answer[2];
    cheb_reference(&input, expected);
    /* The infinite geometric Chebyshev series at 1/4 has value 3/4. */
    mathx_require(rat_le(expected[0], mathx_rat(3, 4)) && rat_le(mathx_rat(3, 4), expected[1]),
                  "Chebyshev bounds miss generating function");
    mathx_expect_vector(ctx, result, expected, 2, false);
    mathx_report(route, scale, "chebyshev_coefficients", n, cheb_reference, &input, expected, answer,
                 sizeof answer, 6 * sizeof(MathxRat));
    mesh_value_release(result);
    mesh_value_release(point);
    mesh_value_release(model);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    size_t dimensions;
    int64_t coefficients[MAX_FACTORS][3], widths[MAX_AXES];
} QuadProblem;

static void quad_reference(const void *problem, void *answer)
{
    const QuadProblem *input = problem;
    const size_t n = input->dimensions;
    int64_t volume = 1, denominator = 1, total = 0;
    size_t corners = 1;
    for (size_t i = 0; i < n; ++i) {
        corners *= 3;
        denominator *= 6;
        volume *= input->widths[i];
    }
    for (size_t corner = 0; corner < corners; ++corner) {
        for (size_t term = 0; term < QUAD_TERMS; ++term) {
            size_t index = corner;
            int64_t weighted = 1;
            for (size_t axis = 0; axis < n; ++axis) {
                const int64_t t = (int64_t)(index % 3) - 1;
                const int64_t *c = input->coefficients[term * n + axis];
                weighted *= (t ? 1 : 4) * (c[0] + c[1] * t + c[2] * (2 * t * t - 1));
                index /= 3;
            }
            total += weighted;
        }
    }
    MathxRat *out = answer;
    out[0] = out[1] = mathx_rat(total * volume, denominator);
}

static void run_quad(size_t scale)
{
    if (!grid_selected_case(routes[QUADRATURE].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t n = scale + 1, factors = QUAD_TERMS * n;
    QuadProblem input = {.dimensions = n};
    MathxRat headers[4 * MAX_FACTORS], coefficients[6 * MAX_FACTORS];
    for (size_t i = 0; i < n; ++i)
        input.widths[i] = (int64_t)i + 2;
    for (size_t j = 0; j < factors; ++j) {
        const int64_t origin = (int64_t)(j % n) - 3;
        headers[4 * j] = mathx_int(origin);
        headers[4 * j + 1] = mathx_int(origin + input.widths[j % n]);
        headers[4 * j + 2] = headers[4 * j + 3] = mathx_int(0);
        for (size_t i = 0; i < 3; ++i) {
            input.coefficients[j][i] = (int64_t)((4 * j + 3 * i + 1) % 9) - 4;
            coefficients[6 * j + 2 * i] = mathx_int(input.coefficients[j][i]);
            coefficients[6 * j + 2 * i + 1] = mathx_int(0);
        }
    }
    MeshContext *ctx = mathx_context();
    MeshValue *box = mathx_vector(ctx, MESH_DOMAIN_Q, 4 * factors, headers);
    MeshValue *model = mathx_vector(ctx, MESH_DOMAIN_Q, 6 * factors, coefficients);
    const MeshValue *args[] = {box, model};
    const MeshAttr attrs = {"dimensions", MESH_ATTR_U64, {.u64 = n}};
    const MathxRoute *route = &routes[QUADRATURE];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, &attrs, 1, args, 2, false);
    MathxRat expected[2], answer[2];
    quad_reference(&input, expected);
    mathx_expect_vector(ctx, result, expected, 2, false);
    mathx_report(route, scale, "quadrature_dimensions", n, quad_reference, &input, expected, answer,
                 sizeof answer, 4 * sizeof(int64_t));
    mesh_value_release(result);
    mesh_value_release(model);
    mesh_value_release(box);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

typedef struct {
    size_t size;
    bool point;
    int64_t center[MAX_AXES], rhs[MAX_AXES];
} RootProblem;

static void root_reference(const void *problem, void *answer)
{
    const RootProblem *input = problem;
    MathxRat *out = answer;
    const size_t n = input->size;
    if (input->point) {
        int64_t previous = 0;
        for (size_t i = 0; i < n; ++i) {
            previous = input->rhs[i] - previous;
            out[i] = mathx_int(previous);
        }
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        const int64_t c = input->center[i];
        /* F(z) = z^2 - (c-1/4)^2, box c +/- 1/2, inverse 1/(2c).
         * The fixed-point map at c shifts by 1/4-1/(32c).
         * Its Lipschitz constant on the box is 1/(2c). */
        const MathxRat image = mathx_rat(32 * c * c - 8 * c + 1, 32 * c);
        const MathxRat reach = mathx_rat(1, 4 * c);
        out[2 * i] = mathx_add(image, mathx_neg(reach));
        out[2 * i + 1] = mathx_add(image, reach);
    }
}

static void append_term(MathxRat *terms, size_t *length, size_t n, size_t equation,
                        MathxRat coefficient, size_t variable, int64_t exponent)
{
    MathxRat *term = terms + *length;
    term[0] = mathx_int((int64_t)equation);
    term[1] = coefficient;
    for (size_t i = 0; i < n; ++i)
        term[2 + i] = mathx_int(i == variable ? exponent : 0);
    *length += n + 2;
}

static void run_root(Operation operation, size_t scale)
{
    if (!grid_selected_case(routes[operation].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t n = scale + 2;
    RootProblem input = {.size = n, .point = operation == POINT};
    MathxRat terms[3 * MAX_AXES * (MAX_AXES + 2)], box[MAX_AXES * (MAX_AXES + 2)];
    size_t length = 0;
    for (size_t i = 0; i < n; ++i) {
        const int64_t c = 2 + (int64_t)i;
        input.center[i] = c;
        input.rhs[i] = c + (i ? c - 1 : 0);
        box[2 * i] = mathx_rat(2 * c - 1, 2);
        box[2 * i + 1] = mathx_rat(2 * c + 1, 2);
        for (size_t j = 0; j < n; ++j)
            box[2 * n + i * n + j] = input.point ? mathx_int(j > i ? 0 : (i - j) % 2 ? -1 : 1)
                                                  : mathx_rat(i == j, 2 * c);
        append_term(terms, &length, n, i, mathx_int(1), i, input.point ? 1 : 2);
        if (input.point && i)
            append_term(terms, &length, n, i, mathx_int(1), i - 1, 1);
        const int64_t four_root = 4 * c - 1;
        const MathxRat constant = input.point ? mathx_int(-input.rhs[i]) : mathx_rat(-four_root * four_root, 16);
        append_term(terms, &length, n, i, constant, 0, 0);
    }
    MeshContext *ctx = mathx_context();
    MeshValue *model = mathx_vector(ctx, MESH_DOMAIN_Q, length, terms);
    MeshValue *certificate = mathx_vector(ctx, MESH_DOMAIN_Q, n * (2 + n), box);
    const MeshValue *args[] = {model, certificate};
    const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 2}};
    const MathxRoute *route = &routes[operation];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, &degree, 1, args, 2, false);
    MathxRat expected[2 * MAX_AXES], answer[2 * MAX_AXES];
    root_reference(&input, expected);
    if (!input.point)
        for (size_t i = 0; i < n; ++i) {
            const MathxRat root = mathx_rat(4 * input.center[i] - 1, 4);
            mathx_require(rat_le(expected[2 * i], root) && rat_le(root, expected[2 * i + 1]),
                          "contraction bounds miss the root");
        }
    const size_t count = input.point ? n : 2 * n;
    mathx_expect_vector(ctx, result, expected, count, false);
    mathx_report(route, scale, "root_dimension", n, root_reference, &input, expected, answer,
                 count * sizeof *answer, input.point ? sizeof(int64_t) : 2 * sizeof(MathxRat));
    mesh_value_release(result);
    mesh_value_release(certificate);
    mesh_value_release(model);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

static void taylor_reference(const void *problem, void *answer)
{
    const size_t steps = *(const size_t *)problem;
    MathxRat *out = answer;
    const MathxRat t = mathx_rat((int64_t)steps, 16);
    /* x'=1, y'=x^2, with x(0)=y(0)=0. */
    out[0] = out[1] = t;
    out[2] = out[3] = mathx_div(mathx_pow(t, 3), mathx_int(3));
}

static void run_taylor(size_t scale)
{
    if (!grid_selected_case(routes[TAYLOR].pin, mathx_scales[scale])) return;
    grid_variant(mathx_scales[scale]);
    const size_t steps = (size_t[]){2, 5, 9}[scale];
    const MathxRat initial[] = {{1, 16}, {0, 1}, {0, 1}, {0, 1}, {2, 1}};
    const MathxRat field[] = {{1, 1}, {1, 1}, {0, 1}, {2, 1},
                              {1, 1}, {1, 1}, {1, 1}, {0, 1}};
    MeshContext *ctx = mathx_context();
    MeshValue *state = mathx_vector(ctx, MESH_DOMAIN_Q, sizeof initial / sizeof *initial, initial);
    MeshValue *model = mathx_vector(ctx, MESH_DOMAIN_Q, sizeof field / sizeof *field, field);
    const MeshValue *args[] = {state, model};
    const MeshAttr attrs = {"steps", MESH_ATTR_U64, {.u64 = steps}};
    const MathxRoute *route = &routes[TAYLOR];
    mathx_variant(scale);
    MeshValue *result = mathx_call(ctx, route->pin, route->operation, &attrs, 1, args, 2, false);
    MathxRat expected[4], answer[4];
    taylor_reference(&steps, expected);
    mathx_expect_vector(ctx, result, expected, 4, false);
    mathx_report(route, scale, "taylor_steps", steps, taylor_reference, &steps, expected, answer,
                 sizeof answer, sizeof(MathxRat));
    mesh_value_release(result);
    mesh_value_release(model);
    mesh_value_release(state);
    mathx_check(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t scale = 0; scale < sizeof mathx_scales / sizeof *mathx_scales; ++scale) {
        for (Operation op = INTERSECT; op <= EMPTY; ++op)
            run_box(op, scale);
        run_cheb(scale);
        run_quad(scale);
        run_root(CONTRACTION, scale);
        run_root(POINT, scale);
        run_taylor(scale);
    }
    return 0;
}
