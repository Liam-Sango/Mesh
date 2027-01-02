/* AC-T28. The 32-step T20 pressure problem, with a full staggered
 * oracle and one signed, exact R12 conversion per representative. */
#include "strip.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIDE = 32, FULL = 512, B = SIDE * SIDE, L = FULL * FULL, STEPS = 32, LIMBS = 7 };
typedef struct {
    int sign;
    uint32_t mag[LIMBS];
} Wide;

/* M12 gives |numerator| <= 64^32. The seven-limb limit is local to
 * this witness. Reject overflow before publishing a decoded bank. */
static bool mul_add(Wide *v, uint32_t factor, uint32_t carry)
{
    for (int i = 0; i < LIMBS; ++i) {
        const uint64_t a = (uint64_t)v->mag[i] * factor + carry;
        v->mag[i] = (uint32_t)a;
        carry = (uint32_t)(a >> 32);
    }
    return !carry;
}

static bool decode(const char *text, size_t n, Wide *out)
{
    Wide v = {0};
    if (!n)
        return false;
    if (n != 1 || text[0] != '0') {
        v.sign = text[0] == '-' ? -1 : 1;
        size_t i = v.sign < 0;
        if (i == n || text[i] == '0')
            return false;
        for (; i < n; ++i)
            if (text[i] < '0' || text[i] > '9' || !mul_add(&v, 10, text[i] - '0'))
                return false;
    }
    *out = v;
    return true;
}

static bool beyond_i64(const Wide *v)
{
    for (int i = 2; i < LIMBS; ++i)
        if (v->mag[i])
            return true;
    const uint64_t a = ((uint64_t)v->mag[1] << 32) | v->mag[0];
    return a > (uint64_t)INT64_MAX + (v->sign < 0);
}

static MeshNumberInput input(const Wide *v)
{
    MeshNumberInput a = {0};
    size_t n = LIMBS;
    while (n && !v->mag[n - 1])
        --n;
    if (n)
        a.numerator = (MeshIntegerInput){v->sign, n, v->mag};
    return a;
}

/* Independent first-order oracle on 512² sites. Use balanced radix 2^32,
 * with neither signed-magnitude arithmetic nor a decimal conversion.
 * Each site owns its east and north faces. In pressure units q=λV/m,
 * Δq=(p_i-p_j)/16. At the new scale the impulse is just P_i-P_j. */
typedef struct { int32_t digit[LIMBS]; } Exact;
typedef struct { Exact p, east, north; } Cell;
static const int64_t radix = INT64_C(1) << 32;

static int64_t split(int64_t a, int32_t *out)
{
    /* |a| < 2^37 even for the uncollected pressure update. */
    const int64_t digit = (uint32_t)(a + radix / 2) - radix / 2;
    *out = (int32_t)digit;
    return (a - digit) / radix;
}

static bool impulse(Exact *q, const Exact *p, const Exact *neighbor)
{
    int64_t carry = 0;
    for (int i = 0; i < LIMBS; ++i) {
        const int64_t a = INT64_C(16) * q->digit[i] + p->digit[i] - neighbor->digit[i];
        carry = split(a + carry, &q->digit[i]);
    }
    return !carry;
}

static bool matches(const Wide *x, const Exact *p, int factor)
{
    int64_t carry = 0;
    for (int i = 0; i < LIMBS; ++i) {
        const int64_t diff = (int64_t)x->sign * x->mag[i] - (int64_t)factor * p->digit[i] + carry;
        if ((uint32_t)diff)
            return false;
        carry = diff / radix;
    }
    return !carry;
}

static bool direct(Cell *f, bool screen, int t, const Wide *now, const Wide *past)
{
    for (int i = 0; i < L; ++i) {
        const int x = i % FULL, y = i / FULL;
        const bool blocked = screen && y % 32 == 1 && (x % 32 < 14 || x % 32 > 17);
        Cell *c = f + i;
        if (!impulse(&c->east, &c->p, &f[x == FULL - 1 ? i + 1 - FULL : i + 1].p) ||
            (!blocked && !impulse(&c->north, &c->p, &f[(i + FULL) % L].p)))
            return false;
    }
    for (int i = 0; i < L; ++i) {
        const int x = i % FULL, y = i / FULL;
        const int j = (y % SIDE) * SIDE + x % SIDE;
        Cell *c = f + i;
        if (!matches(past + j, &c->p, 16))
            return false;
        const Exact *west = &f[x ? i - 1 : i + FULL - 1].east;
        const Exact *south = &f[y ? i - FULL : i + L - FULL].north;
        /* The unit injection occurs once. This solver has no drive difference. */
        int64_t carry = !t && y % 32 == 0 ? 16 : 0;
        for (int k = 0; k < LIMBS; ++k) {
            const int64_t a = INT64_C(16) * c->p.digit[k] + west->digit[k] + south->digit[k]
                              - c->east.digit[k] - c->north.digit[k];
            carry = split(a + carry, &c->p.digit[k]);
        }
        if (carry || !matches(now + j, &c->p, 1))
            return false;
    }
    const int probes[][2] = {{16,2}, {18,2}, {498,482}, {0,2}, {18,2}};
    for (size_t i = 0; i < sizeof probes / sizeof probes[0]; ++i) {
        const int x = probes[i][0], y = probes[i][1];
        if (!matches(&now[(y % SIDE) * SIDE + x % SIDE], &f[y * FULL + x].p, 1))
            return false;
    }
    return true;
}

/* Four patterns as in T18. Keep old and new banks disjoint until the
 * entire step succeeds. The gather borrows all nonzero limb arrays. */
