/* Enclose operations on binary64 endpoints. Keep the directed bounds intact even when a nearest
 * representable result would appear sufficient. */
#include "core/interval.h"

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
