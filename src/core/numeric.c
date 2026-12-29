/* Shared scalar arithmetic. Keep exact numerator and denominator storage separate from interval
 * endpoints. Preserve discarded bits until rounding decisions are final. */
#include "core/numeric.h"

#include "core/interval.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <string.h>

#ifdef MESH_BENCH_RECOUNT
/* Keep each call site's identity in the audit build. */
#define v2_charge(ctx, work) (mesh_api_v2(ctx) ? mesh_api_charge(ctx, work) : MESH_OK)
#else
static inline MeshApiStatus v2_charge(MeshContext *ctx, size_t work)
{
    return mesh_api_v2(ctx) ? mesh_api_charge(ctx, work) : MESH_OK;
}

#endif

static size_t comparison_work(const MeshInteger *a, const MeshInteger *b)
{
    const size_t max = a->size > b->size ? a->size : b->size;
#ifdef MESH_BENCH_RECOUNT
    mesh_recount_price('c', a->size, b->size, 1 + (max ? max : 1));
#endif
    return 1 + (max ? max : 1);
}

static const uint32_t *digits(const MeshInteger *n)
{
    return n->heap ? n->heap : n->small;
}

static uint32_t *mutable_digits(MeshInteger *n)
{
    return n->heap ? n->heap : n->small;
}

static size_t integer_bits(const MeshInteger *n)
{
    if (!n->size)
        return 0;
    uint32_t top = digits(n)[n->size - 1];
    size_t bits = (n->size - 1) * 32;
    while (top) {
        ++bits;
        top >>= 1;
    }
    return bits;
}

