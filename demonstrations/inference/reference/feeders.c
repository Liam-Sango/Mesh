/* The event value 1 means unavailable. Local faults are independent
 * given incoming power. Unavailable parents force a downstream outage. */
#include "check.h"
#include <string.h>

static void radial(size_t n, size_t feeders, bool prior, bool monitor)
{
    start(n, monitor);
    for (size_t j = 1; j < n; ++j) {
        const size_t upstream = j <= feeders ? 0 : 1 + ((j - feeders - 1) / 6) % feeders;
        const size_t scope[] = {upstream, j};
        const uint32_t den = j <= feeders ? 32 : 16;
        const uint32_t edge[] = {den - 1, 1, 0, den};
        /* Fold the source prior into exactly one conditional. */
        const uint32_t first[] = {63 * edge[0], 63 * edge[1], edge[2], edge[3]};
        const bool absorb = j == 1 && prior;
        const size_t k = factor(j - 1, 2, scope, absorb ? first : edge, absorb ? 2048 : den);
        job.bags[j - 1] = (MeshInferenceBag){upstream ? upstream - 1 : 0, 2, job.scope[k]};
    }
    job.input.bag_count = n - 1;
    /* Feeder one is down on rows (0,1) and (1,1). */
    job.scores[1] = job.scores[3] = 1;
}


/* Enumerate four physical variables independently. The common denominator
 * 64*32*16*16 also aligns the deterministic rows for an upstream outage. */
static uint64_t chance(unsigned parent, unsigned state, unsigned den)
{
    return parent ? (state ? den : 0) : (state ? 1 : den - 1);
}

static uint64_t weight(unsigned code)
{
    const unsigned r = code >> 3, f = (code >> 2) & 1u;
    return chance(0, r, 64) * chance(r, f, 32) *
           chance(f, (code >> 1) & 1u, 16) * chance(f, code & 1u, 16);
}

static void tiny(void)
{
    uint64_t bag[3][4] = {{0}}, best = 0, sum = 0;
    unsigned winner = 0;
    for (unsigned x = 0; x < 16; ++x) {
        const uint64_t w = weight(x);
        char expected[64];
        fraction(expected, w, 524288);
        radial(4, 1, true, false);
        for (unsigned i = 0; i < 4; ++i)
            observe(i, i ? i - 1 : 0, (x >> (3 - i)) & 1u);
        MeshValue *m = prepare(4);
        total(m, expected);
        mesh_value_release(m);
        graph_sum(expected);
        sum += w;
        bag[0][x >> 2] += w;
        bag[1][(x >> 1) & 3u] += w;
        bag[2][((x >> 1) & 2u) | (x & 1u)] += w;
        if ((x & 3u) == 3 && w > best) {
            best = w;
            winner = x;
        }
    }
    REQUIRE(sum == 524288 && winner == 7 && best == 16128);
    radial(4, 1, true, false);
    MeshValue *m = prepare(4);
    total(m, "1");
    for (size_t i = 0; i < 3; ++i) {
        char actual[4][64], expected[64];
        marginal(m, i, 4, actual);
        for (size_t k = 0; k < 4; ++k) {
            fraction(expected, bag[i][k], sum);
            REQUIRE(!strcmp(actual[k], expected));
        }
    }
    mesh_value_release(m);
    /* Given both drops down, maximize over F then R. This is exact
     * max-product on the host, using the original integer table entries. */
    unsigned code = 0;
    uint64_t optimum = 0;
    for (unsigned r = 0; r < 2; ++r) {
        uint64_t branch = 0;
        unsigned choice = 0;
        for (unsigned f = 0; f < 2; ++f) {
            const uint64_t a = job.num[2*r + f];
            const uint64_t score = a * job.num[4 + 2*f + 1] * job.num[8 + 2*f + 1];
            if (score > branch) {
                branch = score;
                choice = f;
            }
        }
        if (branch > optimum) {
            optimum = branch;
            code = 8*r + 4*choice + 3;
        }
    }
    REQUIRE(optimum == best && code == winner);
    printf("tiny ok assignments=16 bag-cells=12 S33+S52 mpe=0111 score=16128/524288\n");
}

