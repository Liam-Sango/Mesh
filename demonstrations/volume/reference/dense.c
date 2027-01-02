/* Independent dense oracle. Store a common denominator, never a rounded
 * sample. The small cases have at most two heat steps and one readout. */
#include "cases.h"
#include <stdlib.h>

int factor(const Case *c, size_t term, size_t axis, size_t index)
{
    if (c->terms == 1)
        return index == 0;
    /* Three distinct, nonnegative, asymmetric source profiles. */
    return (int)((index * (term + 1) + 2 * axis + term + index * index) % 5);
}

void expand(const Case *c, Dense *out)
{
    out->scale = 1;
    size_t pos = 0;
    for (size_t i = 0; i < c->n[0]; ++i)
        for (size_t j = 0; j < c->n[1]; ++j)
            for (size_t k = 0; k < c->n[2]; ++k) {
                int64_t v = 0;
                for (size_t t = 0; t < c->terms; ++t)
                    v += (int64_t)factor(c, t, 0, i) * factor(c, t, 1, j) * factor(c, t, 2, k);
                out->cell[pos++] = v;
            }
}

static int64_t at(const Case *c, const Dense *src, int i, int j, int k)
{
    int coord[] = {i, j, k};
    size_t pos = 0;
    for (size_t d = 0; d < 3; ++d) {
        const int n = (int)c->n[d];
        if (!c->periodic && (coord[d] < 0 || coord[d] >= n))
            return 0;
        pos = pos * c->n[d] + (size_t)((coord[d] + n) % n);
    }
    return src->cell[pos];
}

void direct(const Case *c, const Dense *src, Filter op, Dense *out)
{
    const int divisor = op == HEAT ? 64 : op == MIDPOINT ? 8 : op <= DZ ? 2 : 1;
    out->scale = src->scale * divisor;
    size_t pos = 0;
    for (int i = 0; i < (int)c->n[0]; ++i)
        for (int j = 0; j < (int)c->n[1]; ++j)
            for (int k = 0; k < (int)c->n[2]; ++k) {
                int64_t v = 0;
                if (op == HEAT || op == MIDPOINT) {
                    const int first = op == HEAT ? -1 : 0;
                    for (int x = first; x <= 1; ++x)
                        for (int y = first; y <= 1; ++y)
                            for (int z = first; z <= 1; ++z) {
                                const int weight = op == HEAT ? 1 << ((x == 0) + (y == 0) + (z == 0)) : 1;
                                v += weight * at(c, src, i+x, j+y, k+z);
                            }
                } else {
                    const int x = op == DX || op == DXX;
                    const int y = op == DY || op == DYY;
                    const int z = op == DZ || op == DZZ;
                    const int64_t plus = at(c, src, i+x, j+y, k+z);
                    const int64_t minus = at(c, src, i-x, j-y, k-z);
                    v = op <= DZ ? plus - minus : plus + minus - 2 * at(c, src, i, j, k);
                }
                out->cell[pos++] = v;
            }
}

/* Direct 3-D source values on the 3 x 4 x 5 lattice. The two peaks
 * are at the origin and the opposite corner. Use integer eighths. */
void plume_field(const Case *c, Dense *out)
{
    out->scale = 8;
    size_t pos = 0;
    for (int i = 0; i < (int)c->n[0]; ++i)
        for (int j = 0; j < (int)c->n[1]; ++j)
            for (int k = 0; k < (int)c->n[2]; ++k) {
                int low = i < 2 && j < 2 && k < 2 ? -2 * (2-i) * (2-j) * (2-k) : 0;
                int high = i > 0 && j > 1 && k > 2 ? i * (j-1) * (k-2) : 0;
                out->cell[pos++] = low + high;
            }
}

/* Direct neighborhoods, no kernel descriptors or successive sweeps. */
void custom_direct(const Case *c, const Dense *src, Dense *out)
{
    const int choose[] = {1, 4, 6, 4, 1};
    out->scale = src->scale * 16;
    size_t pos = 0;
    for (int i = 0; i < (int)c->n[0]; ++i)
        for (int j = 0; j < (int)c->n[1]; ++j)
            for (int k = 0; k < (int)c->n[2]; ++k) {
                int64_t v = 0;
                for (int d = -2; d <= 2; ++d)
                    v += choose[d+2] * (2*at(c, src, i-2, j+d, k) - at(c, src, i+2, j+d, k));
                out->cell[pos++] = v;
            }
}

/* In quarter-index units only two integers per axis can have positive
 * tent weight. The search range includes every exterior neighbor of
 * the fixed grids. No floor, coordinate transform or lerp is shared. */
double quarter_sample(const Case *c, const Dense *src, const int q[3])
{
    int64_t num = 0;
    for (int i = -1; i <= 3; ++i)
        for (int j = -1; j <= 4; ++j)
            for (int k = -1; k <= 6; ++k) {
                const int x = 4 - abs(q[0] - 4*i), y = 4 - abs(q[1] - 4*j), z = 4 - abs(q[2] - 4*k);
                if (x > 0 && y > 0 && z > 0)
                    num += (int64_t)x * y * z * at(c, src, i, j, k);
            }
    return (double)num / (64 * src->scale);
}