uint64_t mesh_num_gcd_u64(uint64_t a, uint64_t b)
{
    while (b) {
        const uint64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

static size_t denominator_log2(uint64_t value)
{
    size_t bits = 0;
    for (uint64_t rest = value - 1; rest; rest >>= 1)
        ++bits;
    return bits;
}

static void add_denominator_log2(MeshDenominatorBound *bound, size_t bits)
{
    if (!mesh_api_add_size(bound->fallback_log2, bits, &bound->fallback_log2))
        bound->fallback_log2 = SIZE_MAX;
}

void mesh_num_denominator_add_u64(MeshDenominatorBound *bound, uint64_t denominator)
{
    if (denominator <= 1)
        return;
    if (bound->lcm) {
        const uint64_t factor = bound->lcm / mesh_num_gcd_u64(bound->lcm, denominator);
        if (factor <= UINT64_MAX / denominator) {
            bound->lcm = factor * denominator;
            return;
        }
        bound->fallback_log2 = denominator_log2(factor);
        bound->lcm = 0;
    }
    add_denominator_log2(bound, denominator_log2(denominator));
}

void mesh_num_denominator_add(MeshDenominatorBound *bound, const MeshNum *value)
{
    const MeshInteger *den = &value->denominator;
    if (!den->size)
        return;
    if (den->size <= 2) {
        const uint32_t *limbs = digits(den);
        const uint64_t denominator = limbs[0] | (den->size == 2 ? (uint64_t)limbs[1] << 32 : 0);
        mesh_num_denominator_add_u64(bound, denominator);
        return;
    }
    if (bound->lcm) {
        bound->fallback_log2 = denominator_log2(bound->lcm);
        bound->lcm = 0;
    }
    add_denominator_log2(bound, integer_bits(den));
}

size_t mesh_num_denominator_log2(MeshDenominatorBound bound)
{
    return bound.lcm ? denominator_log2(bound.lcm) : bound.fallback_log2;
}

static void integer_clear(MeshContext *ctx, MeshInteger *n)
{
    if (n->heap)
        mesh_api_free(ctx, n->heap, n->capacity * sizeof(uint32_t));
    *n = (MeshInteger){0};
}

static MeshApiStatus reserve(MeshContext *ctx, size_t size, MeshInteger *out)
{
    if (size > SIZE_MAX / 32)
        return MESH_BUDGET;
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = v2 ? MESH_OK : mesh_api_charge(ctx, size + 1);
    if (status != MESH_OK)
        return status;
    if (size > 2) {
        /* The limb bound above also bounds the allocation size. */
        const size_t bytes = size * sizeof(uint32_t);
        void *allocation;
        status = mesh_api_alloc(ctx, bytes, &allocation);
        if (status != MESH_OK)
            return status;
        if (v2) {
#ifdef MESH_BENCH_RECOUNT
            mesh_recount_price('b', bytes, 0, size);
#endif
            status = mesh_api_charge(ctx, size);
            if (status != MESH_OK) {
                mesh_api_free(ctx, allocation, bytes);
                return status;
            }
        }
        out->heap = allocation;
        memset(out->heap, 0, bytes);
    }
    out->capacity = size;
    return MESH_OK;
}

static void trim(MeshInteger *n)
{
    const uint32_t *p = digits(n);
    while (n->size && !p[n->size - 1])
        --n->size;
    if (!n->size)
        n->sign = 0;
}

static MeshInteger integer_u64(uint64_t n)
{
    return (MeshInteger){
        .sign = n != 0,
        .size = n > UINT32_MAX ? 2u : n != 0,
        .capacity = 2,
        .small = {(uint32_t)n, (uint32_t)(n >> 32)},
    };
}

static bool is_one(const MeshInteger *n)
{
    return n->sign == 1 && n->size == 1 && digits(n)[0] == 1;
}

static MeshApiStatus copy_integer(MeshContext *ctx, const MeshInteger *n, MeshInteger *out)
{
    MeshApiStatus status = reserve(ctx, n->size, out);
#ifdef MESH_BENCH_RECOUNT
    if (status == MESH_OK && n->size)
        mesh_recount_price('b', n->size * sizeof(uint32_t), 0, n->size);
#endif
    if (status == MESH_OK)
        status = v2_charge(ctx, n->size);
    if (status == MESH_OK) {
        memcpy(mutable_digits(out), digits(n), n->size * sizeof(uint32_t));
        out->sign = n->sign;
        out->size = n->size;
    }
    return status;
}

static MeshApiStatus import_integer(MeshContext *ctx, const MeshIntegerInput *input, MeshInteger *out)
{
    if (input->sign < -1 || input->sign > 1 || (input->limb_count == 0) != (input->sign == 0) ||
        (input->limb_count && !input->limbs))
        return MESH_INVALID;
    const size_t cap = ctx->config.budget.max_coefficient_bits;
    if (input->limb_count > cap / 32 + (cap % 32 != 0)) {
        /* Lower bound without inspecting a rejected limb array. */
        const size_t lower = input->limb_count - 1;
        mesh_api_resource_failure(ctx, MESH_RESOURCE_COEFFICIENT_WIDTH,
                                  lower > SIZE_MAX / 32 ? SIZE_MAX : lower * 32 + 1, cap);
        return MESH_BUDGET;
    }
    if (input->limb_count && input->limbs[input->limb_count - 1] == 0)
        return MESH_INVALID;
    MeshApiStatus status = reserve(ctx, input->limb_count, out);
#ifdef MESH_BENCH_RECOUNT
    if (status == MESH_OK && input->limb_count)
        mesh_recount_price('b', input->limb_count * sizeof(uint32_t), 0, input->limb_count);
#endif
    if (status == MESH_OK)
        status = v2_charge(ctx, input->limb_count);
    if (status != MESH_OK)
        return status;
    if (input->limb_count) {
        memcpy(mutable_digits(out), input->limbs, input->limb_count * sizeof(uint32_t));
    }
    out->size = input->limb_count;
    out->sign = input->sign;
    return MESH_OK;
}

static int magnitude_compare(const MeshInteger *a, const MeshInteger *b)
{
    if (a->size != b->size)
        return a->size > b->size ? 1 : -1;
    const uint32_t *x = digits(a), *y = digits(b);
    for (size_t i = a->size; i-- > 0;) {
        if (x[i] != y[i])
            return x[i] > y[i] ? 1 : -1;
    }
    return 0;
}

static int signed_compare(const MeshInteger *a, const MeshInteger *b)
{
    if (a->sign != b->sign)
        return a->sign > b->sign ? 1 : -1;
    return a->sign * magnitude_compare(a, b);
}

static void subtract_digits(MeshInteger *left, const MeshInteger *right)
{
    uint32_t *a = mutable_digits(left);
    const uint32_t *b = digits(right);
    uint64_t borrow = 0;
    for (size_t i = 0; i < left->size; ++i) {
        uint64_t sub = borrow + (i < right->size ? b[i] : 0);
        borrow = (uint64_t)a[i] < sub;
        a[i] = (uint32_t)((uint64_t)a[i] - sub);
    }
    trim(left);
}

static MeshApiStatus integer_add(MeshContext *ctx, const MeshInteger *a, const MeshInteger *b,
                                 MeshInteger *out)
{
    const size_t max = a->size > b->size ? a->size : b->size;
    MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 3 * max + 1);
    if (status != MESH_OK)
        return status;
    if (!a->sign)
        return copy_integer(ctx, b, out);
    if (!b->sign)
        return copy_integer(ctx, a, out);
    if (a->sign != b->sign) {
        status = v2_charge(ctx, comparison_work(a, b));
        if (status != MESH_OK)
            return status;
        const int order = magnitude_compare(a, b);
        if (!order)
            return MESH_OK;
        status = copy_integer(ctx, order > 0 ? a : b, out);
        if (status == MESH_OK)
            status = v2_charge(ctx, comparison_work(a, b));
        if (status == MESH_OK)
            subtract_digits(out, order > 0 ? b : a);
        return status;
    }
    status = reserve(ctx, max + 1, out);
    if (status == MESH_OK)
        status = v2_charge(ctx, comparison_work(a, b));
    if (status != MESH_OK)
        return status;
    uint64_t carry = 0;
    uint32_t *p = mutable_digits(out);
    const uint32_t *x = digits(a), *y = digits(b);
    for (size_t i = 0; i < max; ++i) {
        const uint64_t sum = carry + (i < a->size ? x[i] : 0) + (i < b->size ? y[i] : 0);
        p[i] = (uint32_t)sum;
        carry = sum >> 32;
    }
    p[max] = (uint32_t)carry;
    out->size = max + (carry != 0);
    out->sign = a->sign;
    return MESH_OK;
}

static MeshApiStatus integer_mul(MeshContext *ctx, const MeshInteger *a, const MeshInteger *b,
                                 MeshInteger *out)
{
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return status;
    if (!a->sign || !b->sign)
        return v2 ? MESH_OK : mesh_api_charge(ctx, 1);
    if (is_one(a))
        return copy_integer(ctx, b, out);
    if (is_one(b))
        return copy_integer(ctx, a, out);
    size_t size, work;
    if (a->size <= 2 && b->size <= 2) {
        size = a->size + b->size;
        work = a->size * b->size + size + v2;
    } else if (!mesh_api_add_size(a->size, b->size, &size) ||
               !mesh_api_mul_size(a->size, b->size, &work) ||
               !mesh_api_add_size(work, size, &work) ||
               (v2 && !mesh_api_add_size(work, 1, &work))) {
        return MESH_BUDGET;
    }
    if (!v2)
        status = mesh_api_charge(ctx, work);
    if (status == MESH_OK)
        status = reserve(ctx, size, out);
#ifdef MESH_BENCH_RECOUNT
    if (status == MESH_OK && v2)
        mesh_recount_price('*', a->size, b->size, work);
#endif
    if (status == MESH_OK && v2)
        status = mesh_api_charge(ctx, work);
    if (status != MESH_OK)
        return status;
    const uint32_t *x = digits(a), *y = digits(b);
    uint32_t *p = mutable_digits(out);
    for (size_t i = 0; i < a->size; ++i) {
        uint64_t carry = 0;
        for (size_t j = 0; j < b->size; ++j) {
            const uint64_t product = (uint64_t)x[i] * y[j] + p[i + j] + carry;
            p[i + j] = (uint32_t)product;
            carry = product >> 32;
        }
        p[i + b->size] = (uint32_t)carry;
    }
    out->size = size;
    out->sign = a->sign * b->sign;
    trim(out);
    return MESH_OK;
}

static MeshApiStatus integer_shift(MeshContext *ctx, const MeshInteger *a, uint64_t shift, MeshInteger *out)
{
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return status;
    if (!a->sign)
        return v2 ? MESH_OK : mesh_api_charge(ctx, 1);
    const size_t bits = integer_bits(a);
    if (shift > SIZE_MAX - bits)
        return MESH_BUDGET;
    if (shift == 0)
        return copy_integer(ctx, a, out);
    const size_t word = (size_t)(shift / 32);
    const unsigned offset = (unsigned)(shift % 32);
    const size_t size = a->size + word + (offset != 0);
    status = reserve(ctx, size, out);
    if (status == MESH_OK && v2) {
        const size_t shifted_bits = bits + (size_t)shift;
        const size_t limbs = shifted_bits / 32 + (shifted_bits % 32 != 0);
#ifdef MESH_BENCH_RECOUNT
        mesh_recount_price('<', bits, (size_t)shift, 1 + a->size + limbs);
#endif
        status = mesh_api_charge(ctx, 1 + a->size + limbs);
    }
    if (status != MESH_OK)
        return status;
    const uint32_t *x = digits(a);
    uint32_t *p = mutable_digits(out);
    uint32_t carry = 0;
    for (size_t i = 0; i < a->size; ++i) {
        const uint64_t v = ((uint64_t)x[i] << offset) | carry;
        p[i + word] = (uint32_t)v;
        carry = (uint32_t)(v >> 32);
    }
    if (offset)
        p[size - 1] = carry;
    out->sign = a->sign;
    out->size = size;
    trim(out);
    return MESH_OK;
}

static void shift_right_one(MeshInteger *n)
{
    uint32_t *p = mutable_digits(n);
    uint32_t carry = 0;
    for (size_t i = n->size; i-- > 0;) {
        uint32_t next = p[i] << 31;
        p[i] = (p[i] >> 1) | carry;
        carry = next;
    }
    trim(n);
}

/* Magnitude division aligns the divisor with the top bit and removes at
 * most one shifted divisor per quotient bit. This also serves Euclid. */
static MeshApiStatus divide_magnitude(MeshContext *ctx, const MeshInteger *num, const MeshInteger *den,
                                      MeshInteger *quotient, MeshInteger *remainder)
{
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = v2 ? mesh_api_charge(ctx, 1) : MESH_OK;
    if (status != MESH_OK)
        return status;
    if (!den->size)
        return MESH_INVALID;
    const size_t a = integer_bits(num), b = integer_bits(den);
    if (a < b)
        return copy_integer(ctx, num, remainder);
    const size_t shift = a - b;
    size_t work;
    if (!mesh_api_mul_size(shift + 1, 4 * num->size + 4, &work) ||
        (v2 && !mesh_api_add_size(work, 1, &work)))
        return MESH_BUDGET;
    if (!v2)
        status = mesh_api_charge(ctx, work);
    MeshInteger div = {0};
    if (status == MESH_OK)
        status = copy_integer(ctx, num, remainder);
    if (status == MESH_OK)
        status = integer_shift(ctx, den, shift, &div);
    if (status == MESH_OK && quotient) {
        status = reserve(ctx, shift / 32 + 1, quotient);
        if (status == MESH_OK) {
            quotient->size = shift / 32 + 1;
            quotient->sign = 1;
        }
    }
#ifdef MESH_BENCH_RECOUNT
    if (status == MESH_OK && v2)
        mesh_recount_price('/', a, b, work);
#endif
    if (status == MESH_OK && v2)
        status = mesh_api_charge(ctx, work);
    if (status == MESH_OK) {
        for (size_t bit = shift + 1; bit-- > 0;) {
            if (magnitude_compare(remainder, &div) >= 0) {
                subtract_digits(remainder, &div);
                if (quotient)
                    mutable_digits(quotient)[bit / 32] |= UINT32_C(1) << (bit % 32);
            }
            shift_right_one(&div);
        }
        if (quotient)
            trim(quotient);
    }
    integer_clear(ctx, &div);
    return status;
}

static MeshApiStatus divide_exact(MeshContext *ctx, const MeshInteger *n, const MeshInteger *d,
                                  MeshInteger *out)
{
    MeshInteger remainder = {0};
    MeshApiStatus status = divide_magnitude(ctx, n, d, out, &remainder);
    if (status == MESH_OK && remainder.size)
        status = MESH_INTERNAL;
    integer_clear(ctx, &remainder);
    if (status == MESH_OK && out->size)
        out->sign = n->sign;
    return status;
}

static uint64_t short_magnitude(const MeshInteger *n)
{
    const uint32_t *p = digits(n);
    return p[0] | (n->size == 2 ? (uint64_t)p[1] << 32 : 0);
}

static MeshApiStatus reduce_fraction(MeshContext *ctx, MeshNum *n)
{
    MeshApiStatus status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (!n->numerator.sign || is_one(&n->denominator))
        integer_clear(ctx, &n->denominator);
    if (!n->denominator.sign)
        return MESH_OK;
    /* V1 prepays 128 remainders and two exact divisions. V2 charges
     * a visit and a remainder on every iteration. A normalized two-limb
     * value may still own a larger heap allocation after cancellation. */
    if (n->numerator.size <= 2 && n->denominator.size <= 2) {
        const bool v2 = mesh_api_v2(ctx);
        status = v2 ? MESH_OK : mesh_api_charge(ctx, 130);
        if (status != MESH_OK)
            return status;
        const uint64_t num = short_magnitude(&n->numerator);
        const uint64_t den = short_magnitude(&n->denominator);
        uint64_t gcd;
        if (v2) {
            uint64_t a = num, b = den;
            while (b) {
                status = mesh_api_charge(ctx, 2); /* Euclidean visit and word remainder. */
                if (status != MESH_OK)
                    return status;
                const uint64_t remainder = a % b;
                a = b;
                b = remainder;
            }
            gcd = a;
            status = mesh_api_charge(ctx, den == gcd ? 1 : 2);
            if (status != MESH_OK)
                return status;
        } else {
            gcd = mesh_num_gcd_u64(num, den);
        }
        const int sign = n->numerator.sign;
        integer_clear(ctx, &n->numerator);
        integer_clear(ctx, &n->denominator);
        n->numerator = integer_u64(num / gcd);
        n->numerator.sign = sign;
        if (den != gcd)
            n->denominator = integer_u64(den / gcd);
        return MESH_OK;
    }
    MeshInteger a = {0}, b = {0}, rem = {0};
    status = copy_integer(ctx, &n->numerator, &a);
    if (status == MESH_OK)
        status = copy_integer(ctx, &n->denominator, &b);
    while (status == MESH_OK && b.sign && !is_one(&b)) {
        status = v2_charge(ctx, 1);
        if (status == MESH_OK)
            status = divide_magnitude(ctx, &a, &b, NULL, &rem);
        if (status != MESH_OK)
            break;
        integer_clear(ctx, &a);
        a = b;
        b = rem;
        rem = (MeshInteger){0};
        if (b.size)
            b.sign = 1;
    }
    if (status == MESH_OK && !b.sign) {
        MeshInteger numerator = {0}, denominator = {0};
        status = divide_exact(ctx, &n->numerator, &a, &numerator);
        if (status == MESH_OK)
            status = divide_exact(ctx, &n->denominator, &a, &denominator);
        if (status == MESH_OK) {
            integer_clear(ctx, &n->numerator);
            integer_clear(ctx, &n->denominator);
            n->numerator = numerator;
            n->denominator = denominator;
            if (is_one(&n->denominator))
                integer_clear(ctx, &n->denominator);
        } else {
            integer_clear(ctx, &numerator);
            integer_clear(ctx, &denominator);
        }
    }
    integer_clear(ctx, &a);
    integer_clear(ctx, &b);
    integer_clear(ctx, &rem);
    return status;
}

void mesh_num_clear(MeshContext *ctx, MeshNum *value)
{
    integer_clear(ctx, &value->numerator);
    integer_clear(ctx, &value->denominator);
    *value = (MeshNum){0};
}

size_t mesh_num_bits(MeshDomain domain, const MeshNum *value)
{
    if (domain == MESH_DOMAIN_INTERVAL)
        return 64;
    const size_t a = integer_bits(&value->numerator), b = integer_bits(&value->denominator);
    return a > b ? a : b;
}

bool mesh_num_is_zero(MeshDomain domain, const MeshNum *value)
{
    if (domain == MESH_DOMAIN_INTERVAL)
        return value->interval.lower == 0 && value->interval.upper == 0;
    if (domain == MESH_DOMAIN_MINPLUS)
        return value->positive_infinity;
    return value->numerator.sign == 0;
}

static MeshApiStatus compact_integer(MeshContext *ctx, MeshInteger *n)
{
    if (!n->heap || (n->size > 2 && n->capacity <= n->size + 1))
        return MESH_OK;
    MeshInteger compact = {0};
    MeshApiStatus status = copy_integer(ctx, n, &compact);
    if (status == MESH_OK) {
        integer_clear(ctx, n);
        *n = compact;
    } else {
        integer_clear(ctx, &compact);
    }
    return status;
}

static MeshApiStatus check_width(MeshContext *ctx, MeshDomain domain, const MeshNum *value)
{
    const size_t bits = mesh_num_bits(domain, value);
    const size_t limit = ctx->config.budget.max_coefficient_bits;
    if (bits <= limit)
        return MESH_OK;
    mesh_api_resource_failure(ctx, MESH_RESOURCE_COEFFICIENT_WIDTH, bits, limit);
    return MESH_BUDGET;
}

static MeshApiStatus finish(MeshContext *ctx, MeshDomain domain, MeshApiStatus status, MeshNum *value,
                            MeshNum *out)
{
    if (status == MESH_OK)
        status = check_width(ctx, domain, value);
    if (status == MESH_OK)
        status = compact_integer(ctx, &value->numerator);
    if (status == MESH_OK)
        status = compact_integer(ctx, &value->denominator);
    if (status == MESH_OK)
        *out = *value;
    else
        mesh_num_clear(ctx, value);
    return status;
}

static bool exact_domain(MeshDomain domain)
{
    return domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_NAT || domain == MESH_DOMAIN_Q ||
           domain == MESH_DOMAIN_MINPLUS || domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_GF2;
}

static bool rational_domain(MeshDomain domain)
{
    return domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS;
}

static bool bit_domain(MeshDomain domain)
{
    return domain == MESH_DOMAIN_GF2 || domain == MESH_DOMAIN_BOOL;
}

static MeshApiStatus check_rounding(MeshContext *ctx)
{
    if (!mesh_api_v2(ctx))
        return mesh_interval_supports_rounding() ? MESH_OK : MESH_GUARANTEE;
    bool supported;
    MeshApiStatus status = mesh_api_from_core(mesh_interval_metered_support(ctx, &supported));
    if (status != MESH_OK)
        return status;
    return supported ? MESH_OK : MESH_GUARANTEE;
}

static MeshApiStatus check_interval(MeshContext *ctx, MeshFpInterval x, MeshApiStatus invalid)
{
    if (!mesh_api_v2(ctx))
        return mesh_interval_is_finite(x) && x.lower <= x.upper ? MESH_OK : invalid;
    bool finite;
    MeshApiStatus status = mesh_api_from_core(mesh_interval_metered_finite(ctx, x, &finite));
    if (status != MESH_OK || !finite)
        return status != MESH_OK ? status : invalid;
    status = mesh_api_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    return x.lower <= x.upper ? MESH_OK : invalid;
}

MeshApiStatus mesh_num_import(MeshContext *ctx, MeshDomain domain, const MeshNumberInput *input,
                              MeshNum *out)
{
    MeshApiStatus status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (domain == MESH_DOMAIN_INTERVAL) {
        const MeshFpInterval x = {input->interval.lower, input->interval.upper};
        status = check_interval(ctx, x, MESH_INVALID);
        if (status != MESH_OK)
            return status;
        if (input->positive_infinity)
            return MESH_INVALID;
        status = check_rounding(ctx);
        if (status == MESH_OK && !mesh_api_v2(ctx))
            status = mesh_api_charge(ctx, 4);
        MeshNum value = {.interval = input->interval};
        return finish(ctx, domain, status, &value, out);
    }
    if (!exact_domain(domain))
        return MESH_UNSUPPORTED;
    MeshNum value = {0};
    if (input->positive_infinity) {
        if (domain != MESH_DOMAIN_MINPLUS)
            return MESH_INVALID;
        value.positive_infinity = true;
        return finish(ctx, domain, mesh_api_charge(ctx, 1), &value, out);
    }
    if (input->denominator.sign < 0 ||
        (!rational_domain(domain) && (input->denominator.sign || input->denominator.limb_count)))
        return MESH_INVALID;
    status = import_integer(ctx, &input->numerator, &value.numerator);
    if (status == MESH_OK)
        status = import_integer(ctx, &input->denominator, &value.denominator);
    if (status == MESH_OK && ((domain == MESH_DOMAIN_NAT && value.numerator.sign < 0) ||
                              (bit_domain(domain) && value.numerator.sign && !is_one(&value.numerator))))
        status = MESH_INVALID;
    if (status == MESH_OK)
        status = check_width(ctx, domain, &value);
    if (status == MESH_OK && rational_domain(domain))
        status = reduce_fraction(ctx, &value);
    return finish(ctx, domain, status, &value, out);
}

static MeshApiStatus integer_number(MeshContext *ctx, MeshDomain domain, MeshInteger n, MeshNum *out)
{
    if (domain == MESH_DOMAIN_INTERVAL) {
        MeshNum value = {.numerator = n};
        MeshInterval interval;
        MeshApiStatus status = mesh_num_enclose(ctx, &value, &interval);
        value = (MeshNum){.interval = {0, 0}};
        if (status == MESH_OK)
            value.interval = interval;
        return finish(ctx, domain, status, &value, out);
    }
    if (!exact_domain(domain))
        return MESH_UNSUPPORTED;
    if ((domain == MESH_DOMAIN_NAT && n.sign < 0) || (bit_domain(domain) && n.sign && !is_one(&n)))
        return MESH_INVALID;
    MeshNum value = {.numerator = n};
    return finish(ctx, domain, mesh_api_charge(ctx, 1), &value, out);
}

MeshApiStatus mesh_num_i64(MeshContext *ctx, MeshDomain domain, int64_t value, MeshNum *out)
{
    MeshInteger n = integer_u64(value < 0 ? UINT64_C(0) - (uint64_t)value : (uint64_t)value);
    if (value < 0)
        n.sign = -1;
    return integer_number(ctx, domain, n, out);
}

MeshApiStatus mesh_num_u64(MeshContext *ctx, MeshDomain domain, uint64_t value, MeshNum *out)
{
    return integer_number(ctx, domain, integer_u64(value), out);
}

MeshApiStatus mesh_num_copy(MeshContext *ctx, const MeshNum *value, MeshNum *out)
{
    MeshApiStatus status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    MeshNum copy = {.interval = value->interval, .positive_infinity = value->positive_infinity};
    status = copy_integer(ctx, &value->numerator, &copy.numerator);
    if (status == MESH_OK)
        status = copy_integer(ctx, &value->denominator, &copy.denominator);
    if (status == MESH_OK)
        *out = copy;
    else
        mesh_num_clear(ctx, &copy);
    return status;
}

MeshApiStatus mesh_num_get_i64(MeshDomain domain, const MeshNum *value, int64_t *out)
{
    if (!exact_domain(domain))
        return MESH_UNSUPPORTED;
    if (value->positive_infinity || value->denominator.sign || value->numerator.size > 2)
        return MESH_RANGE;
    const MeshInteger *n = &value->numerator;
    const uint32_t *p = digits(n);
    const uint64_t magnitude = (n->size ? p[0] : 0) | (n->size == 2 ? (uint64_t)p[1] << 32 : 0);
    if (magnitude > (uint64_t)INT64_MAX + (n->sign < 0))
        return MESH_RANGE;
    *out = n->sign < 0 ? -(int64_t)(magnitude - 1) - 1 : (int64_t)magnitude;
    return MESH_OK;
}

static const MeshInteger *denominator(const MeshNum *n, const MeshInteger *one)
{
    return n->denominator.sign ? &n->denominator : one;
}

static MeshApiStatus rational_compute(MeshContext *ctx, const MeshNum *a, const MeshNum *b, char operation,
                                      MeshNum *out)
{
    const MeshInteger one = integer_u64(1);
    const MeshInteger *ad = denominator(a, &one), *bd = denominator(b, &one);
    MeshInteger left = {0}, right = {0};
    MeshApiStatus status;
    if (operation == '+') {
        status = integer_mul(ctx, &a->numerator, bd, &left);
        if (status == MESH_OK)
            status = integer_mul(ctx, &b->numerator, ad, &right);
        if (status == MESH_OK)
            status = integer_add(ctx, &left, &right, &out->numerator);
    } else {
        status = integer_mul(ctx, &a->numerator, operation == '*' ? &b->numerator : bd, &out->numerator);
    }
    if (status == MESH_OK)
        status = integer_mul(ctx, ad, operation == '/' ? &b->numerator : bd, &out->denominator);
    if (status == MESH_OK && out->denominator.sign < 0) {
        out->denominator.sign = 1;
        out->numerator.sign = -out->numerator.sign;
    }
    if (status == MESH_OK)
        status = reduce_fraction(ctx, out);
    integer_clear(ctx, &left);
    integer_clear(ctx, &right);
    return status;
}

static MeshApiStatus interval_compute(MeshContext *ctx, const MeshNum *a, const MeshNum *b, char operation,
                                      MeshNum *out)
{
    const bool v2 = mesh_api_v2(ctx);
    MeshApiStatus status = check_rounding(ctx);
    if (status == MESH_OK && !v2)
        status = mesh_api_charge(ctx, 32);
    if (status != MESH_OK)
        return status;
    MeshFpInterval x = {a->interval.lower, a->interval.upper};
    MeshFpInterval y = {b->interval.lower, b->interval.upper};
    MeshFpInterval r;
    if (operation == '+') {
        if (v2)
            status = mesh_api_from_core(mesh_interval_metered_add(ctx, x, y, &r));
        else
            r = mesh_interval_add(x, y);
    } else if (operation == '*') {
        if (v2)
            status = mesh_api_from_core(mesh_interval_metered_multiply(ctx, x, y, &r));
        else
            r = mesh_interval_multiply(x, y);
    } else {
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (y.upper < 0) {
            status = v2_charge(ctx, 4);
            if (status != MESH_OK)
                return status;
            x = (MeshFpInterval){-x.upper, -x.lower};
            y = (MeshFpInterval){-y.upper, -y.lower};
        }
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (!(y.lower > 0))
            return MESH_GUARANTEE;
        if (v2)
            status = mesh_api_from_core(mesh_interval_metered_divide(ctx, x, y, &r));
        else
            r = mesh_interval_divide_positive(x, y);
    }
    if (status == MESH_OK)
        status = check_interval(ctx, r, MESH_RANGE);
    if (status != MESH_OK)
        return status;
    out->interval = (MeshInterval){r.lower, r.upper};
    return MESH_OK;
}

MeshApiStatus mesh_num_compare(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                               int *out)
{
    MeshApiStatus status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 8);
    if (status != MESH_OK)
        return status;
    if (domain == MESH_DOMAIN_INTERVAL) {
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (a->interval.upper < b->interval.lower) {
            *out = -1;
            return MESH_OK;
        }
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (a->interval.lower > b->interval.upper) {
            *out = 1;
            return MESH_OK;
        }
        /* Overlapping intervals compare equal only for identical points. */
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (a->interval.lower != a->interval.upper)
            return MESH_GUARANTEE;
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (a->interval.lower != b->interval.upper)
            return MESH_GUARANTEE;
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (b->interval.lower != b->interval.upper)
            return MESH_GUARANTEE;
        *out = 0;
    } else if (a->positive_infinity || b->positive_infinity) {
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        *out = (int)a->positive_infinity - (int)b->positive_infinity;
    } else {
        const MeshInteger one = integer_u64(1);
        MeshInteger left = {0}, right = {0};
        const MeshInteger *x = &a->numerator, *y = &b->numerator;
        if (a->denominator.sign || b->denominator.sign) {
            status = integer_mul(ctx, x, denominator(b, &one), &left);
            if (status == MESH_OK)
                status = integer_mul(ctx, y, denominator(a, &one), &right);
            x = &left;
            y = &right;
        }
        if (status == MESH_OK)
            status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? comparison_work(x, y) : x->size + y->size);
        if (status == MESH_OK)
            *out = signed_compare(x, y);
        integer_clear(ctx, &left);
        integer_clear(ctx, &right);
    }
    return status;
}