static void weights(Row row, bool screen, int y)
{
    for (int x = 0; x < SIDE; ++x) {
        int64_t *r = row[x];
        const bool cut = screen && (x < 14 || x >= 18);
        r[HISTORY] = -16;
        r[WEST] = r[EAST] = 1;
        r[SOUTH] = !(y == 2 && cut);
        r[NORTH] = !(y == 1 && cut);
        r[CENTER] = 30 - r[SOUTH] - r[NORTH];
        r[DRIVE] = y == 0 ? 16 : 0;
    }
}

static void gather(Scratch *s, int y, const Wide *now, const Wide *past, const Wide *drive)
{
    for (int x = 0; x < SIDE; ++x) {
        MeshNumberInput *r = s->values + LANES * x;
        const int i = y * SIDE + x;
        r[CENTER] = input(now + i);
        r[HISTORY] = input(past + i);
        r[WEST] = input(now + y * SIDE + (x + SIDE - 1) % SIDE);
        r[EAST] = input(now + y * SIDE + (x + 1) % SIDE);
        r[SOUTH] = input(now + (i + B - SIDE) % B);
        r[NORTH] = input(now + (i + SIDE) % B);
        r[BELOW] = r[ABOVE] = (MeshNumberInput){0};
        r[DRIVE] = input(drive);
    }
}

static bool run(bool screen)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.live_bytes = 64u * 1024 * 1024;
    cfg.budget.output_bytes = 128u * 1024 * 1024;
    cfg.budget.work_units = (size_t)UINT64_C(1000000000000);
    MeshContext *ctx = NULL;
    Scratch *s = calloc(1, sizeof *s);
    Cell *oracle = calloc(L, sizeof *oracle);
    Wide *storage = calloc(3 * B, sizeof *storage);
    if (!s || !oracle || !storage || mesh_context_create(&cfg, &ctx) != MESH_OK) {
        free(s);
        free(oracle);
        free(storage);
        return false;
    }
    const size_t initial = mesh_context_usage(ctx).live_bytes;
    MeshValue *matrix[4] = {0};
    bool ok = true;
    for (int y = 0; ok && y < 4; ++y) {
        weights(s->row, screen, y);
        ok = strip_matrix(ctx, s, SIDE, &matrix[y]);
    }
    Wide *now = storage, *past = now + B, *next = past + B;
    Wide scale = {1, {1}};
    size_t bytes = 0, digits = 0, positive = 0, negative = 0, at16 = 0;
    char last[64] = {0};
    for (int t = 0; ok && t < STEPS; ++t) {
        Wide drive = t < 2 ? scale : (Wide){0};
        if (t == 1)
            drive.sign = -1;
        for (int y = 0; ok && y < SIDE; ++y) {
            MeshValue *result = NULL;
            gather(s, y, now, past, &drive);
            ok = strip_numbers(ctx, s, SIDE, matrix[y < 3 ? y : 3], &result);
            for (int x = 0; ok && x < SIDE; ++x) {
                MeshBlob block = {0};
                Wide *v = next + y * SIDE + x;
                ok = strip_entry(ctx, result, x, &block) && block.size < sizeof last &&
                     decode(block.data, block.size, v);
                if (ok) {
                    bytes += block.size;
                    digits += block.size - (v->sign < 0) - !v->sign;
                    if (beyond_i64(v)) {
                        positive += v->sign > 0;
                        negative += v->sign < 0;
                        at16 += t == 15;
                    }
                    if (t == STEPS - 1 && y == 2 && x == 18)
                        memcpy(last, block.data, block.size);
                }
                mesh_blob_release(ctx, &block);
            }
            mesh_value_release(result);
        }
        if (!ok)
            break;
        for (int i = 0; ok && i < B; ++i)
            ok = mul_add(now + i, 16, 0);
        Wide *tmp = past;
        past = now;
        now = next;
        next = tmp;
        ok = ok && mul_add(&scale, 16, 0) && direct(oracle, screen, t, now, past);
    }
    for (int j = 0; j < 4; ++j)
        mesh_value_release(matrix[j]);
    const MeshAccounting used = mesh_context_usage(ctx);
    const MeshApiStatus close = mesh_context_destroy(ctx);
    const Exact expected_scale = {{0, 0, 0, 0, 1}};
    ok = ok && matches(&scale, &expected_scale, 1) && positive && negative &&
         (!screen || at16 == 24) && used.emitted_bytes == bytes &&
         used.live_bytes == initial && close == MESH_OK;
    printf("wide-%s %s full=%d compact=%d steps=%d wide16=%zu positive=%zu negative=%zu "
           "peak=%zu work=%zu export=%zu digits=%zu last=%s/2^128\n",
           screen ? "screen" : "open", ok ? "ok" : "FAIL", L * STEPS, B * STEPS, STEPS,
           at16, positive, negative, used.peak_bytes, used.charged_work, bytes, digits, last);
    free(s);
    free(oracle);
    free(storage);
    return ok;
}

int main(void)
{
    Wide v;
    const char overflow[] = "99999999999999999999999999999999999999999999999999999999999999999999";
    if (decode("", 0, &v) || decode("-", 1, &v) || decode("00", 2, &v) ||
        decode("-0", 2, &v) || decode("1a", 2, &v) || decode(overflow, sizeof overflow - 1, &v) ||
        !decode("-9223372036854775808", 20, &v) || beyond_i64(&v) ||
        !decode("9223372036854775808", 19, &v) || !beyond_i64(&v))
        return EXIT_FAILURE;
    return run(false) && run(true) ? EXIT_SUCCESS : EXIT_FAILURE;
}
