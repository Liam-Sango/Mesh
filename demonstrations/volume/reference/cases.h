#ifndef VOLUME_CASES_H
#define VOLUME_CASES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* These are closed fixtures, not an input format. Dense checks are bounded
 * by the largest small case. Source amplitudes and kernel taps are dyadic. */
enum { MAX_SAMPLES = 60 };

typedef struct {
    const char *name;
    uint64_t n[3];
    size_t terms;
    bool periodic;
} Case;

typedef enum { HEAT, DX, DY, DZ, DXX, DYY, DZZ, MIDPOINT } Filter;

typedef struct {
    int64_t cell[MAX_SAMPLES];
    int64_t scale;
} Dense;

int factor(const Case *c, size_t term, size_t axis, size_t index);
void expand(const Case *c, Dense *out);
void direct(const Case *c, const Dense *src, Filter op, Dense *out);

/* Two triangular sources, amplitudes -2 and 1, radius two cells. */
void plume_field(const Case *c, Dense *out);
void custom_direct(const Case *c, const Dense *src, Dense *out);
double quarter_sample(const Case *c, const Dense *src, const int q[3]);

#endif