static MeshApiStatus compute(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                             char operation, MeshNum *out)
{
    MeshNum r = {0};
    MeshApiStatus status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (domain == MESH_DOMAIN_INTERVAL) {
        status = interval_compute(ctx, a, b, operation, &r);
    } else if (bit_domain(domain)) {
        status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 3 : 1);
        if (status != MESH_OK)
            return status;
        const bool x = a->numerator.sign != 0, y = b->numerator.sign != 0;
        const bool result = operation == '*' ? x && y : domain == MESH_DOMAIN_GF2 ? x != y : x || y;
        r.numerator = integer_u64(result);
    } else if (domain == MESH_DOMAIN_MINPLUS && operation == '+') {
        int order;
        status = mesh_num_compare(ctx, domain, a, b, &order);
        if (status == MESH_OK)
            status = mesh_num_copy(ctx, order <= 0 ? a : b, &r);
    } else if (domain == MESH_DOMAIN_MINPLUS && (a->positive_infinity || b->positive_infinity)) {
        r.positive_infinity = true;
        status = mesh_api_charge(ctx, 1);
    } else if (domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS) {
        status = rational_compute(ctx, a, b, domain == MESH_DOMAIN_MINPLUS ? '+' : operation, &r);
    } else if (domain == MESH_DOMAIN_NAT || domain == MESH_DOMAIN_Z) {
        status = operation == '+' ? integer_add(ctx, &a->numerator, &b->numerator, &r.numerator)
                                  : integer_mul(ctx, &a->numerator, &b->numerator, &r.numerator);
        if (status == MESH_OK && domain == MESH_DOMAIN_NAT && r.numerator.sign < 0)
            status = MESH_RANGE;
    } else {
        status = MESH_UNSUPPORTED;
    }
    return finish(ctx, domain, status, &r, out);
}