/* For each feeder the root bag stores the likelihood of its local evidence
 * jointly with F for each fixed R. Only two drops per branch can be observed,
 * so every message entry is an integral multiple of 1/(32*16*16). */
enum { UNIT = 8192 };
typedef struct {
    int first, second;
    uint64_t row[4];
} Branch;

static uint64_t scaled(const char *text)
{
    char *end = NULL;
    REQUIRE(text[0] >= '0' && text[0] <= '9');
    uint64_t a = strtoull(text, &end, 10), b = 1;
    if (*end == '/')
        b = strtoull(end + 1, &end, 10);
    REQUIRE(!*end && b && b <= UNIT && a <= b && UNIT % b == 0);
    return a * (UNIT / b);
}

static void refresh(Branch *b, int first, int second)
{
    radial(8, 1, false, false);
    if (first >= 0)
        observe(2, 1, (size_t)first);
    if (second >= 0)
        observe(3, 2, (size_t)second);
    MeshValue *m = prepare(4);
    char raw[4][64];
    marginal(m, 0, 4, raw);
    mesh_value_release(m);
    b->first = first;
    b->second = second;
    for (size_t k = 0; k < 4; ++k)
        b->row[k] = scaled(raw[k]);
}

static uint64_t updates(void)
{
    /* -1 retracts an observation. The fourth coordinate observes R. */
    static const int edits[][4] = {
        {-1,-1,-1,-1}, {1,-1,-1,-1}, {1,1,-1,-1}, {1,1,0,-1}, {1,0,0,-1},
        {1,0,0,1}, {1,0,0,-1}, {1,-1,-1,-1}, {-1,-1,-1,-1}
    };
    Branch cache[8] = {0};
    uint64_t evidence = 0;
    size_t refreshed = 0, reused = 0;
    for (size_t t = 0; t < sizeof edits / sizeof edits[0]; ++t) {
        const int *e = edits[t];
        for (size_t j = 0; j < 8; ++j) {
            int a = j < 2 ? e[j * 2] : -1, b = j ? -1 : e[1];
            if (!t || cache[j].first != a || cache[j].second != b) {
                refresh(&cache[j], a, b);
                ++refreshed;
            } else {
                ++reused;
            }
        }
        /* Other branches are silent. Verify their unit likelihoods
         * before dropping those multipliers. Never divide by a message. */
        uint64_t numerator = 0, mass = 0;
        for (int r = 0; r < 2; ++r) {
            uint64_t p = r ? 1 : 63;
            if (e[3] >= 0 && r != e[3])
                p = 0;
            for (size_t j = 1; j < 8; ++j) {
                const uint64_t q = cache[j].row[2*r] + cache[j].row[2*r+1];
                if (j == 1)
                    p *= q;
                else
                    REQUIRE(q == UNIT);
            }
            numerator += p * cache[0].row[2*r+1];
            mass += p * (cache[0].row[2*r] + cache[0].row[2*r+1]);
        }
        char z[64], h[64], p[64] = "undefined";
        const uint64_t base = UINT64_C(64) * UNIT * UNIT;
        fraction(z, mass, base);
        fraction(h, numerator, base);
        if (mass)
            fraction(p, numerator, mass);
        if (t == 2) {
            REQUIRE(!strcmp(z, "26273/524288") && !strcmp(p, "24320/26273"));
            evidence = mass;
        }
        if (t == 3)
            REQUIRE(!strcmp(p, "256/287"));
        REQUIRE((mass == 0) == (t == 5));
        radial(57, 8, true, true);
        const size_t axes[] = {9, 10, 15, 0};
        for (size_t i = 0; i < 4; ++i)
            if (e[i] >= 0)
                observe(axes[i], axes[i] ? axes[i] - 1 : 0, (size_t)e[i]);
        MeshValue *fresh = prepare(4);
        total(fresh, z);
        statistic(fresh, z, h, mass ? p : NULL);
        mesh_value_release(fresh);
        printf("edit %zu mass=%s feeder=%s\n", t, z, p);
    }
    REQUIRE(refreshed == 15 && reused == 57);
    printf("updates ok branch-rebuilds=%zu branch-hits=%zu\n", refreshed, reused);
    return evidence;
}

