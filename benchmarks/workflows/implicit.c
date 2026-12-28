#include "workflow.h"

enum { MAX_STATES = 4 };
typedef WfFraction Matrix[MAX_STATES][MAX_STATES];
typedef WfFraction Vector[MAX_STATES];

static const MeshAttr degree = {"degree", MESH_ATTR_U64, {.u64 = 2}};
static const WfFraction zero = {0, 1}, one = {1, 1}, two = {2, 1};

static WfFraction add(WfFraction a, WfFraction b)
{
    return wf_fraction(a.num * b.den + b.num * a.den, a.den * b.den);
}

static WfFraction sub(WfFraction a, WfFraction b)
{
    return add(a, (WfFraction){-b.num, b.den});
}

static WfFraction mul(WfFraction a, WfFraction b)
{
    return wf_fraction(a.num * b.num, a.den * b.den);
}

static WfFraction div_by(WfFraction a, WfFraction b)
{
    return wf_fraction(a.num * b.den, a.den * b.num);
}

static WfFraction absolute(WfFraction a)
{
    return (WfFraction){a.num < 0 ? -a.num : a.num, a.den};
}

static bool less(WfFraction a, WfFraction b)
{
    return a.num * b.den < b.num * a.den;
}

/* Ordinary forward elimination with partial pivoting and back substitution.
 * Small exact rationals suffice for this bounded quadratic fixture. */
static void eliminate(size_t n, Matrix jacobian, Vector rhs, WfFraction *answer)
{
    for (size_t i = 0; i < n; ++i) {
        size_t pivot = i;
        for (size_t k = i + 1; k < n; ++k)
            if (less(absolute(jacobian[pivot][i]), absolute(jacobian[k][i])))
                pivot = k;
        for (size_t j = i; j < n; ++j) {
            const WfFraction temporary = jacobian[i][j];
            jacobian[i][j] = jacobian[pivot][j];
            jacobian[pivot][j] = temporary;
        }
        const WfFraction temporary = rhs[i];
        rhs[i] = rhs[pivot];
        rhs[pivot] = temporary;
        for (size_t k = i + 1; k < n; ++k) {
            const WfFraction multiplier = div_by(jacobian[k][i], jacobian[i][i]);
            for (size_t j = i + 1; j < n; ++j)
                jacobian[k][j] = sub(jacobian[k][j], mul(multiplier, jacobian[i][j]));
            rhs[k] = sub(rhs[k], mul(multiplier, rhs[i]));
        }
    }
    for (size_t i = n; i-- > 0;) {
        WfFraction sum = rhs[i];
        for (size_t j = i + 1; j < n; ++j)
            sum = sub(sum, mul(jacobian[i][j], answer[j]));
        answer[i] = div_by(sum, jacobian[i][i]);
    }
}

/* Interval Jacobian certificate for T(x) = x - M F(x), followed by a
 * dense exact solve at the certified midpoint. Both production stages
 * receive the same polynomial coefficients, directions and box. */
static void conventional(const WfCase *job, WfReferenceSetup setup, size_t dataset, WfResult out)
{
    (void)setup;
    const size_t n = job->scale, state_stride = n + 2, parameter_stride = 2 * n + 2;
    const WfInput *input = job->inputs[dataset];
    const WfFraction *system = input[0].entries, *box = input[1].entries,
                     *parameterized = input[2].entries, *parameters = input[3].entries;
    const WfFraction *matrix = box + 2 * n;
    Matrix jacobian;
    Vector radius, rhs;
    for (size_t i = 0; i < n; ++i) {
        out[0][i] = div_by(add(box[2 * i], box[2 * i + 1]), two);
        radius[i] = div_by(sub(box[2 * i + 1], box[2 * i]), two);
        for (size_t j = 0; j < n; ++j)
            jacobian[i][j] = zero;
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n, row = 3 * i;
        const WfFraction c = system[(row + 1) * state_stride + 1];
        const WfFraction square = mul(out[0][i], out[0][i]);
        const WfFraction f = add(add(square, mul(c, out[0][j])),
                                 system[(row + 2) * state_stride + 1]);
        const WfFraction f_parameter = add(add(square, mul(c, out[0][j])),
                                           mul(parameterized[(row + 2) * parameter_stride + 1],
                                               parameters[i]));
        wf_require(!f.num && !f_parameter.num, "reference midpoint has nonzero residual");
        jacobian[i][i] = mul(two, out[0][i]);
        jacobian[i][j] = c;
        rhs[i] = parameters[n + i];
    }
    for (size_t i = 0; i < n; ++i) {
        WfFraction norm = zero, spread = zero;
        for (size_t j = 0; j < n; ++j) {
            WfFraction center = i == j ? one : zero;
            for (size_t k = 0; k < n; ++k)
                center = sub(center, mul(matrix[i * n + k], jacobian[k][j]));
            const WfFraction variation = mul(absolute(matrix[i * n + j]), mul(two, radius[j]));
            const WfFraction limit = add(absolute(center), variation);
            norm = add(norm, limit);
            spread = add(spread, mul(limit, radius[j]));
        }
        wf_require(less(norm, one) && !less(radius[i], spread), "reference certificate failed");
        out[2][2 * i] = sub(out[0][i], spread);
        out[2][2 * i + 1] = add(out[0][i], spread);
    }
    eliminate(n, jacobian, rhs, out[1]);
}

