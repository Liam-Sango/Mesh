/* S08 — symbolic cardinalities. */
/* Store a signed sum of integer multiples of powers of two. Convert integral scalars to rational
 * values or enclose exact scalars in binary64. Sparse terms need strictly increasing unsigned
 * exponents and nonzero coefficients. Different term lists may have equal value. */
/* Merging lists visits O(s+t) terms plus coefficient arithmetic. Comparison may require
 * expansion. Materialization charges for the expanded bit width. */
#include "api/blob.h"
#include "api/native.h"
#include "core/numeric.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum { MESH_COUNT_TERMS = 0 };

typedef struct {
    uint64_t exponent;
    MeshNum coefficient;
} DyadicTerm;

MeshKind mesh_num_kind(MeshDomain domain)
{
    switch (domain) {
    case MESH_DOMAIN_Z:
        return MESH_KIND_NUM_Z;
    case MESH_DOMAIN_NAT:
        return MESH_KIND_NUM_NAT;
    case MESH_DOMAIN_BOOL:
        return MESH_KIND_NUM_BOOL;
    case MESH_DOMAIN_GF2:
        return MESH_KIND_NUM_GF2;
    case MESH_DOMAIN_Q:
        return MESH_KIND_NUM_Q;
    case MESH_DOMAIN_MINPLUS:
        return MESH_KIND_NUM_MINPLUS;
    case MESH_DOMAIN_INTERVAL:
        return MESH_KIND_INTERVAL;
    default:
        return MESH_KIND_I64;
    }
}

MeshMetadata mesh_native_scalar_metadata(MeshDomain domain, size_t bits)
{
    const MeshKind kind = mesh_num_kind(domain);
    const size_t words = bits / 32 + (bits % 32 != 0);
    size_t payload = 0;
    if (!mesh_api_mul_size(words, 2 * sizeof(uint32_t), &payload) ||
        !mesh_api_add_size(payload, sizeof(MeshNum), &payload))
        payload = SIZE_MAX;
    MeshMetadata meta = mesh_api_metadata(kind, payload, 0, 0);
    meta.info.coefficient_bits_upper = bits;
    return meta;
}

MeshApiStatus mesh_native_number(MeshContext *ctx, MeshDomain domain, const MeshNum *num, MeshValue **out)
{
    const MeshKind kind = mesh_num_kind(domain);
    if (kind == MESH_KIND_I64)
        return MESH_UNSUPPORTED;
    MeshMetadata meta = mesh_native_scalar_metadata(domain, mesh_num_bits(domain, num));
    MeshValue *value = NULL;
    MeshApiStatus status;
    if (kind == MESH_KIND_INTERVAL) {
        status = mesh_api_new_value(ctx, &meta, &value);
        if (status == MESH_OK)
            value->data.interval = num->interval;
    } else {
        status = mesh_native_new(ctx, &meta, sizeof(MeshNum), &value);
        if (status == MESH_OK)
            status = mesh_num_copy(ctx, num, value->data.native.payload);
    }
    if (status == MESH_OK)
        *out = value;
    else
        mesh_value_release(value);
    return status;
}

MeshApiStatus mesh_native_read_number(const MeshValue *value, MeshNum *out)
{
    const MeshKind kind = value->meta.kind;
    if (kind == MESH_KIND_INTERVAL) {
        *out = (MeshNum){.interval = value->data.interval};
    } else if (kind >= MESH_KIND_NUM_Z && kind <= MESH_KIND_NUM_MINPLUS) {
        *out = *(const MeshNum *)value->data.native.payload;
    } else if (kind == MESH_KIND_I64) {
        const int64_t n = value->data.integer;
        const uint64_t magnitude = n < 0 ? UINT64_C(0) - (uint64_t)n : (uint64_t)n;
        *out = (MeshNum){.numerator = {
                             .sign = (n > 0) - (n < 0),
                             .size = magnitude > UINT32_MAX ? 2u : magnitude != 0,
                             .small = {(uint32_t)magnitude, (uint32_t)(magnitude >> 32)},
                         }};
    } else {
        return MESH_UNSUPPORTED;
    }
    return MESH_OK;
}