/* Max-product differs from summing away silent branches. Reduce each
 * feeder given supply, then pin both candidate tuples in the full law. */
static void explanation(uint64_t evidence)
{
    unsigned best = 0;
    const uint64_t one = UINT64_C(1) << 24; /* 16^6 */
    const uint64_t up = UINT64_C(15)*15*15*15*15*15;
    const uint64_t observed = UINT64_C(15)*15*15*15;
    /* With supply up, only the observed feeder chooses down. */
    REQUIRE(31*observed < one && 31*up > one);
    /* Seven silent feeder maxima are each below 3/4. Already the
     * first three give 63/32 * (3/4)^3 < 1 relative to supply down. */
    REQUIRE(4*31*up < 3*32*one && 63*27 < 32*64);
    for (size_t root = 0; root < 2; ++root) {
        radial(57, 8, true, false);
        observe(0, 0, root);
        for (size_t j = 1; j < 57; ++j) {
            const bool first = j == 1 || (j >= 9 && j <= 14);
            observe(j, j-1, root || first);
        }
        MeshValue *m = prepare(4);
        if (root)
            best = mass_units(m, 64);
        else
            total(m,
             "43122634619210921716989868056438581334077753126621246337890625/"
             "26328072917139296674479506920917608079723773850137277813577744384");
        mesh_value_release(m);
    }
    char posterior[64];
    REQUIRE(best == 1 && evidence);
    /* Convert the pinned weight to the same 1/(64*UNIT²) units as
     * state 2 of the independently joined regional cache. */
    fraction(posterior, (uint64_t)best * UNIT * UNIT, evidence);
    REQUIRE(!strcmp(posterior, "8192/26273"));
    printf("full mpe ok axes=57 down=57 weight=1/64 posterior=%s\n", posterior);
}

void feeder_cases(void)
{
    radial(57, 8, true, false);
    REQUIRE(job.used == 224);
    MeshValue *m = prepare(4);
    total(m, "1");
    mesh_value_release(m);
    printf("flagship ok axes=57 states=2^57 entries=224 context-peak=%zu\n",
           mesh_context_usage(ctx).peak_bytes);
    /* Every load operational implies all upstream components operational.
     * The answer is (63/64)*(31/32)^8*(15/16)^48, with a 239-bit denominator. */
    for (size_t j = 9; j < 57; ++j)
        observe(j, j - 1, 0);
    m = prepare(4);
    total(m, "15227006558742931560660219190741492180762861607945524156093597412109375/"
             "441711766194596082395824375185729628956870974218904739530401550323154944");
    mesh_value_release(m);
    tiny();
    uint64_t evidence = updates();
    explanation(evidence);
    radial(128, 8, true, true);
    observe(9, 8, 1);
    observe(10, 9, 1);
    m = prepare(4);
    total(m, "26273/524288");
    statistic(m, "26273/524288", "95/2048", "24320/26273");
    mesh_value_release(m);
    /* Axis 117 is on another feeder. Seeing it live rules out root failure.
     * It cannot be named by a 63-axis scope mask. */
    observe(117, 116, 0);
    m = prepare(4);
    total(m, "8407665/268435456");
    statistic(m, "8407665/268435456", "29295/1048576", "256/287");
    mesh_value_release(m);
    puts("native ok axes=128 states=2^128 entries=508 feeder=24320/26273 live117=256/287");
    /* Repeat with a remote, observed load in the last group of axes. */
    radial(1024, 8, true, true);
    REQUIRE(job.used == 4092);
    observe(9, 8, 1);
    observe(10, 9, 1);
    observe(981, 980, 0);
    m = prepare(4);
    total(m, "8407665/268435456");
    statistic(m, "8407665/268435456", "29295/1048576", "256/287");
    mesh_value_release(m);
    puts("native ok axes=1024 states=2^1024 entries=4092 live981=256/287");
}
