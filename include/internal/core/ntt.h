#ifndef MESH_INTERNAL_NTT_H
#define MESH_INTERNAL_NTT_H

#include "api/native.h"

/* Radix-two NTT on canonical residues. Callers prove n divides prime-1,
 * generator supplies roots of order n and prime < 2^31. Keep parameters
 * visible to the compiler so the fixed S41 modulus remains constant. */
static inline uint32_t mesh_ntt_power(uint32_t x, uint32_t n, uint32_t prime)
{
    uint64_t a = x, z = 1;
    while (n) {
        if (n & 1)
            z = z * a % prime;
        a = a * a % prime;
        n >>= 1;
    }
    return (uint32_t)z;
}

static inline void mesh_ntt_transform(uint32_t *a, size_t n, bool inverse, uint32_t prime, uint32_t generator)
{
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        while (j & bit) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j) {
            uint32_t t = a[i];
            a[i] = a[j];
            a[j] = t;
        }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t half = len / 2;
        uint32_t root = mesh_ntt_power(generator, (prime - 1) / (uint32_t)len, prime);
        if (inverse)
            root = mesh_ntt_power(root, prime - 2, prime);
        for (size_t i = 0; i < n; i += len) {
            uint32_t *lower = a + i, *upper = lower + half;
            uint64_t w = 1;
            for (size_t j = 0; j < half; ++j) {
                uint32_t u = lower[j], v = (uint32_t)(w * upper[j] % prime);
                uint32_t sum = u + v;
                lower[j] = sum >= prime ? sum - prime : sum;
                upper[j] = u >= v ? u - v : u + prime - v;
                w = w * root % prime;
            }
        }
    }
    if (inverse) {
        uint32_t inv = mesh_ntt_power((uint32_t)n, prime - 2, prime);
        for (size_t i = 0; i < n; ++i)
            a[i] = (uint32_t)((uint64_t)a[i] * inv % prime);
    }
}

static inline bool mesh_ntt_add_work(size_t count, size_t step, size_t *total)
{
    size_t work;
    return mesh_api_mul_size(count, step, &work) && mesh_api_add_size(*total, work, total);
}

static inline bool mesh_ntt_work(size_t n, size_t stages, bool inverse, size_t *work)
{
    size_t butterflies;
    const size_t powers = inverse ? 2 * stages + 1 : stages;
    /* There are n/2 butterflies per stage. Allow 24 units per butterfly
     * for four indexed operands, two multiply/remainder pairs, both
     * reductions and loop control. There are fewer than n block starts
     * (16 units each) and fewer than n bit-reversal carries (8 each):
     * their count is bounded by the sum of floor((n-1)/2^k), k >= 1.
     * The n-1 outer permutation visits allow 24 units each, with swaps.
     * A power uses at most 32 exponent steps of 16 units plus 16 for
     * its setup and terminal visit. Inverse roots and scaling are extra. */
    *work = 64;
    return mesh_api_mul_size(n / 2, stages, &butterflies) && mesh_ntt_add_work(butterflies, 24, work) &&
           mesh_ntt_add_work(n, inverse ? 60 : 48, work) && mesh_ntt_add_work(stages, 32, work) &&
           mesh_ntt_add_work(powers, 32 * 16 + 16, work);
}

#endif
