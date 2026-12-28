/* Enclose operations on binary64 endpoints. Keep the directed bounds intact even when a nearest
 * representable result would appear sufficient. */
#include "core/interval.h"
#include "core/execution.h"

#include <fenv.h>
#include <float.h>
#include <math.h>

bool mesh_interval_supports_rounding(void)
{
#if defined(__FAST_MATH__) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__ > 0)
    return false;
#else
    if (FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 ||
        DBL_MIN_EXP != -1021 || FLT_EVAL_METHOD != 0 || fegetround() != FE_TONEAREST) {
        return false;
    }
    /* Use runtime operands to detect flushing of subnormal values. */
    volatile double smallest_normal = DBL_MIN;
    volatile double half = 0.5;
    volatile double subnormal = smallest_normal * half;
    return subnormal * 2.0 == DBL_MIN;
#endif
}

MeshFpInterval mesh_interval_point(double value)
{
    return (MeshFpInterval){ value, value };
}

static bool equals_point(MeshFpInterval interval, double value)
{
    return interval.lower == value && interval.upper == value;
}

bool mesh_interval_is_finite(MeshFpInterval interval)
{
    return isfinite(interval.lower) && isfinite(interval.upper);
}

MeshFpInterval mesh_interval_add(MeshFpInterval left, MeshFpInterval right)
{
    if (equals_point(left, 0.0)) {
        return right;
    }
    if (equals_point(right, 0.0)) {
        return left;
    }
    return (MeshFpInterval){
        nextafter(left.lower + right.lower, -INFINITY),
        nextafter(left.upper + right.upper, INFINITY),
    };
}

MeshFpInterval mesh_interval_multiply(MeshFpInterval left, MeshFpInterval right)
{
    if (equals_point(left, 0.0) || equals_point(right, 0.0)) {
        return mesh_interval_point(0.0);
    }
    if (equals_point(left, 1.0)) {
        return right;
    }
    if (equals_point(right, 1.0)) {
        return left;
    }

    /* With arbitrary signs, use all four corners of the input intervals. */
    const double ll = left.lower * right.lower;
    const double lu = left.lower * right.upper;
    const double ul = left.upper * right.lower;
    const double uu = left.upper * right.upper;
    return (MeshFpInterval){
        nextafter(fmin(fmin(ll, lu), fmin(ul, uu)), -INFINITY),
        nextafter(fmax(fmax(ll, lu), fmax(ul, uu)), INFINITY),
    };
}

/* With nonnegative inputs, monotonicity requires only two products. */
MeshFpInterval mesh_interval_multiply_nonnegative(MeshFpInterval left, MeshFpInterval right)
{
    if (equals_point(left, 0.0) || equals_point(right, 0.0)) {
        return mesh_interval_point(0.0);
    }
    if (equals_point(left, 1.0)) {
        return right;
    }
    if (equals_point(right, 1.0)) {
        return left;
    }
    return (MeshFpInterval){
        fmax(0.0, nextafter(left.lower * right.lower, -INFINITY)),
        nextafter(left.upper * right.upper, INFINITY),
    };
}

MeshFpInterval mesh_interval_divide_positive(MeshFpInterval numerator, MeshFpInterval denominator)
{
    if (equals_point(numerator, 0.0) || equals_point(denominator, 1.0)) {
        return numerator;
    }
    /* A positive denominator preserves order in the numerator. The sign of
     * each numerator endpoint determines which denominator extremum to use. */
    const double lower_divisor = numerator.lower < 0 ? denominator.lower : denominator.upper;
    const double upper_divisor = numerator.upper < 0 ? denominator.upper : denominator.lower;
    return (MeshFpInterval){
        nextafter(numerator.lower / lower_divisor, -INFINITY),
        nextafter(numerator.upper / upper_divisor, INFINITY),
    };
}

MeshFpInterval mesh_interval_from_count(uint64_t count)
{
    const double rounded = (double)count;
    if (count <= (UINT64_C(1) << 53)) {
        return mesh_interval_point(rounded);
    }
    return (MeshFpInterval){ nextafter(rounded, -INFINITY), nextafter(rounded, INFINITY) };
}