MeshApiStatus mesh_native_count_metadata(size_t terms, size_t bits, uint64_t exponent, MeshMetadata *out)
{
    size_t words = bits / 32 + (bits % 32 != 0), limb_bytes, payload, expression;
    if (!mesh_api_mul_size(words, sizeof(uint32_t), &limb_bytes) ||
        !mesh_api_add_size(limb_bytes, sizeof(DyadicTerm), &expression) ||
        !mesh_api_mul_size(terms, expression, &payload))
        return MESH_BUDGET;
    *out = mesh_api_metadata(MESH_KIND_COUNT_SPARSE, payload, 0, 0);
    out->info.coefficient_bits_upper = bits;
    out->info.terms_upper = terms;
    out->exponent_upper = exponent;
    return MESH_OK;
}

static MeshApiStatus count_new(MeshContext *ctx, size_t terms, size_t bits, uint64_t exponent,
                               MeshValue **out)
{
    MeshMetadata meta;
    MeshApiStatus status = mesh_native_count_metadata(terms, bits, exponent, &meta);
    if (status != MESH_OK)
        return status;
    size_t bytes;
    if (!mesh_api_mul_size(terms, sizeof(DyadicTerm), &bytes))
        return MESH_BUDGET;
    return mesh_native_new(ctx, &meta, bytes, out);
}

static void finish_count(MeshValue *value, size_t used)
{
    const DyadicTerm *terms = value->data.native.payload;
    value->meta.layout[MESH_COUNT_TERMS] = used;
    value->meta.exponent_upper = used ? terms[used - 1].exponent : 0;
    value->meta.info.coefficient_bits_upper = 0;
    value->meta.info.terms_upper = used;
    for (size_t i = 0; i < used; ++i) {
        const size_t bits = mesh_num_bits(MESH_DOMAIN_Z, &terms[i].coefficient);
        if (bits > value->meta.info.coefficient_bits_upper)
            value->meta.info.coefficient_bits_upper = bits;
    }
}

MeshApiStatus mesh_native_count_pow2(MeshContext *ctx, uint64_t exponent, uint64_t coefficient,
                                     MeshValue **out)
{
    MeshNum integer = {0};
    MeshApiStatus status = mesh_num_u64(ctx, MESH_DOMAIN_Z, coefficient, &integer);
    MeshValue *value = NULL;
    if (status == MESH_OK)
        status = count_new(ctx, coefficient != 0, mesh_num_bits(MESH_DOMAIN_Z, &integer), exponent, &value);
    if (status == MESH_OK) {
        if (coefficient) {
            DyadicTerm *term = value->data.native.payload;
            *term = (DyadicTerm){exponent, integer};
        }
        finish_count(value, coefficient != 0);
        *out = value;
    }
    return status;
}

static MeshApiStatus import_count(MeshContext *ctx, const MeshDyadicCountInput *input, MeshValue **out)
{
    if (input->term_count && !input->terms)
        return MESH_INVALID;
    if (input->term_count > ctx->config.budget.max_terms)
        return MESH_BUDGET;
    MeshApiStatus status = mesh_api_charge(ctx, input->term_count);
    if (status != MESH_OK)
        return status;
    size_t max_limbs = 0;
    for (size_t i = 0; i < input->term_count; ++i) {
        const MeshDyadicTermInput *term = &input->terms[i];
        if (term->coefficient.sign == 0 || (i && input->terms[i - 1].exponent >= term->exponent)) {
            return MESH_INVALID;
        }
        if (term->coefficient.limb_count > max_limbs)
            max_limbs = term->coefficient.limb_count;
    }
    size_t bits;
    if (!mesh_api_mul_size(max_limbs, 32, &bits))
        return MESH_BUDGET;
    const size_t cap = ctx->config.budget.max_coefficient_bits;
    if (max_limbs > cap / 32 + (cap % 32 != 0))
        return MESH_BUDGET;
    MeshValue *value = NULL;
    status = count_new(ctx, input->term_count, bits > cap ? cap : bits,
                       input->term_count ? input->terms[input->term_count - 1].exponent : 0, &value);
    if (status != MESH_OK)
        return status;
    DyadicTerm *terms = value->data.native.payload;
    for (size_t i = 0; status == MESH_OK && i < input->term_count; ++i) {
        const MeshDyadicTermInput *term = &input->terms[i];
        terms[i].exponent = term->exponent;
        const MeshNumberInput coefficient = {.numerator = term->coefficient};
        status = mesh_num_import(ctx, MESH_DOMAIN_Z, &coefficient, &terms[i].coefficient);
    }
    if (status == MESH_OK) {
        finish_count(value, input->term_count);
        *out = value;
    } else {
        mesh_value_release(value);
    }
    return status;
}