MeshApiStatus mesh_num_add(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                           MeshNum *out)
{
    return compute(ctx, domain, a, b, '+', out);
}

MeshApiStatus mesh_num_mul(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                           MeshNum *out)
{
    return compute(ctx, domain, a, b, '*', out);
}

static MeshNum negated(const MeshNum *a)
{
    MeshNum value = *a;
    value.numerator.sign = -value.numerator.sign;
    value.interval = (MeshInterval){-value.interval.upper, -value.interval.lower};
    return value;
}

MeshApiStatus mesh_num_sub(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                           MeshNum *out)
{
    if (domain == MESH_DOMAIN_MINPLUS || domain == MESH_DOMAIN_BOOL)
        return MESH_UNSUPPORTED;
    MeshApiStatus status = v2_charge(ctx, domain == MESH_DOMAIN_INTERVAL ? 2 : 1);
    if (status != MESH_OK)
        return status;
    MeshNum negative = negated(b);
    return compute(ctx, domain, a, &negative, '+', out);
}

MeshApiStatus mesh_num_div(MeshContext *ctx, MeshDomain domain, const MeshNum *a, const MeshNum *b,
                           MeshNum *out)
{
    MeshApiStatus status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL)
        return MESH_UNSUPPORTED;
    if (domain == MESH_DOMAIN_INTERVAL) {
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (b->interval.lower == 0) {
            status = v2_charge(ctx, 1);
            if (status != MESH_OK)
                return status;
            if (b->interval.upper == 0)
                return MESH_INVALID;
        }
    } else if (mesh_num_is_zero(domain, b)) {
        return MESH_INVALID;
    }
    return compute(ctx, domain, a, b, '/', out);
}

