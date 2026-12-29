#include <mesh/mesh.h>
static bool use_family;
static MeshApiStatus reference_call(MeshContext *, const char *, const char *, const MeshRequest *,
                                   const MeshValue *const *, size_t, const MeshPolicy *, MeshValue **);
#define MESH_REGISTRY_REFERENCE_CALL reference_call

/* Compile the same C helpers published in the offline specialist registry. */
#include "mesh_registry_examples.c"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NUMBER(x) ((MeshNumberInput){.numerator = {1, 1, &(x)}})

typedef void (*Fixture)(MeshContext *);
typedef struct {
    const char *id, *pin;
    Fixture run;
} CorpusCase;

enum { REFERENCE_OPERANDS = 4 };
typedef struct {
    const char *specialist, *pin;
    size_t arity;
    MeshDomain inputs[REFERENCE_OPERANDS], output;
} ReferenceReceipt;

static ReferenceReceipt *references;
static size_t capacity;
static size_t reference_count;
static const CorpusCase *active_case;
static bool reference_succeeded;

static void report_reference_status(const char *specialist, const char *pin, const MeshRequest *request,
                                    const char *mode, const char *expected, MeshApiStatus status)
{
    fprintf(stderr, "%s %s %s (%s): expected %s, got %s\n",
            specialist, pin, request->operation_id, mode, expected, mesh_status_string(status));
}

/* Exercise the public refusal contract on a valid fixture. Neither a bad
 * argument count nor a foreign context may replace the caller's result. */
static void check_refusals(MeshContext *ctx, const char *pin, const MeshRequest *request,
                           const MeshValue *const *inputs, size_t arity, const MeshPolicy *policy,
                           MeshValue *expected)
{
    MeshValue *marker = expected;
    const size_t live = mesh_context_usage(ctx).live_bytes;
    assert(arity > 0);
    MeshApiStatus status = mesh_call_specialist(ctx, pin, request, inputs, arity - 1, policy, &marker);
    if (status == MESH_OK)
        report_reference_status(active_case->id, pin, request, "exact pin, missing operand", "refusal", status);
    assert(status != MESH_OK);
    assert(marker == expected && mesh_context_usage(ctx).live_bytes == live);
    MeshContext *other = NULL;
    assert(mesh_context_create(NULL, &other) == MESH_OK);
    status = mesh_call_specialist(other, pin, request, inputs, arity, policy, &marker);
    if (status != MESH_INVALID)
        report_reference_status(active_case->id, pin, request, "exact pin, foreign context",
                                mesh_status_string(MESH_INVALID), status);
    assert(status == MESH_INVALID);
    assert(marker == expected);
    assert(mesh_context_destroy(other) == MESH_OK);
}

static MeshApiStatus reference_call(MeshContext *ctx, const char *specialist, const char *pin,
                                   const MeshRequest *request, const MeshValue *const *inputs,
                                   size_t arity, const MeshPolicy *policy, MeshValue **result)
{
    const char *mode = use_family ? "family" : "exact pin";
    if (strcmp(active_case->id, specialist) != 0 || strcmp(active_case->pin, pin) != 0) {
        fprintf(stderr, "%s %s fixture called %s %s %s (%s)\n",
                active_case->id, active_case->pin, specialist, pin, request->operation_id, mode);
        return MESH_INVALID;
    }
    const char *selector = use_family ? specialist : pin;
    const MeshApiStatus status = mesh_call_specialist(ctx, selector, request, inputs, arity, policy, result);
    if (status != MESH_OK) {
        report_reference_status(specialist, pin, request, mode, mesh_status_string(MESH_OK), status);
        return status;
    }
    reference_succeeded = true;
    /* Only an exact implementation call may produce a pin receipt. */
    if (use_family)
        return status;

    check_refusals(ctx, pin, request, inputs, arity, policy, *result);

    ReferenceReceipt receipt = {.specialist = specialist, .pin = pin, .arity = arity};
    MeshValueInfo info;
    assert(arity <= REFERENCE_OPERANDS);
    for (size_t i = 0; i < arity; ++i) {
        assert(mesh_value_describe(inputs[i], &info) == MESH_OK);
        receipt.inputs[i] = info.domain;
    }
    assert(mesh_value_describe(*result, &info) == MESH_OK);
    receipt.output = info.domain;
    for (size_t i = 0; i < reference_count; ++i) {
        const ReferenceReceipt *seen = &references[i];
        if (!strcmp(pin, seen->pin) && arity == seen->arity && receipt.output == seen->output &&
            !memcmp(receipt.inputs, seen->inputs, arity * sizeof *receipt.inputs))
            return status;
    }
    /* A single specialist may exercise multiple domain signatures. */
    if (reference_count == capacity) {
        const size_t next = capacity ? capacity * 2 : 16;
        assert(next > capacity && next <= SIZE_MAX / sizeof *references);
        ReferenceReceipt *grown = realloc(references, next * sizeof *references);
        assert(grown);
        references = grown;
        capacity = next;
    }
    references[reference_count++] = receipt;
    return status;
}