static size_t term_count(const MeshValue *value)
{
    return value->meta.kind == MESH_KIND_COUNT ? value->data.count.count
                                               : value->meta.layout[MESH_COUNT_TERMS];
}

/* Read either representation without allocating or expanding. A sparse
 * coefficient borrows any heap limbs from the value, including after the
 * returned struct is copied or its sign is changed. */
static DyadicTerm get_term(const MeshValue *value, size_t i)
{
    if (value->meta.kind == MESH_KIND_COUNT_SPARSE)
        return ((const DyadicTerm *)value->data.native.payload)[i];
    const MeshCountTerm c = value->data.count.terms[i];
    const uint64_t magnitude =
        c.coefficient < 0 ? UINT64_C(0) - (uint64_t)c.coefficient : (uint64_t)c.coefficient;
    return (DyadicTerm){
        .exponent = c.exponent,
        .coefficient.numerator =
            {
                .sign = (c.coefficient > 0) - (c.coefficient < 0),
                .size = magnitude > UINT32_MAX ? 2u : magnitude != 0,
                .small = {(uint32_t)magnitude, (uint32_t)(magnitude >> 32)},
            },
    };
}

static MeshApiStatus arithmetic_import(MeshContext *ctx, const char *format, const void *input, size_t size,
                                       MeshValue **out)
{
    if (!strcmp(format, "count.dyadic_sparse@1"))
        return size == sizeof(MeshDyadicCountInput) ? import_count(ctx, input, out) : MESH_INVALID;
    if (!strcmp(format, "vector.u64@1")) {
        if (size != sizeof(MeshU64VectorInput))
            return MESH_INVALID;
        const MeshU64VectorInput *vector = input;
        return mesh_native_u64_vector(ctx, vector->data, vector->length, out);
    }
    if (!strcmp(format, "scalar.i64@1")) {
        if (size != sizeof(int64_t))
            return MESH_INVALID;
        const MeshMetadata meta = mesh_api_metadata(MESH_KIND_I64, 0, 0, 0);
        MeshValue *value;
        MeshApiStatus status = mesh_api_new_value(ctx, &meta, &value);
        if (status == MESH_OK) {
            value->data.integer = *(const int64_t *)input;
            *out = value;
        }
        return status;
    }
    if (!strcmp(format, "scalar.interval@1")) {
        if (size != sizeof(MeshInterval))
            return MESH_INVALID;
        const MeshNumberInput typed = {.interval = *(const MeshInterval *)input};
        MeshNum number = {0};
        MeshApiStatus status = mesh_num_import(ctx, MESH_DOMAIN_INTERVAL, &typed, &number);
        return status == MESH_OK ? mesh_native_number(ctx, MESH_DOMAIN_INTERVAL, &number, out) : status;
    }
    const MeshDomain domains[] = {
        MESH_DOMAIN_Z, MESH_DOMAIN_NAT, MESH_DOMAIN_BOOL, MESH_DOMAIN_GF2, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS,
    };
    for (size_t i = 0; i < sizeof domains / sizeof domains[0]; ++i) {
        const MeshMetadata meta = mesh_native_scalar_metadata(domains[i], 0);
        if (strcmp(format, meta.info.format_id))
            continue;
        if (size != sizeof(MeshNumberInput))
            return MESH_INVALID;
        MeshNum number = {0};
        MeshApiStatus status = mesh_num_import(ctx, domains[i], input, &number);
        if (status == MESH_OK)
            status = mesh_native_number(ctx, domains[i], &number, out);
        mesh_num_clear(ctx, &number);
        return status;
    }
    return MESH_UNSUPPORTED;
}

static void arithmetic_destroy(MeshValue *value)
{
    if (value->meta.kind >= MESH_KIND_NUM_Z && value->meta.kind <= MESH_KIND_NUM_MINPLUS) {
        mesh_num_clear(value->context, value->data.native.payload);
    } else if (value->meta.kind == MESH_KIND_COUNT_SPARSE) {
        DyadicTerm *terms = value->data.native.payload;
        const size_t capacity = value->data.native.bytes / sizeof *terms;
        for (size_t i = 0; i < capacity; ++i)
            mesh_num_clear(value->context, &terms[i].coefficient);
    }
}

#define ROUTE(impl, op, n, a, b, o, guarantee, materialized)                                                 \
    {"S08", "S08." impl ".v1", op, n, {a, b}, o, guarantee, &mesh_arithmetic_module, materialized}