MeshApiStatus mesh_num_neg(MeshContext *ctx, MeshDomain domain, const MeshNum *a, MeshNum *out)
{
    if (domain == MESH_DOMAIN_GF2)
        return mesh_num_copy(ctx, a, out);
    if (domain != MESH_DOMAIN_Z && domain != MESH_DOMAIN_Q && domain != MESH_DOMAIN_INTERVAL) {
        return MESH_UNSUPPORTED;
    }
    MeshApiStatus status = v2_charge(ctx, domain == MESH_DOMAIN_INTERVAL ? 2 : 1);
    if (status != MESH_OK)
        return status;
    const MeshNum negative = negated(a);
    return mesh_num_copy(ctx, &negative, out);
}

MeshApiStatus mesh_num_pow(MeshContext *ctx, MeshDomain domain, const MeshNum *a, uint64_t power,
                           MeshNum *out)
{
    if (bit_domain(domain)) {
        return power ? mesh_num_copy(ctx, a, out) : mesh_num_u64(ctx, domain, 1, out);
    }
    if ((domain == MESH_DOMAIN_NAT || domain == MESH_DOMAIN_Z || domain == MESH_DOMAIN_Q) &&
        mesh_num_bits(domain, a) <= 1) {
        if (!power) return mesh_num_i64(ctx, domain, 1, out);
        if (!a->numerator.sign) return mesh_num_i64(ctx, domain, 0, out);
        return mesh_num_i64(ctx, domain, (power & 1) ? a->numerator.sign : 1, out);
    }
    MeshNum value = {0}, base = {0};
    MeshApiStatus status = mesh_num_i64(ctx, domain, domain == MESH_DOMAIN_MINPLUS ? 0 : 1, &value);
    if (status == MESH_OK && power)
        status = mesh_num_copy(ctx, a, &base);
    while (status == MESH_OK && power) {
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            break;
        MeshNum next = {0};
        if (power & 1) {
            status = mesh_num_mul(ctx, domain, &value, &base, &next);
            mesh_num_clear(ctx, &value);
            value = next;
        }
        power >>= 1;
        if (status == MESH_OK && power) {
            next = (MeshNum){0};
            status = mesh_num_mul(ctx, domain, &base, &base, &next);
            mesh_num_clear(ctx, &base);
            base = next;
        }
    }
    mesh_num_clear(ctx, &base);
    return finish(ctx, domain, status, &value, out);
}