#ifdef MESH_REFERENCE_RECEIPTS
static void emit_reference_receipts(void)
{
    /* Report the successful pins after all independent assertions run. */
    for (size_t i = 0; i < reference_count; ++i) {
        const ReferenceReceipt *receipt = &references[i];
        printf("registration_oracle %s inputs=", receipt->pin);
        if (!receipt->arity)
            fputs("(none)", stdout);
        for (size_t j = 0; j < receipt->arity; ++j)
            printf("%s%d", j ? "," : "", (int)receipt->inputs[j]);
        printf(" domain=%d case=reference-s%s checks=1\n", (int)receipt->output, receipt->specialist + 1);
    }
}
#endif

static void expect_integer(MeshContext *ctx, const MeshValue *value, int64_t expected)
{
    int64_t actual;
    assert(mesh_value_get_i64(ctx, value, &actual) == MESH_OK);
    assert(actual == expected);
}

static MeshValue *read_vector_entry(MeshContext *ctx, const MeshValue *value, uint64_t slot)
{
    MeshAttr index = {.key = "index", .kind = MESH_ATTR_U64, .as.u64 = slot};
    const MeshRequest request = {"vector.entry", &index, 1};
    const MeshValue *args[] = {value};
    MeshValue *number = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &number) == MESH_OK);
    return number;
}

static void expect_vector_pair(MeshContext *ctx, const MeshValue *value, int64_t first, int64_t second)
{
    MeshValue *number = read_vector_entry(ctx, value, 0);
    expect_integer(ctx, number, first);
    mesh_value_release(number);
    number = read_vector_entry(ctx, value, 1);
    expect_integer(ctx, number, second);
    mesh_value_release(number);
}

static void expect_function_point(MeshContext *ctx, const MeshValue *value, uint64_t coordinate, int64_t expect)
{
    const MeshAttr attr = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&coordinate, 1}};
    const MeshRequest request = {"function.evaluate", &attr, 1};
    const MeshValue *args[] = {value};
    MeshValue *scalar = NULL;
    assert(mesh_call(ctx, &request, args, 1, NULL, &scalar) == MESH_OK);
    expect_integer(ctx, scalar, expect);
    mesh_value_release(scalar);
}

static MeshValue *run_pinned(MeshContext *ctx, const char *specialist, const char *operation,
                             const MeshValue *value, const MeshAttr *attrs, size_t count)
{
    const MeshRequest request = {operation, attrs, count};
    const MeshValue *inputs[] = {value};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, specialist, &request, inputs, 1, NULL, &result) == MESH_OK);
    return result;
}

static void expect_fraction(MeshContext *ctx, const MeshValue *value, int64_t numerator, int64_t denominator)
{
    int64_t a = numerator < 0 ? -numerator : numerator, b = denominator;
    while (b) {
        int64_t mod = a % b;
        a = b;
        b = mod;
    }
    assert(a != 0);
    numerator /= a;
    denominator /= a;
    char canonical[80];
    if (denominator == 1)
        snprintf(canonical, sizeof canonical, "%" PRId64, numerator);
    else
        snprintf(canonical, sizeof canonical, "%" PRId64 "/%" PRId64, numerator, denominator);
    MeshBlob result = {0};
    assert(mesh_value_export(ctx, value, "text/canonical", NULL, 0, &result) == MESH_OK);
    if (result.size != strlen(canonical) || memcmp(result.data, canonical, result.size)) {
        fprintf(stderr, "Expected %s, received ", canonical);
        fwrite(result.data, 1, result.size, stderr);
        fputc('\n', stderr);
        abort();
    }
    mesh_blob_release(ctx, &result);
}