#define COUNT_PAIR(op, o)                                                                                    \
    ROUTE(op ".sparse", "count." op, 2, MESH_KIND_COUNT_SPARSE, MESH_KIND_COUNT_SPARSE, o,                   \
          MESH_PRECISION_EXACT, false),                                                                      \
        ROUTE(op ".legacy", "count." op, 2, MESH_KIND_COUNT, MESH_KIND_COUNT, o, MESH_PRECISION_EXACT,       \
              false),                                                                                        \
        ROUTE(op ".left", "count." op, 2, MESH_KIND_COUNT, MESH_KIND_COUNT_SPARSE, o, MESH_PRECISION_EXACT,  \
              false),                                                                                        \
        ROUTE(op ".right", "count." op, 2, MESH_KIND_COUNT_SPARSE, MESH_KIND_COUNT, o, MESH_PRECISION_EXACT, \
              false)
#define COUNT_ONE(op, o, dense)                                                                              \
    ROUTE(op ".sparse", "count." op, 1, MESH_KIND_COUNT_SPARSE, 0, o, MESH_PRECISION_EXACT, dense),          \
        ROUTE(op ".legacy", "count." op, 1, MESH_KIND_COUNT, 0, o, MESH_PRECISION_EXACT, dense)
#define TO_INTERVAL(name, k)                                                                                 \
    ROUTE("interval." name, "convert.interval", 1, k, 0, MESH_KIND_INTERVAL, MESH_PRECISION_ENCLOSED, false)
#define TO_RATIONAL(name, k)                                                                                 \
    ROUTE("rational." name, "convert.rational", 1, k, 0, MESH_KIND_NUM_Q, MESH_PRECISION_EXACT, false)

static const MeshBuiltinRoute arithmetic_routes[] = {
    COUNT_PAIR("add", MESH_KIND_COUNT_SPARSE),
    COUNT_PAIR("subtract", MESH_KIND_COUNT_SPARSE),
    COUNT_PAIR("compare", MESH_KIND_I64),
    COUNT_ONE("scale_pow2", MESH_KIND_COUNT_SPARSE, false),
    COUNT_ONE("materialize", MESH_KIND_NUM_Z, true),
    TO_INTERVAL("bigint", MESH_KIND_NUM_Z),
    TO_INTERVAL("i64", MESH_KIND_I64),
    TO_INTERVAL("rational", MESH_KIND_NUM_Q),
    TO_INTERVAL("natural", MESH_KIND_NUM_NAT),
    TO_RATIONAL("bigint", MESH_KIND_NUM_Z),
    TO_RATIONAL("i64", MESH_KIND_I64),
    TO_RATIONAL("natural", MESH_KIND_NUM_NAT),
};
#undef TO_RATIONAL
#undef TO_INTERVAL
#undef COUNT_ONE
#undef COUNT_PAIR
#undef ROUTE

static size_t ceil_log2(size_t n)
{
    size_t bits = 0;
    if (n)
        --n;
    while (n) {
        ++bits;
        n >>= 1;
    }
    return bits;
}

static bool expanded_bits(uint64_t max_exp, size_t coeff_bits, size_t terms, size_t *out)
{
    if (!terms) {
        *out = 0;
        return true;
    }
    return max_exp <= SIZE_MAX && mesh_api_add_size((size_t)max_exp, coeff_bits, out) &&
           mesh_api_add_size(*out, ceil_log2(terms), out);
}

/* Comparisons with a large width first try a certificate with no large
 * shifts. The fallback bit cap also bounds metadata-only graph probes. */
enum { COMPARISON_BITS = 4096 };