MeshApiStatus mesh_num_shift(MeshContext *ctx, const MeshNum *value, uint64_t shift, MeshNum *out)
{
    const size_t bits = integer_bits(&value->numerator), cap = ctx->config.budget.max_coefficient_bits;
    if (bits && (bits > cap || shift > cap - bits))
        return MESH_BUDGET;
    MeshNum r = {0};
    MeshApiStatus status = integer_shift(ctx, &value->numerator, shift, &r.numerator);
    if (status == MESH_OK)
        status = copy_integer(ctx, &value->denominator, &r.denominator);
    if (status == MESH_OK)
        status = reduce_fraction(ctx, &r);
    return finish(ctx, MESH_DOMAIN_Q, status, &r, out);
}

/* Enclose a positive magnitude divided by 2^(bit length-1) using the
 * leading 53 bits. The truncation bound is one unit in the last place. */
static MeshApiStatus mantissa(MeshContext *ctx, const MeshInteger *n, size_t bits, MeshFpInterval *out)
{
    const size_t take = bits > 53 ? 53 : bits;
    const size_t skipped = bits - take, words = skipped / 32;
    const uint32_t *p = digits(n);
    const size_t high = (bits - 1) / 32;
    /* The leading 53 bits intersect at most three limbs. */
    MeshApiStatus status = v2_charge(ctx, 5 * (high - words) + 6);
    if (status != MESH_OK)
        return status;
    uint64_t top = p[high];
    const unsigned offset = (unsigned)(skipped % 32);
    if (high == words) {
        top >>= offset;
    } else {
        for (size_t i = high; --i > words;)
            top = (top << 32) | p[i];
        top = (top << (32 - offset)) | (p[words] >> offset);
    }
    bool nonzero_tail = false;
    for (size_t i = 0; i < words && !nonzero_tail; ++i) {
        /* Scan one four-byte chunk at a time up to the first nonzero word. */
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        nonzero_tail = p[i] != 0;
    }
    if (skipped % 32) {
        const uint32_t mask = (UINT32_C(1) << (skipped % 32)) - 1;
        nonzero_tail |= (p[words] & mask) != 0;
    }
    const int exponent = 1 - (int)take;
    *out = (MeshFpInterval){scalbn((double)top, exponent), scalbn((double)(top + nonzero_tail), exponent)};
    return MESH_OK;
}