static void clear(WfFraction *v, size_t length)
{
    for (size_t i = 0; i < length; ++i)
        v[i] = zero;
}

static void term(WfFraction *row, size_t eqn, int64_t coefficient, size_t variable, int64_t power)
{
    row[0] = (WfFraction){(int64_t)eqn, 1};
    row[1] = (WfFraction){coefficient, 1};
    row[2 + variable] = (WfFraction){power, 1};
}

static void implicit_case(size_t n)
{
    WfFraction system[WF_DATASETS + 1][3 * MAX_STATES * (MAX_STATES + 2)],
        parameterized[WF_DATASETS + 1][3 * MAX_STATES * (2 * MAX_STATES + 2)],
        box[WF_DATASETS + 1][MAX_STATES * (MAX_STATES + 2)],
        parameters[WF_DATASETS + 1][2 * MAX_STATES];
    WfCase job = {
        .name = "certified-sensitivity", .scale = n,
        .fixture_bytes = sizeof job + sizeof system + sizeof parameterized + sizeof box + sizeof parameters,
        .reference_scratch_bytes = sizeof(Matrix) + 2 * sizeof(Vector),
        .input_count = 4, .stage_count = 3, .output_count = 3, .fail_stage = 1,
        .outputs = {4, 5, 6}, .lengths = {n, n, 2 * n},
        .stages = {
            {"S97.contraction.point.v1", {"contraction.point", &degree, 1}, 2, {0, 1}},
            {"S87.implicit.directional.v1", {"implicit.directional", &degree, 1}, 3, {2, 4, 3}},
            {"S97.contraction.enclose.v1", {"contraction.enclose", &degree, 1}, 2, {0, 1}}
        },
        .reference_run = conventional
    };

    const size_t state_stride = n + 2, parameter_stride = 2 * n + 2;
    for (size_t data = 0; data <= WF_BAD_DATASET; ++data) {
        const size_t variant = data == WF_BAD_DATASET ? 0 : data;
        int64_t center[MAX_STATES], tangent[MAX_STATES];
        clear(system[data], 3 * n * state_stride);
        clear(parameterized[data], 3 * n * parameter_stride);
        clear(box[data], n * state_stride);
        for (size_t i = 0; i < n; ++i) {
            const int64_t sign = variant == 1 || (variant == 2 && i % 2 == 0) ? -1 : 1;
            center[i] = sign * (2 + (int64_t)((i + variant + 1) % 2));
            tangent[i] = sign * (1 + (int64_t)((2 * i + (variant == 1)) % 3));
        }
        for (size_t i = 0; i < n; ++i) {
            const size_t next = (i + 1) % n;
            const int64_t r = center[i], c = variant == 1 || i % 2 ? -1 : 1;
            const int64_t theta = r * r + c * center[next];
            WfFraction *a = system[data] + 3 * i * state_stride;
            WfFraction *b = parameterized[data] + 3 * i * parameter_stride;
            term(a, i, 1, i, 2);
            term(a + state_stride, i, c, next, 1);
            term(a + 2 * state_stride, i, -theta, i, 0);
            term(b, i, 1, i, 2);
            term(b + parameter_stride, i, c, next, 1);
            term(b + 2 * parameter_stride, i, -1, n + i, 1);
            box[data][2 * i] = (WfFraction){4 * r - 1, 4};
            box[data][2 * i + 1] = (WfFraction){4 * r + 1, 4};
            box[data][2 * n + n * i + i] = wf_fraction(1, 2 * r);
            parameters[data][i] = (WfFraction){theta - (data == WF_BAD_DATASET && i == 0), 1};
            parameters[data][n + i] = wf_fraction(2 * r * tangent[i] + c * tangent[next], 3);
        }
        job.inputs[data][0] = (WfInput){system[data], 3 * n * state_stride};
        job.inputs[data][1] = (WfInput){box[data], n * state_stride};
        job.inputs[data][2] = (WfInput){parameterized[data], 3 * n * parameter_stride};
        job.inputs[data][3] = (WfInput){parameters[data], 2 * n};
    }
    wf_measure(&job);
}

void wf_implicit(void)
{
    for (size_t n = 2; n <= MAX_STATES; ++n)
        implicit_case(n);
}