static MeshApiStatus arithmetic_probe(const MeshBuiltinRoute *route, const MeshMetadata *const *in,
                                      const MeshRequest *req, MeshMetadata *out, MeshApiBound *bound)
{
    const MeshMetadata *a = in[0];
    if (route->output == MESH_KIND_INTERVAL || route->output == MESH_KIND_NUM_Q) {
        if (req->attr_count)
            return MESH_INVALID;
        const bool interval = route->output == MESH_KIND_INTERVAL;
        *out = mesh_native_scalar_metadata(interval ? MESH_DOMAIN_INTERVAL : MESH_DOMAIN_Q,
                                           interval ? 64 : a->info.coefficient_bits_upper);
        size_t work;
        if (!mesh_api_add_size(a->info.stored_bytes, 1024, &work))
            return MESH_BUDGET;
        *bound = (MeshApiBound){work, out->retained_bytes};
        return MESH_OK;
    }
    size_t terms = a->info.terms_upper;
    size_t bits = a->info.coefficient_bits_upper;
    uint64_t exponent = a->exponent_upper;
    if (route->input_count == 2) {
        if (!mesh_api_add_size(terms, in[1]->info.terms_upper, &terms))
            return MESH_BUDGET;
        if (bits < in[1]->info.coefficient_bits_upper)
            bits = in[1]->info.coefficient_bits_upper;
        if (exponent < in[1]->exponent_upper)
            exponent = in[1]->exponent_upper;
        if (bits == SIZE_MAX)
            return MESH_BUDGET;
        ++bits;
    }
    const bool shift = !strcmp(req->operation_id, "count.scale_pow2");
    if (shift) {
        const MeshAttr *attr = mesh_native_attr(req, "exponent", MESH_ATTR_U64);
        if (req->attr_count != 1 || !attr)
            return MESH_INVALID;
        if (terms && exponent > UINT64_MAX - attr->as.u64)
            return MESH_RANGE;
        if (terms)
            exponent += attr->as.u64;
    } else if (req->attr_count)
        return MESH_INVALID;
    MeshMetadata expression;
    MeshApiStatus status = mesh_native_count_metadata(terms, bits, exponent, &expression);
    if (status != MESH_OK)
        return status;
    size_t temporary = expression.retained_bytes, work_bits = bits;
    if (route->output == MESH_KIND_NUM_Z) {
        if (!expanded_bits(exponent, bits, terms, &work_bits))
            return MESH_BUDGET;
        *out = mesh_native_scalar_metadata(MESH_DOMAIN_Z, work_bits);
    } else if (route->output == MESH_KIND_I64) {
        work_bits = COMPARISON_BITS > work_bits ? COMPARISON_BITS : work_bits;
        *out = mesh_api_metadata(MESH_KIND_I64, 0, 0, 0);
        out->info.coefficient_bits_upper = 1; /* The comparison returns -1, 0, or 1. */
    } else {
        *out = expression;
        temporary = 0;
    }
    /* The expression kernels use addition, copies and shifts only. Their
     * work is linear in the sum of bounded limb widths, not their product. */
    size_t work, scratch, size = work_bits / 32 + 4;
    if (!mesh_api_mul_size(size, 64, &work) || !mesh_api_mul_size(work, terms, &work) ||
        !mesh_api_add_size(work, expression.retained_bytes, &work) || !mesh_api_add_size(work, 1024, &work) ||
        !mesh_api_mul_size(size, 8 * sizeof(uint32_t), &scratch) ||
        !mesh_api_add_size(scratch, temporary, &scratch) ||
        !mesh_api_add_size(scratch, out->retained_bytes, &scratch))
        return MESH_BUDGET;
    *bound = (MeshApiBound){work, scratch};
    return MESH_OK;
}

/* Inputs are sorted by exponent. Equal exponents combine into one cell,
 * and cancellation leaves that cell available for the next term. The
 * payload owns the full allocation so partial output can be released. */
static MeshApiStatus merge_count(MeshContext *ctx, const MeshValue *a, const MeshValue *b, bool subtract,
                                 uint64_t shift, MeshValue **out)
{
    const size_t left = term_count(a), right = b ? term_count(b) : 0;
    size_t capacity, bits = a->meta.info.coefficient_bits_upper;
    if (!mesh_api_add_size(left, right, &capacity))
        return MESH_BUDGET;
    if (b) {
        if (bits < b->meta.info.coefficient_bits_upper)
            bits = b->meta.info.coefficient_bits_upper;
        if (bits == SIZE_MAX)
            return MESH_BUDGET;
        ++bits;
    }
    MeshValue *value = NULL;
    MeshApiStatus status = count_new(ctx, capacity, bits, 0, &value);
    if (status != MESH_OK)
        return status;
    DyadicTerm *terms = value->data.native.payload;
    size_t i = 0, j = 0, used = 0;
    while (status == MESH_OK && (i < left || j < right)) {
        const DyadicTerm x = i < left ? get_term(a, i) : (DyadicTerm){0};
        DyadicTerm y = j < right ? get_term(b, j) : (DyadicTerm){0};
        if (subtract)
            y.coefficient.numerator.sign = -y.coefficient.numerator.sign;
        DyadicTerm *current = &terms[used];
        if (i < left && j < right && x.exponent == y.exponent) {
            current->exponent = x.exponent;
            status = mesh_num_add(ctx, MESH_DOMAIN_Z, &x.coefficient, &y.coefficient, &current->coefficient);
            ++i;
            ++j;
        } else if (i < left && (j == right || x.exponent < y.exponent)) {
            if (shift > UINT64_MAX - x.exponent) {
                status = MESH_RANGE;
                break;
            }
            current->exponent = x.exponent + shift;
            status = mesh_num_copy(ctx, &x.coefficient, &current->coefficient);
            ++i;
        } else {
            current->exponent = y.exponent;
            status = mesh_num_copy(ctx, &y.coefficient, &current->coefficient);
            ++j;
        }
        if (status == MESH_OK && current->coefficient.numerator.sign)
            ++used;
    }
    if (status == MESH_OK) {
        finish_count(value, used);
        *out = value;
    } else {
        mesh_value_release(value);
    }
    return status;
}