static MeshApiStatus finite_binary64_magnitude(MeshContext *ctx, const MeshInteger *numerator,
                                               const MeshInteger *divisor)
{
    /* Test numerator + (divisor << 971) <= divisor << 1024. Stream
     * the shifts, addition and comparison of the low words together.
     * A final carry always exceeds the right side. */
    size_t words;
    if (!mesh_api_add_size(divisor->size, 32, &words) || numerator->size > words)
        return MESH_RANGE;
    const uint32_t *n = digits(numerator), *d = digits(divisor);
    size_t work = words;
    if (mesh_api_v2(ctx)) {
        /* The shift by 971 adds 30 whole limbs and 11 bits. Every
         * primitive below is unconditional with no temporary allocation.
         * reserve() caps input limbs at SIZE_MAX/32. For m input limbs,
         * at most 6m + 133 units plus two m-word mantissa scans fit the
         * scalar conversion bound (8m + 1024). */
        const size_t m = divisor->size;
        const size_t low_words = m + 30 + (d[m - 1] >> 21 != 0);
        const size_t sum_words = numerator->size > low_words ? numerator->size : low_words;
        work = (1 + m + low_words) + (1 + m + words) + (1 + sum_words) + (1 + words) + 1;
    }
    MeshApiStatus status = mesh_api_charge(ctx, work);
    if (status != MESH_OK)
        return status;
    uint64_t carry = 0;
    bool exceeds = false;
    for (size_t i = 0; i < words; ++i) {
        const uint32_t high = i >= 32 ? d[i - 32] : 0;
        uint32_t low = 0;
        if (i >= 30 && i - 30 < divisor->size)
            low = d[i - 30] << 11;
        if (i >= 31 && i - 31 < divisor->size)
            low |= d[i - 31] >> 21;
        const uint32_t word = i < numerator->size ? n[i] : 0;
        const uint64_t sum = (uint64_t)word + low + carry;
        carry = sum >> 32;
        if ((uint32_t)sum != high)
            exceeds = (uint32_t)sum > high;
    }
    if (carry)
        exceeds = true;
    return exceeds ? MESH_RANGE : MESH_OK;
}

MeshApiStatus mesh_num_enclose(MeshContext *ctx, const MeshNum *v, MeshInterval *out)
{
    if (v->positive_infinity)
        return MESH_RANGE;
    MeshApiStatus status = check_rounding(ctx);
    if (status == MESH_OK)
        status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 : 128 + v->numerator.size + v->denominator.size);
    if (status != MESH_OK)
        return status;
    const MeshInteger one = integer_u64(1);
    const MeshInteger *d = denominator(v, &one);
    const size_t a = integer_bits(&v->numerator), b = integer_bits(d);
    if (!a) {
        *out = (MeshInterval){0, 0};
        return MESH_OK;
    }
    if (a > b && a - b > 1024)
        return MESH_RANGE;
    const bool tiny = b > a && b - a > 1076;
    const int scale = tiny ? -1077 : a >= b ? (int)(a - b) : -(int)(b - a);
    MeshFpInterval left, right = {0};
    status = mantissa(ctx, &v->numerator, a, &left);
    if (status == MESH_OK)
        status = mantissa(ctx, d, b, &right);
    if (status != MESH_OK)
        return status;
    MeshFpInterval ratio;
    if (mesh_api_v2(ctx))
        status = mesh_api_from_core(mesh_interval_metered_divide(ctx, left, right, &ratio));
    else
        ratio = mesh_interval_divide_positive(left, right);
    if (status == MESH_OK)
        status = v2_charge(ctx, tiny ? 1 : 3);
    if (status != MESH_OK)
        return status;
    double lower, upper;
    if (tiny) {
        lower = 0;
        upper = nextafter(0, INFINITY);
    } else {
        lower = scalbn(ratio.lower, scale);
        upper = scalbn(ratio.upper, scale);
        if (scale < -1021) {
            status = v2_charge(ctx, 3);
            if (status != MESH_OK)
                return status;
            lower = fmax(0.0, nextafter(lower, -INFINITY));
            upper = nextafter(upper, INFINITY);
        }
    }
    status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (!isfinite(lower))
        return MESH_RANGE;
    status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (!isfinite(upper)) {
        /* Outward rounding can saturate even when the quotient is finite. */
        status = finite_binary64_magnitude(ctx, &v->numerator, d);
        if (status != MESH_OK)
            return status;
        upper = DBL_MAX;
    }
    status = v2_charge(ctx, 1);
    if (status != MESH_OK)
        return status;
    if (v->numerator.sign < 0) {
        status = v2_charge(ctx, 2);
        if (status != MESH_OK)
            return status;
        *out = (MeshInterval){-upper, -lower};
    } else {
        *out = (MeshInterval){lower, upper};
    }
    return MESH_OK;
}

