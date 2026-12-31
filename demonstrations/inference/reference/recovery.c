/* IN-O09. Arbitrary certified trees within the small fixture bounds.
 * Each factor has a single common denominator, so complete or partial
 * products on the same subtree can be maximized by numerator alone. */
#include "check.h"
#include <string.h>

enum { N = 8, ROWS = 64 };
typedef struct {
    size_t count, shared[N];
    unsigned entry[ROWS];
} Message;

static size_t index_of(const size_t *axes, size_t count, const size_t *x)
{
    size_t result = 0;
    for (size_t i = 0; i < count; ++i)
        result = result * job.arity[axes[i]] + x[axes[i]];
    return result;
}

static unsigned product(unsigned a, unsigned b)
{
    REQUIRE(a <= 65536 && b <= 65536 && (uint64_t)a * b <= 65536);
    return a * b;
}

/* Compute the separator layout once, using the current validated tree.
 * The empty separator on the root stores the unconstrained optimum. */
static void separators(Message *out)
{
    for (size_t t = 1; t < job.input.bag_count; ++t) {
        const MeshInferenceBag *b = &job.bags[t], *p = &job.bags[b->parent];
        for (size_t i = 0; i < b->axis_count; ++i)
            for (size_t j = 0; j < p->axis_count; ++j)
                if (b->axes[i] == p->axes[j])
                    out[t].shared[out[t].count++] = b->axes[i];
    }
}

/* Prefix pins apply to every occurrence. Repeated zero-one tests are
 * idempotent. Never fold them into persistent observations. */
static unsigned best(Message *out, const size_t *pins, size_t length)
{
    size_t x[N] = {0};
    for (size_t t = job.input.bag_count; t-- > 0;) {
        const MeshInferenceBag *b = &job.bags[t];
        size_t rows = 1;
        for (size_t j = 0; j < b->axis_count; ++j) {
            rows *= job.arity[b->axes[j]];
            REQUIRE(rows <= ROWS);
        }
        memset(out[t].entry, 0, sizeof out[t].entry);
        for (size_t row = 0; row < rows; ++row) {
            unsigned w = 1;
            size_t k = row;
            for (size_t j = b->axis_count; j-- > 0;) {
                size_t i = b->axes[j];
                x[i] = k % job.arity[i];
                k /= job.arity[i];
                if (i < length && x[i] != pins[i])
                    w = 0;
            }
            for (size_t j = 0; j < job.input.factor_count; ++j) {
                const MeshInferenceFactor *f = &job.factors[j];
                if (f->owner == t) {
                    size_t pos = index_of(f->axes, f->axis_count, x);
                    w = product(w, job.num[(size_t)(f->entries - job.values) + pos]);
                }
            }
            for (size_t j = t + 1; j < job.input.bag_count; ++j)
                if (job.bags[j].parent == t)
                    w = product(w, out[j].entry[index_of(out[j].shared, out[j].count, x)]);
            unsigned *cell = &out[t].entry[index_of(out[t].shared, out[t].count, x)];
            if (w > *cell)
                *cell = w;
        }
    }
    return out[0].entry[0];
}

void recover(unsigned scale, unsigned mass, unsigned weight, size_t winner)
{
    REQUIRE(job.input.axis_count <= N && job.input.bag_count <= N);
    Message out[N] = {0};
    separators(out);
    size_t x[N] = {0}, code = 0, tries = 0;
    unsigned target = best(out, x, 0);
    REQUIRE(target == weight && (target == 0) == (mass == 0));
    if (!mass) {
        puts("recovery impossible no-assignment");
        return;
    }
    for (size_t i = 0; i < job.input.axis_count; ++i) {
        for (; x[i] < job.arity[i]; ++x[i]) {
            ++tries;
            if (best(out, x, i + 1) == target)
                break;
        }
        REQUIRE(x[i] < job.arity[i]);
        code = code * job.arity[i] + x[i];
    }
    REQUIRE(code == winner);
    /* Re-evaluate the chosen complete tuple through the original model.
     * The prefix passes are host max-product. Mesh supplies the mass and
     * independently checks the final weight by an exact pinned sum. */
    unsigned w = 1, denominator = 1;
    for (size_t j = 0; j < job.input.factor_count; ++j) {
        const MeshInferenceFactor *f = &job.factors[j];
        size_t pos = (size_t)(f->entries - job.values) + index_of(f->axes, f->axis_count, x);
        w = product(w, job.num[pos]);
        denominator = product(denominator, job.den[pos]);
    }
    REQUIRE(w == target && denominator == scale);
    size_t max_rows = 0;
    for (size_t t = 0; t < job.input.bag_count; ++t) {
        const MeshInferenceBag *b = &job.bags[t];
        size_t rows = 1;
        for (size_t j = 0; j < b->axis_count; ++j) {
            size_t i = b->axes[j];
            rows *= job.arity[i];
        }
        if (rows > max_rows)
            max_rows = rows;
    }
    for (size_t i = 0; i < job.input.axis_count; ++i) {
        size_t t = 0;
        for (; t < job.input.bag_count; ++t) {
            const MeshInferenceBag *b = &job.bags[t];
            size_t j = 0;
            while (j < b->axis_count && b->axes[j] != i)
                ++j;
            if (j < b->axis_count)
                break;
        }
        REQUIRE(t < job.input.bag_count);
        observe(i, t, x[i]);
    }
    MeshValue *m = prepare(max_rows);
    REQUIRE(mass_units(m, scale) == target);
    mesh_value_release(m);
    char p[64];
    fraction(p, target, mass);
    printf("recovery code=%zu weight=%u/%u posterior=%s tries=%zu\n", code, target, scale, p, tries);
}
