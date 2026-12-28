/* Compare exact vector and matrix operations with conventional dense loops. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mesh/mesh.h>
#include <mesh/formats/matrix.h>
#include <mesh/formats/vector.h>
#include "harness/timing.h"

enum { MAX_VECTOR = 27, MAX_MATRIX = 18, MAX_CELLS = MAX_MATRIX * MAX_MATRIX, MAX_RANK = 5 };
typedef enum { ENTRY, SUM, CONTRACT, APPLY, ADD, TRANSPOSE, COMPOSE, TRACE } Operation;
typedef enum { VECTOR, LOW_RANK, CSR } Format;

typedef struct {
    const char *pin;
    Operation op;
    Format format;
    MeshDomain domain;
} Route;

static const Route routes[] = {
    {"mesh.vector.entry.v1", ENTRY, VECTOR, MESH_DOMAIN_Z},
    {"mesh.vector.sum.v1", SUM, VECTOR, MESH_DOMAIN_Z},
    {"mesh.vector.contract.v1", CONTRACT, VECTOR, MESH_DOMAIN_Q},
    {"S20.low_rank.apply.v1", APPLY, LOW_RANK, MESH_DOMAIN_Z},
    {"S20.low_rank.add.v1", ADD, LOW_RANK, MESH_DOMAIN_Z},
    {"S20.low_rank.transpose.v1", TRANSPOSE, LOW_RANK, MESH_DOMAIN_Z},
    {"S20.low_rank.compose.v1", COMPOSE, LOW_RANK, MESH_DOMAIN_Z},
    {"S20.low_rank.trace.v1", TRACE, LOW_RANK, MESH_DOMAIN_Z},
    {"S21.csr.apply.v1", APPLY, CSR, MESH_DOMAIN_Z},
    {"S21.csr.add.v1", ADD, CSR, MESH_DOMAIN_Z},
    {"S21.csr.transpose.v1", TRANSPOSE, CSR, MESH_DOMAIN_Z},
    {"S21.csr.compose.v1", COMPOSE, CSR, MESH_DOMAIN_Z},
};

static const char *const operation_id[] = {
    "vector.entry", "function.sum", "function.contract", "linear.apply",
    "linear.add", "linear.transpose", "linear.compose", "linear.trace",
};

static const char *const methods[] = {
    "i64_array_index", "i64_array_sum", "i64_dot_product", "i64_dense_matrix_vector",
    "i64_dense_matrix_sum", "i64_dense_transpose", "i64_dense_matrix_product", "i64_dense_trace",
};

typedef struct {
    const char *label;
    size_t length, order, rank, bandwidth;
} Scale;

static const Scale scales[] = {
    {"small", 7, 4, 2, 1},
    {"medium", 15, 9, 3, 2},
    {"large", 27, 18, 5, 3},
};

typedef struct {
    size_t n, index;
    int64_t a[MAX_CELLS], b[MAX_CELLS];
    int64_t x[MAX_VECTOR], y[MAX_VECTOR];
} Operands;

typedef struct {
    size_t count;
    int64_t entries[MAX_CELLS];
} Answer;

static void check(MeshContext *ctx, MeshApiStatus status, const char *action)
{
    if (status != MESH_OK) {
        fprintf(stderr, "linear grid %s: %s (%s)\n", action, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
        exit(1);
    }
}

static void require(bool condition, const char *action)
{
    if (!condition) {
        fprintf(stderr, "linear grid %s\n", action);
        exit(1);
    }
}

static void number_inputs(const int64_t *values, size_t count, MeshNumberInput *input, uint32_t *magnitudes)
{
    for (size_t i = 0; i < count; ++i) {
        const int64_t value = values[i];
        magnitudes[i] = (uint32_t)(value < 0 ? -value : value);
        input[i] = (MeshNumberInput){.numerator = {
            value < 0 ? -1 : value > 0, value != 0, value ? &magnitudes[i] : NULL,
        }};
    }
}

static MeshValue *import_vector(MeshContext *ctx, MeshDomain domain, const int64_t *values, size_t count)
{
    MeshNumberInput numbers[MAX_VECTOR];
    uint32_t magnitudes[MAX_VECTOR];
    number_inputs(values, count, numbers, magnitudes);
    const MeshNumericVectorInput input = {domain, count, NULL, numbers};
    MeshValue *value = NULL;
    check(ctx, mesh_value_import(ctx, "vector.number@1", &input, sizeof input, &value), "import vector");
    return value;
}

static MeshValue *import_low_rank(MeshContext *ctx, const Scale *scale, size_t seed, int64_t *dense)
{
    const size_t n = scale->order, rank = scale->rank;
    int64_t u[MAX_MATRIX * MAX_RANK], v[MAX_MATRIX * MAX_RANK];
    for (size_t i = 0; i < n; ++i)
        for (size_t k = 0; k < rank; ++k) {
            u[i * rank + k] = (int64_t)((i * (k + 1) + 3 * k + seed) % 7) - 3;
            v[i * rank + k] = (int64_t)((i * (k + 2) + 2 * k + 2 * seed) % 9) - 4;
        }
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j)
            for (size_t k = 0; k < rank; ++k)
                dense[i * n + j] += u[i * rank + k] * v[j * rank + k];

    MeshNumberInput un[MAX_MATRIX * MAX_RANK], vn[MAX_MATRIX * MAX_RANK];
    uint32_t um[MAX_MATRIX * MAX_RANK], vm[MAX_MATRIX * MAX_RANK];
    number_inputs(u, n * rank, un, um);
    number_inputs(v, n * rank, vn, vm);
    const MeshLowRankInput input = {MESH_DOMAIN_Z, n, n, rank, un, vn, n * rank, n * rank};
    MeshValue *value = NULL;
    check(ctx, mesh_value_import(ctx, "linear.low_rank@1", &input, sizeof input, &value), "import low-rank matrix");
    return value;
}

static MeshValue *import_csr(MeshContext *ctx, const Scale *scale, size_t seed, int64_t *dense, size_t *nnz)
{
    const size_t n = scale->order;
    size_t offsets[MAX_MATRIX + 1] = {0}, columns[MAX_CELLS];
    int64_t stored[MAX_CELLS];
    *nnz = 0;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            if (j + scale->bandwidth < i || i + scale->bandwidth < j)
                continue;
            const size_t pattern = i * 3 + j * 2 + seed;
            const int64_t magnitude = (int64_t)(pattern % 7 + 1);
            dense[i * n + j] = (pattern % 2) ? -magnitude : magnitude;
            columns[*nnz] = j;
            stored[(*nnz)++] = dense[i * n + j];
        }
        offsets[i + 1] = *nnz;
    }
    MeshNumberInput entries[MAX_CELLS];
    uint32_t magnitudes[MAX_CELLS];
    number_inputs(stored, *nnz, entries, magnitudes);
    const MeshCsrInput input = {MESH_DOMAIN_Z, n, n, *nnz, offsets, columns, n + 1, *nnz, entries, *nnz};
    MeshValue *value = NULL;
    check(ctx, mesh_value_import(ctx, "linear.csr@1", &input, sizeof input, &value), "import CSR matrix");
    return value;
}

static bool binary(Operation op)
{
    return op == CONTRACT || op == APPLY || op == ADD || op == COMPOSE;
}

static bool matrix_result(Operation op)
{
    return op == ADD || op == TRANSPOSE || op == COMPOSE;
}

static void reference(const Operands *input, Operation op, Answer *out)
{
    const size_t n = input->n;
    out->count = matrix_result(op) ? n * n : op == APPLY ? n : 1;
    switch (op) {
    case ENTRY:
        out->entries[0] = input->x[input->index];
        break;
    case SUM:
    case CONTRACT:
    case TRACE: {
        int64_t total = 0;
        for (size_t i = 0; i < n; ++i) {
            if (op == CONTRACT)
                total += input->x[i] * input->y[i];
            else if (op == TRACE)
                total += input->a[i * n + i];
            else
                total += input->x[i];
        }
        out->entries[0] = total;
        break;
    }
    case APPLY:
        for (size_t i = 0; i < n; ++i) {
            int64_t total = 0;
            for (size_t k = 0; k < n; ++k)
                total += input->a[i * n + k] * input->x[k];
            out->entries[i] = total;
        }
        break;
    case ADD:
        for (size_t i = 0; i < n * n; ++i)
            out->entries[i] = input->a[i] + input->b[i];
        break;
    case TRANSPOSE:
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j)
                out->entries[i * n + j] = input->a[j * n + i];
        break;
    case COMPOSE:
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j) {
                int64_t total = 0;
                for (size_t k = 0; k < n; ++k)
                    total += input->a[i * n + k] * input->b[k * n + j];
                out->entries[i * n + j] = total;
            }
        break;
    }
}

static void check_vector(MeshContext *ctx, const MeshValue *result, const int64_t *expected, size_t count)
{
    MeshBlob blob = {0};
    check(ctx, mesh_value_export(ctx, result, "array/row-major-i64", NULL, 0, &blob), "export vector result");
    require(blob.size == count * sizeof *expected && !memcmp(blob.data, expected, blob.size),
            "vector values differ from dense result");
    mesh_blob_release(ctx, &blob);
    for (size_t i = 0; i < count; ++i) {
        MeshAxisGroup axis;
        check(ctx, mesh_value_axis_group(result, "domain", i, &axis), "describe result coordinates");
        require(axis.id_base == i && axis.count == 1, "vector coordinate mismatch");
    }
}

static void check_answer(MeshContext *ctx, const Route *route, const Operands *input, MeshValue *result,
                         const Answer *expected)
{
    const size_t n = input->n;
    MeshValueInfo info;
    check(ctx, mesh_value_describe(result, &info), route->pin);
    require(info.domain == route->domain && info.guarantee == MESH_PRECISION_EXACT, "result domain or precision");
    if (matrix_result(route->op)) {
        const char *format = route->format == LOW_RANK ? "linear.low_rank@1" : "linear.csr@1";
        require(!strcmp(info.format_id, format), "matrix result format mismatch");
        for (size_t j = 0; j < n; ++j) {
            int64_t basis[MAX_MATRIX] = {0}, column[MAX_MATRIX];
            basis[j] = 1;
            for (size_t i = 0; i < n; ++i)
                column[i] = expected->entries[i * n + j];
            MeshValue *point = import_vector(ctx, route->domain, basis, n), *observed = NULL;
            const MeshValue *args[] = {result, point};
            const MeshRequest apply = {"linear.apply", NULL, 0};
            check(ctx, mesh_call(ctx, &apply, args, 2, NULL, &observed), "apply matrix to dense basis");
            check_vector(ctx, observed, column, n);
            mesh_value_release(observed);
            mesh_value_release(point);
        }
    } else if (route->op == APPLY) {
        check_vector(ctx, result, expected->entries, n);
    } else {
        int64_t actual;
        check(ctx, mesh_value_get_i64(ctx, result, &actual), route->pin);
        require(actual == expected->entries[0], "scalar differs from dense result");
    }
}

static uint64_t time_batch(const Operands *input, Operation op, size_t batch, const Answer *expected,
                           BenchWindow *window)
{
    Answer answer = {0};
    const uint64_t start = bench_time_ns();
    for (size_t i = 0; i < batch; ++i) {
        reference(input, op, &answer);
        BENCH_KEEP(answer);
    }
    const uint64_t finish = bench_time_ns();
    require(finish >= start && answer.count == expected->count &&
            !memcmp(answer.entries, expected->entries, answer.count * sizeof *answer.entries),
            "unstable dense reference");
    if (window)
        *window = (BenchWindow){start, finish};
    return finish - start;
}

static void report(const Operands *input, const Route *route, const Scale *scale, const Answer *expected,
                   size_t left_nnz, size_t right_nnz)
{
    uint64_t elapsed[BENCH_TIMING_REPS];
    BenchWindow windows[BENCH_TIMING_REPS];
    size_t batch = 1;
    for (;;) {
        const size_t next = bench_timing_batch(batch, time_batch(input, route->op, batch, expected, NULL));
        if (next == batch)
            break;
        batch = next;
    }
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        elapsed[i] = time_batch(input, route->op, batch, expected, &windows[i]);
    grid_timing_windows(route->pin, windows);
    const char *axis = route->format == VECTOR ? "vector_length" : "matrix_order";
    Answer limited = {0};
    GRID_CAPACITY(route->pin, scale->label, sizeof expected->count + expected->count * sizeof *expected->entries,
                  reference(input, route->op, &limited); BENCH_KEEP(limited));
    printf("mesh_reference {\"pin\":\"%s\",\"scale\":\"%s\",\"axis\":\"%s\",\"size\":%zu,"
           "\"method\":\"%s\",\"scope\":\"decoded dense operands to mathematical result\",\"reference_bytes\":%zu,\"elapsed_ns\":[",
           route->pin, scale->label, axis, input->n, methods[route->op],
           sizeof expected->count + expected->count * sizeof *expected->entries);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%" PRIu64, i ? "," : "", elapsed[i]);
    fputs("],\"iterations\":[", stdout);
    for (size_t i = 0; i < BENCH_TIMING_REPS; ++i)
        printf("%s%zu", i ? "," : "", batch);
    printf("],\"rank\":%zu,\"left_nnz\":%zu,\"right_nnz\":%zu,\"checked_entries\":%zu}\n",
           route->format == LOW_RANK ? scale->rank : 0, left_nnz, right_nnz, expected->count);
}

static void run(const Route *route, const Scale *scale)
{
    const bool vector = route->format == VECTOR;
    Operands input = {.n = vector ? scale->length : scale->order};
    input.index = input.n * 2 / 3;
    for (size_t i = 0; i < input.n; ++i) {
        input.x[i] = (int64_t)((5 * i + 2) % 11) - 5;
        input.y[i] = (int64_t)((3 * i + 1) % 7) - 3;
    }
    Answer expected = {0};
    size_t left_nnz = 0, right_nnz = 0;
    MeshContext *ctx = NULL;
    MeshValue *left = NULL, *right = NULL, *result = NULL;
    MeshConfig config = mesh_config_default();
    /* Checking a whole matrix invokes one untimed application per column.
     * CSR composition and application each carry conservative width bounds. */
    config.budget.work_units = SIZE_MAX;
    config.budget.max_coefficient_bits = SIZE_MAX;
    check(ctx, mesh_context_create(&config, &ctx), "create context");
    if (vector)
        left = import_vector(ctx, route->domain, input.x, input.n);
    else if (route->format == LOW_RANK)
        left = import_low_rank(ctx, scale, 1, input.a);
    else
        left = import_csr(ctx, scale, 1, input.a, &left_nnz);

    if (route->op == APPLY)
        right = import_vector(ctx, route->domain, input.x, input.n);
    else if (route->op == CONTRACT)
        right = import_vector(ctx, route->domain, input.y, input.n);
    else if (binary(route->op) && route->format == LOW_RANK)
        right = import_low_rank(ctx, scale, 4, input.b);
    else if (binary(route->op))
        right = import_csr(ctx, scale, 4, input.b, &right_nnz);

    reference(&input, route->op, &expected);
    MeshPolicy policy = mesh_policy_default();
    if (route->op == SUM || route->op == CONTRACT) {
        policy.allow_dense = true;
        policy.compact_only = false;
    }
    const MeshAttr index = {"index", MESH_ATTR_U64, {.u64 = input.index}};
    const MeshRequest request = {operation_id[route->op], route->op == ENTRY ? &index : NULL, route->op == ENTRY};
    const MeshValue *args[] = {left, right};
#ifdef MESH_BENCH_PROBE
    mesh_bench_variant(scale->label);
#endif
    check(ctx, mesh_call_specialist(ctx, route->pin, &request, args, binary(route->op) ? 2 : 1, &policy, &result),
          route->pin);
    check_answer(ctx, route, &input, result, &expected);
    report(&input, route, scale, &expected, left_nnz, right_nnz);
    mesh_value_release(result);
    mesh_value_release(right);
    mesh_value_release(left);
    check(ctx, mesh_context_destroy(ctx), "destroy context");
}

int main(void)
{
    for (size_t i = 0; i < sizeof routes / sizeof *routes; ++i)
        for (size_t j = 0; j < sizeof scales / sizeof *scales; ++j)
            run(&routes[i], &scales[j]);
    return 0;
}