bool mesh_num_f64_bound(size_t bits, size_t *work, size_t *scratch)
{
    const size_t words = bits / 32 + 36; /* Allow a shift of up to 1074 bits. */
    return mesh_api_mul_size(words, 512, work) &&
           mesh_api_mul_size(words, 4 * sizeof(uint32_t), scratch);
}

MeshApiStatus mesh_num_to_f64(MeshContext *ctx, MeshDomain domain, const MeshNum *value, double *out)
{
    if (sizeof(double) != 8)
        return MESH_GUARANTEE;
    MeshApiStatus status = check_rounding(ctx);
    if (status == MESH_OK)
        status = mesh_api_charge(ctx, mesh_api_v2(ctx) ? 1 :
                                     128 + 2 * (value->numerator.size + value->denominator.size));
    if (status != MESH_OK)
        return status;
    if (domain == MESH_DOMAIN_INTERVAL) {
        status = v2_charge(ctx, 1);
        if (status != MESH_OK)
            return status;
        if (value->interval.lower != value->interval.upper)
            return MESH_GUARANTEE;
        *out = value->interval.lower;
        return MESH_OK;
    }
    if (value->positive_infinity)
        return MESH_RANGE;

    const MeshInteger one = integer_u64(1);
    const MeshInteger *numerator = &value->numerator;
    const MeshInteger *divisor = denominator(value, &one);
    const size_t a = integer_bits(numerator), b = integer_bits(divisor);
    const bool negative = numerator->sign < 0;
    if (!a || (b > a && b - a > 1075)) {
        *out = negative ? -0.0 : 0.0;
        return MESH_OK;
    }
    if (a > b && a - b > 1024)
        return MESH_RANGE;

    /* The bit lengths locate the leading bit within one position. Divide
     * using the smaller candidate spacing, clamped to the subnormal spacing. */
    const int bit_delta = a >= b ? (int)(a - b) : -(int)(b - a);
    int spacing = bit_delta - 53;
    if (spacing < -1074)
        spacing = -1074;
    MeshInteger shifted = {0}, quotient = {0}, remainder = {0}, twice = {0};
    if (spacing < 0) {
        status = integer_shift(ctx, numerator, (uint64_t)-spacing, &shifted);
        numerator = &shifted;
    } else if (spacing > 0) {
        status = integer_shift(ctx, divisor, (uint64_t)spacing, &shifted);
        divisor = &shifted;
    }
    if (status == MESH_OK)
        status = divide_magnitude(ctx, numerator, divisor, &quotient, &remainder);
    if (status == MESH_OK) {
        uint64_t significand = quotient.small[0] | ((uint64_t)quotient.small[1] << 32);
        if (significand >= (UINT64_C(1) << 53)) {
            /* Recover the correct spacing using the discarded quotient bit
             * and the original exact remainder, avoiding double rounding. */
            const bool halfway_or_more = (significand & 1u) != 0;
            significand >>= 1;
            ++spacing;
            if (halfway_or_more && (remainder.size || (significand & 1u)))
                ++significand;
        } else if (remainder.size) {
            status = integer_shift(ctx, &remainder, 1, &twice);
            if (status == MESH_OK)
                status = v2_charge(ctx, comparison_work(&twice, divisor));
            if (status == MESH_OK) {
                const int comparison = magnitude_compare(&twice, divisor);
                if (comparison > 0 || (comparison == 0 && (significand & 1u)))
                    ++significand;
            }
        }
        if (status == MESH_OK) {
            if (spacing > 971 || (spacing == 971 && significand == (UINT64_C(1) << 53))) {
                status = MESH_RANGE;
            } else {
                const double magnitude = scalbn((double)significand, spacing);
                *out = negative ? -magnitude : magnitude;
            }
        }
    }
    integer_clear(ctx, &twice);
    integer_clear(ctx, &remainder);
    integer_clear(ctx, &quotient);
    integer_clear(ctx, &shifted);
    return status;
}

bool mesh_num_bound(MeshDomain domain, size_t bits, size_t *work, size_t *scratch)
{
    if (domain == MESH_DOMAIN_INTERVAL || bit_domain(domain)) {
        *work = 256;
        *scratch = 0;
        return true;
    }
    const size_t words = bits / 32 + 2;
    size_t result, cost;
    if (!mesh_api_mul_size(words, words, &cost) || !mesh_api_mul_size(cost, 48, &result))
        return false;
    /* For B <= 31 a rational cross-sum fits 2B+1 bits. Consecutive
     * Fibonacci numbers maximize Euclidean steps. F76 > 2^51 and
     * F93 > 2^63, so even including an initial swap, allow 76 or 93
     * visits at two units each, plus 38 for products, sum and division.
     * The old 192-unit floor is insufficient for near-word operands. */
    if (rational_domain(domain) && bits > 25 && bits <= 31)
        result = 224;
    if (rational_domain(domain) && bits > 31) {
        if (!mesh_api_mul_size(words, bits, &cost) || !mesh_api_mul_size(cost, 128, &cost) ||
            !mesh_api_add_size(result, cost, &result))
            return false;
    }
    *work = result;
    return mesh_api_mul_size(words, 32 * sizeof(uint32_t), scratch);
}

bool mesh_num_heap_bound(MeshDomain domain, size_t bits, size_t count, size_t *bytes)
{
    if (bits <= 64 || domain == MESH_DOMAIN_INTERVAL || bit_domain(domain)) {
        *bytes = 0;
        return true;
    }
    const size_t words_with_padding = bits / 32 + (bits % 32 != 0) + 1;
    size_t per;
    return mesh_api_mul_size(words_with_padding, sizeof(uint32_t) * (rational_domain(domain) ? 2u : 1u),
                             &per) &&
           mesh_api_mul_size(per, count, bytes);
}

size_t mesh_num_heap_bytes(const MeshNum *value)
{
    return ((value->numerator.heap ? value->numerator.capacity : 0) +
            (value->denominator.heap ? value->denominator.capacity : 0)) *
           sizeof(uint32_t);
}