static MeshApiStatus expand(MeshContext *ctx, const MeshValue *value, uint64_t offset, MeshNum *out)
{
    MeshNum total = {0};
    MeshApiStatus status = MESH_OK;
    for (size_t i = 0; status == MESH_OK && i < term_count(value); ++i) {
        const DyadicTerm term = get_term(value, i);
        MeshNum scaled = {0}, sum = {0};
        status = mesh_num_shift(ctx, &term.coefficient, term.exponent - offset, &scaled);
        if (status == MESH_OK)
            status = mesh_num_add(ctx, MESH_DOMAIN_Z, &total, &scaled, &sum);
        mesh_num_clear(ctx, &scaled);
        mesh_num_clear(ctx, &total);
        total = sum;
    }
    if (status == MESH_OK)
        *out = total;
    return status;
}

MeshApiStatus mesh_native_count_i64(MeshContext *ctx, const MeshValue *value, int64_t *out)
{
    size_t bits;
    if (!expanded_bits(value->meta.exponent_upper, value->meta.info.coefficient_bits_upper, term_count(value),
                       &bits) ||
        bits > 128)
        return MESH_RANGE;
    MeshNum exact = {0};
    MeshApiStatus status = expand(ctx, value, 0, &exact);
    if (status == MESH_OK)
        status = mesh_num_get_i64(MESH_DOMAIN_Z, &exact, out);
    mesh_num_clear(ctx, &exact);
    return status;
}

static MeshApiStatus sign_count(MeshContext *ctx, const MeshValue *expression, int64_t *sign)
{
    const size_t count = term_count(expression);
    *sign = 0;
    if (!count)
        return MESH_OK;
    const DyadicTerm high = get_term(expression, count - 1);
    if (count == 1) {
        *sign = high.coefficient.numerator.sign;
        return MESH_OK;
    }
    /* Each remainder term is strictly smaller than 2^(e+bits).
     * The sign of the highest term wins when their sum is smaller than 2^e. */
    const size_t sum_cost = ceil_log2(count - 1);
    bool separated = true;
    for (size_t i = 0; i + 1 < count; ++i) {
        const DyadicTerm term = get_term(expression, i);
        const uint64_t gap = high.exponent - term.exponent;
        const size_t bits = mesh_num_bits(MESH_DOMAIN_Z, &term.coefficient);
        if (bits > gap || sum_cost > gap - bits) {
            separated = false;
            break;
        }
    }
    if (separated) {
        *sign = high.coefficient.numerator.sign;
        return MESH_OK;
    }
    const uint64_t offset = get_term(expression, 0).exponent;
    size_t bits;
    if (!expanded_bits(high.exponent - offset, expression->meta.info.coefficient_bits_upper, count, &bits) ||
        bits > COMPARISON_BITS)
        return MESH_BUDGET;
    MeshNum integer = {0};
    MeshApiStatus status = expand(ctx, expression, offset, &integer);
    if (status == MESH_OK)
        *sign = integer.numerator.sign;
    mesh_num_clear(ctx, &integer);
    return status;
}