MeshStatus mesh_interval_metered_support(const void *meter, bool *result)
{
    if (meter == NULL) {
        *result = mesh_interval_supports_rounding();
        return MESH_STATUS_OK;
    }
#if defined(__FAST_MATH__) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__ > 0)
    (void)meter;
    *result = false;
#else
    if (FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 ||
        DBL_MIN_EXP != -1021 || FLT_EVAL_METHOD != 0) {
        *result = false;
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    if (fegetround() != FE_TONEAREST) {
        *result = false;
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 3);
    volatile double smallest_normal = DBL_MIN;
    volatile double half = 0.5;
    volatile double subnormal = smallest_normal * half;
    *result = subnormal * 2.0 == DBL_MIN;
#endif
    return MESH_STATUS_OK;
}

static MeshStatus metered_equals(const void *meter, MeshFpInterval x, double v, bool *result)
{
    MESH_CORE_WORK(meter, 1);
    if (x.lower != v) {
        *result = false;
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    *result = x.upper == v;
    return MESH_STATUS_OK;
}

MeshStatus mesh_interval_metered_finite(const void *meter, MeshFpInterval x, bool *result)
{
    if (meter == NULL) {
        *result = mesh_interval_is_finite(x);
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    if (!isfinite(x.lower)) {
        *result = false;
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 1);
    *result = isfinite(x.upper);
    return MESH_STATUS_OK;
}

MeshStatus mesh_interval_metered_add(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                    MeshFpInterval *result)
{
    if (meter == NULL) {
        *result = mesh_interval_add(a, b);
        return MESH_STATUS_OK;
    }
    bool equal;
    MeshStatus status = metered_equals(meter, a, 0.0, &equal);
    if (status != MESH_STATUS_OK || equal) {
        *result = b;
        return status;
    }
    status = metered_equals(meter, b, 0.0, &equal);
    if (status != MESH_STATUS_OK || equal) {
        *result = a;
        return status;
    }
    MESH_CORE_WORK(meter, 4); /* Two additions and outward endpoint adjustments. */
    *result = (MeshFpInterval){ nextafter(a.lower + b.lower, -INFINITY),
                               nextafter(a.upper + b.upper, INFINITY) };
    return MESH_STATUS_OK;
}

static MeshStatus metered_multiply(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                   bool nonnegative, MeshFpInterval *result)
{
    if (meter == NULL) {
        *result = nonnegative ? mesh_interval_multiply_nonnegative(a, b) : mesh_interval_multiply(a, b);
        return MESH_STATUS_OK;
    }
    bool equal;
    MeshStatus status = metered_equals(meter, a, 0.0, &equal);
    if (status != MESH_STATUS_OK) {
        return status;
    }
    if (!equal) {
        status = metered_equals(meter, b, 0.0, &equal);
    }
    if (status != MESH_STATUS_OK || equal) {
        *result = mesh_interval_point(0.0);
        return status;
    }
    status = metered_equals(meter, a, 1.0, &equal);
    if (status != MESH_STATUS_OK || equal) {
        *result = b;
        return status;
    }
    status = metered_equals(meter, b, 1.0, &equal);
    if (status != MESH_STATUS_OK || equal) {
        *result = a;
        return status;
    }
    if (nonnegative) {
        MESH_CORE_WORK(meter, 5);
        *result = (MeshFpInterval){ fmax(0.0, nextafter(a.lower * b.lower, -INFINITY)),
                                   nextafter(a.upper * b.upper, INFINITY) };
    } else {
        MESH_CORE_WORK(meter, 12); /* Four products, six extrema, two outward adjustments. */
        const double ll = a.lower * b.lower, lu = a.lower * b.upper;
        const double ul = a.upper * b.lower, uu = a.upper * b.upper;
        *result = (MeshFpInterval){ nextafter(fmin(fmin(ll, lu), fmin(ul, uu)), -INFINITY),
                                   nextafter(fmax(fmax(ll, lu), fmax(ul, uu)), INFINITY) };
    }
    return MESH_STATUS_OK;
}

MeshStatus mesh_interval_metered_multiply(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                         MeshFpInterval *result)
{
    return metered_multiply(meter, a, b, false, result);
}

MeshStatus mesh_interval_metered_nonnegative(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                            MeshFpInterval *result)
{
    return metered_multiply(meter, a, b, true, result);
}

MeshStatus mesh_interval_metered_divide(const void *meter, MeshFpInterval a, MeshFpInterval b,
                                       MeshFpInterval *result)
{
    if (meter == NULL) {
        *result = mesh_interval_divide_positive(a, b);
        return MESH_STATUS_OK;
    }
    bool equal;
    MeshStatus status = metered_equals(meter, a, 0.0, &equal);
    if (status == MESH_STATUS_OK && !equal) {
        status = metered_equals(meter, b, 1.0, &equal);
    }
    if (status != MESH_STATUS_OK || equal) {
        *result = a;
        return status;
    }
    MESH_CORE_WORK(meter, 6); /* Two signs, two divisions and two outward adjustments. */
    const double lower_divisor = a.lower < 0 ? b.lower : b.upper;
    const double upper_divisor = a.upper < 0 ? b.upper : b.lower;
    *result = (MeshFpInterval){ nextafter(a.lower / lower_divisor, -INFINITY),
                               nextafter(a.upper / upper_divisor, INFINITY) };
    return MESH_STATUS_OK;
}

MeshStatus mesh_interval_metered_count(const void *meter, uint64_t count, MeshFpInterval *result)
{
    if (meter == NULL) {
        *result = mesh_interval_from_count(count);
        return MESH_STATUS_OK;
    }
    MESH_CORE_WORK(meter, 2);
    const double rounded = (double)count;
    if (count <= (UINT64_C(1) << 53)) {
        *result = mesh_interval_point(rounded);
    } else {
        MESH_CORE_WORK(meter, 2);
        *result = (MeshFpInterval){ nextafter(rounded, -INFINITY), nextafter(rounded, INFINITY) };
    }
    return MESH_STATUS_OK;
}