static int64_t enumerate_dag(const unsigned weights[][4], const bool *sinks, size_t vertex)
{
    /* The fixture numbers its four vertices in topological order. Count
       paths ending here as well as paths continuing to a later sink. */
    assert(vertex < 4);
    int64_t paths = sinks[vertex];
    for (size_t to = 0; to < 4; to++) {
        if (to > vertex && weights[vertex][to])
            paths += weights[vertex][to] * enumerate_dag(weights, sinks, to);
    }
    return paths;
}

#include "../fixtures/low_rank_symbolic_and_calculus.inc"

#include "../fixtures/factorized_and_process_models.inc"

#include "../fixtures/boolean_counts_and_graphs.inc"

#include "../fixtures/relations_polynomials_and_probability.inc"

#include "../fixtures/legacy_routes.inc"

#include "../fixtures/numerical_and_geometry_routes.inc"

#include "../fixtures/structured_field_routes.inc"

#include "../fixtures/inference.inc"
#include "../fixtures/compiled.inc"
#include "../fixtures/symmetry.inc"
#include "../fixtures/exact.inc"
#include "../fixtures/verified.inc"
#include "../fixtures/transforms.inc"
#include "../fixtures/jet.inc"
#include "../fixtures/haar.inc"
#include "../fixtures/sylvester.inc"
#include "../fixtures/rounding.inc"
#include "../fixtures/hmatrix.inc"
#include "../fixtures/projection.inc"
#include "../fixtures/reduced.inc"
#include "../fixtures/hvp.inc"
#include "../fixtures/quadratic.inc"
#include "../fixtures/lp.inc"
#include "../fixtures/proximal.inc"
#include "../fixtures/support.inc"
#include "../fixtures/parse.inc"
#include "../fixtures/tree.inc"
#include "../fixtures/subset.inc"
#include "../fixtures/matroid.inc"
#include "../fixtures/monte.inc"
#include "../fixtures/chebyshev.inc"
#include "../fixtures/implicit.inc"
#include "../fixtures/quadrature.inc"
#include "../fixtures/contraction.inc"
#include "../fixtures/taylor.inc"

#define CASE(id, pin, run) {id, pin, run},
static const CorpusCase cases[] = {
#include "../fixtures/specialists.def"
};
#undef CASE

int main(int argc, char **argv)
{
    if (argc > 2)
        return 2;
    const char *selected_id = argc == 2 ? argv[1] : NULL;
    MeshConfig config = mesh_config_default();
    config.budget.work_units = 1000000000;
    size_t checked = 0;
    const size_t count = sizeof cases / sizeof cases[0];
    for (size_t i = 0; i < count; ++i) {
        const CorpusCase *test = &cases[i];
        if (selected_id && strcmp(selected_id, test->id))
            continue;

        active_case = test;
        for (int pass = 0; pass < 2; ++pass) {
            use_family = pass == 0;
            reference_succeeded = false;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            test->run(ctx);
            assert(mesh_context_destroy(ctx) == MESH_OK);
            if (!reference_succeeded) {
                free(references);
                fprintf(stderr, "%s did not exercise %s (%s)\n", test->id, test->pin,
                        use_family ? "family" : "exact pin");
                return 1;
            }
        }
        ++checked;
    }
    if (!checked) {
        fprintf(stderr, "Unknown specialist %s\n", selected_id);
        return 2;
    }
#ifdef MESH_REFERENCE_RECEIPTS
    emit_reference_receipts();
#endif
    free(references);
    printf("%zu specialist contracts passed independent checks\n", checked);
    return 0;
}