static MeshApiStatus arithmetic_run(MeshContext *ctx, const MeshBuiltinRoute *route,
                                    const MeshValue *const *in, const MeshRequest *req, MeshValue **out)
{
    const MeshMetadata *inputs[] = {&in[0]->meta, route->input_count == 2 ? &in[1]->meta : NULL};
    MeshMetadata meta;
    MeshApiBound bound;
    MeshApiStatus status = arithmetic_probe(route, inputs, req, &meta, &bound);
    if (status == MESH_OK)
        status = mesh_api_admit(ctx, bound.work, bound.live_bytes);
    if (status == MESH_OK && route->dense) {
        const size_t bits = meta.info.coefficient_bits_upper;
        if (bits / 8 + (bits % 8 != 0) > ctx->config.budget.output_bytes - ctx->emitted_bytes) {
            status = MESH_BUDGET;
        }
    }
    if (status == MESH_OK)
        status = mesh_api_begin_kernel(ctx, bound.work);
    if (status != MESH_OK)
        return status;
    if (route->output == MESH_KIND_INTERVAL || route->output == MESH_KIND_NUM_Q) {
        MeshNum input, output = {0};
        status = mesh_native_read_number(in[0], &input);
        if (status == MESH_OK && route->output == MESH_KIND_INTERVAL)
            status = mesh_num_enclose(ctx, &input, &output.interval);
        if (status == MESH_OK) {
            const MeshNum *number = route->output == MESH_KIND_INTERVAL ? &output : &input;
            status = mesh_native_number(ctx, meta.info.domain, number, out);
        }
    } else if (route->output == MESH_KIND_NUM_Z) {
        MeshNum integer = {0};
        status = expand(ctx, in[0], 0, &integer);
        MeshValue *materialized = NULL;
        if (status == MESH_OK)
            status = mesh_native_number(ctx, MESH_DOMAIN_Z, &integer, &materialized);
        if (status == MESH_OK) {
            const size_t bits = mesh_num_bits(MESH_DOMAIN_Z, &integer);
            status = mesh_api_emit(ctx, bits / 8 + (bits % 8 != 0));
        }
        if (status == MESH_OK)
            *out = materialized;
        else
            mesh_value_release(materialized);
        mesh_num_clear(ctx, &integer);
    } else {
        const bool compare = route->output == MESH_KIND_I64;
        const bool subtract = compare || !strcmp(req->operation_id, "count.subtract");
        const MeshAttr *attr = mesh_native_attr(req, "exponent", MESH_ATTR_U64);
        MeshValue *expression = NULL;
        status = merge_count(ctx, in[0], route->input_count == 2 ? in[1] : NULL, subtract,
                             attr ? attr->as.u64 : 0, &expression);
        if (status == MESH_OK && compare) {
            int64_t sign;
            status = sign_count(ctx, expression, &sign);
            if (status == MESH_OK) {
                status = mesh_api_new_value(ctx, &meta, out);
                if (status == MESH_OK)
                    (*out)->data.integer = sign;
            }
            mesh_value_release(expression);
        } else if (status == MESH_OK) {
            *out = expression;
        }
    }
    mesh_api_end_kernel(ctx);
    return status;
}

/* Decimal output is explicit and separately charged. The conversion
 * repeatedly divides the magnitude by 10, emitting digits right-to-left. */
static MeshApiStatus write_integer(MeshContext *ctx, const MeshInteger *n, char *out, size_t capacity,
                                   size_t *used)
{
    if (!n->size) {
        if (!capacity)
            return MESH_INTERNAL;
        out[0] = '0';
        *used = 1;
        return MESH_OK;
    }
    if (!n->heap && n->size > sizeof n->small / sizeof n->small[0])
        return MESH_INTERNAL;
    size_t bytes, work;
    if (!mesh_api_mul_size(n->size, sizeof(uint32_t), &bytes) || !mesh_api_mul_size(n->size, capacity, &work))
        return MESH_BUDGET;
    MeshApiStatus status = mesh_api_charge(ctx, work);
    uint32_t *copy = NULL;
    if (status == MESH_OK) {
        void *storage = NULL;
        status = mesh_api_alloc(ctx, bytes, &storage);
        if (status == MESH_OK)
            copy = storage;
    }
    if (status != MESH_OK)
        return status;
    if (n->heap) {
        memcpy(copy, n->heap, bytes);
    } else {
        copy[0] = n->small[0];
        if (n->size == 2)
            copy[1] = n->small[1];
    }
    size_t remaining = n->size;
    size_t offset = capacity;
    while (remaining && offset) {
        uint64_t remainder = 0;
        for (size_t i = remaining; i-- > 0;) {
            const uint64_t word = (remainder << 32) | copy[i];
            copy[i] = (uint32_t)(word / 10);
            remainder = word % 10;
        }
        out[--offset] = (char)('0' + remainder);
        if (!copy[remaining - 1])
            --remaining;
    }
    mesh_api_free(ctx, copy, bytes);
    if (remaining || (!offset && n->sign < 0))
        return MESH_INTERNAL;
    if (n->sign < 0)
        out[--offset] = '-';
    *used = capacity - offset;
    memmove(out, out + offset, *used);
    return MESH_OK;
}

static MeshApiStatus arithmetic_export_text(MeshContext *ctx, const MeshValue *v, MeshBlob *out)
{
    const bool count = v->meta.kind == MESH_KIND_COUNT_SPARSE;
    MeshNum number = {0};
    if (!count) {
        MeshApiStatus status = mesh_native_read_number(v, &number);
        if (status != MESH_OK)
            return status;
        if (number.positive_infinity)
            return mesh_api_blob(ctx, "+inf", 4, out);
    }
    const size_t terms = count ? term_count(v) : 2;
    size_t per, capacity;
    /* log10(2) < 1/3. Include sign, exponent and joining text. */
    if (!mesh_api_add_size(v->meta.info.coefficient_bits_upper / 3, 32, &per) ||
        !mesh_api_mul_size(terms, per, &capacity) || !mesh_api_add_size(capacity, 1, &capacity))
        return MESH_BUDGET;
    const size_t output_cap = ctx->config.budget.output_bytes - ctx->emitted_bytes;
    if (count && !terms)
        return mesh_api_blob(ctx, "0", 1, out);
    /* An exact decimal needs at least this many digits for its largest
     * coefficient. Refuse before formatting a huge integer under a cap. */
    const size_t bits = v->meta.info.coefficient_bits_upper;
    if (!output_cap || (bits && (bits - 1) / 4 >= output_cap))
        return MESH_BUDGET;
    MeshApiStatus status = mesh_api_charge(ctx, capacity);
    void *storage = NULL;
    if (status == MESH_OK)
        status = mesh_api_alloc(ctx, capacity, &storage);
    if (status != MESH_OK)
        return status;
    char *text = storage;
    size_t used = 0, written;
    if (count) {
        for (size_t i = 0; status == MESH_OK && i < terms; ++i) {
            const DyadicTerm term = get_term(v, i);
            if (i) {
                memcpy(text + used, " + ", 3);
                used += 3;
            }
            status = write_integer(ctx, &term.coefficient.numerator, text + used, per - 28, &written);
            if (status == MESH_OK) {
                used += written;
                const int n = snprintf(text + used, capacity - used, "*2^%" PRIu64, term.exponent);
                if (n < 0 || (size_t)n >= capacity - used)
                    status = MESH_INTERNAL;
                else
                    used += (size_t)n;
            }
        }
    } else {
        status = write_integer(ctx, &number.numerator, text, per, &used);
        if (status == MESH_OK && number.denominator.sign) {
            text[used++] = '/';
            status = write_integer(ctx, &number.denominator, text + used, per, &written);
            if (status == MESH_OK)
                used += written;
        }
    }
    if (status == MESH_OK)
        status = mesh_api_blob(ctx, text, used, out);
    mesh_api_free(ctx, storage, capacity);
    return status;
}

static MeshApiStatus arithmetic_export(MeshContext *ctx, const MeshValue *v, const char *target,
                                       const MeshAttr *attrs, size_t n, MeshBlob *out)
{
    (void)attrs;
    if (n)
        return MESH_UNSUPPORTED;
    if (v->meta.kind == MESH_KIND_U64_VECTOR) {
        if (strcmp(target, "array/row-major-u64"))
            return MESH_UNSUPPORTED;
        return mesh_api_make_blob(ctx, v->data.native.payload, v->meta.info.stored_bytes, false, out);
    }
    if (strcmp(target, "text/canonical"))
        return MESH_UNSUPPORTED;
    return arithmetic_export_text(ctx, v, out);
}

const MeshNativeModule mesh_arithmetic_module = {
    .routes = arithmetic_routes,
    .route_count = sizeof arithmetic_routes / sizeof arithmetic_routes[0],
    .import = arithmetic_import,
    .probe = arithmetic_probe,
    .run = arithmetic_run,
    .export_value = arithmetic_export,
    .destroy = arithmetic_destroy,
};
