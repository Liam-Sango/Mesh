#include <mesh/mesh.h>
#include <mesh/formats/process.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *weighted_pin(const MeshRequest *request)
{
    if (!strcmp(request->operation_id, "automata.evaluate_word")) return "S31.dfa.evaluate_word.v1";
    if (!strcmp(request->operation_id, "automata.repeat_word")) return "S31.dfa.repeat_word.v1";
    assert(!strcmp(request->operation_id, "automata.total_length"));
    return "S31.dfa.total_length.v1";
}

static MeshApiStatus weighted_call(MeshContext *ctx, const MeshValue *value, const MeshRequest *request,
                                   bool pinned, MeshValue **out)
{
    const MeshValue *inputs[] = {value};
    return pinned ? mesh_call_specialist(ctx, weighted_pin(request), request, inputs, 1, NULL, out)
                  : mesh_call(ctx, request, inputs, 1, NULL, out);
}

static void check(MeshContext *ctx, MeshValue *v, const MeshRequest *req, const char *expected)
{
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *out = NULL;
        MeshBlob blob = {0};
        const MeshApiStatus status = weighted_call(ctx, v, req, pinned != 0, &out);
        if (status != MESH_OK)
            fprintf(stderr, "%s %s expecting %s: %s (%s)\n", pinned ? "pinned" : "routed", req->operation_id,
                    expected, mesh_status_string(status), mesh_context_diagnostic(ctx).message);
        assert(status == MESH_OK);
        assert(mesh_value_export(ctx, out, "text/canonical", NULL, 0, &blob) == MESH_OK);
        assert(!strcmp(blob.data, expected));
        mesh_blob_release(ctx, &blob);
        mesh_value_release(out);
    }
}

static void check_weighted_refusal(MeshContext *ctx, MeshValue *value, const MeshRequest *request,
                                   MeshApiStatus expected)
{
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *result = value;
        const MeshAccounting before = mesh_context_usage(ctx);
        assert(weighted_call(ctx, value, request, pinned != 0, &result) == expected);
        assert(result == value);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(after.charged_work >= before.charged_work);
    }
}

static void report_word_oracles(MeshDomain input, MeshDomain output, const char *name,
                                size_t evaluated, size_t repeated, size_t totals)
{
    printf("registration_oracle S31.dfa.evaluate_word.v1 inputs=%d domain=%d case=%s checks=%zu\n",
           (int)input, (int)output, name, evaluated);
    printf("registration_oracle S31.dfa.repeat_word.v1 inputs=%d domain=%d case=%s checks=%zu\n",
           (int)input, (int)output, name, repeated);
    printf("registration_oracle S31.dfa.total_length.v1 inputs=%d domain=%d case=%s checks=%zu\n",
           (int)input, (int)output, name, totals);
}

/* Enumerate the start, each intermediate state, and end independently of
 * Mesh's transition products. Every input weight has the same test scale. */
static uint64_t path_weight(const uint32_t data[12], const uint64_t *word, size_t length)
{
    uint64_t total = 0;
    for (size_t path = 0; path < ((size_t)2 << length); ++path) {
        size_t state = path & 1u;
        uint64_t term = data[state];
        for (size_t i = 0; i < length; ++i) {
            const size_t next = (path >> (i + 1)) & 1u;
            term *= data[4 + 4 * word[i] + 2 * state + next];
            state = next;
        }
        total += term * data[2 + state];
    }
    return total;
}

static void fraction(char text[64], uint64_t numerator, uint64_t denominator)
{
    while (denominator > 1 && numerator % 2 == 0) {
        numerator /= 2;
        denominator /= 2;
    }
    if (denominator == 1) snprintf(text, 64, "%" PRIu64, numerator);
    else snprintf(text, 64, "%" PRIu64 "/%" PRIu64, numerator, denominator);
}

static void check_rational_paths(void)
{
    const uint32_t denominator = 4;
    const uint32_t scaled[] = {2, 4, 3, 2, 2, 0, 3, 1, 0, 1, 2, 3};
    MeshNumberInput weights[12] = {0};
    for (size_t i = 0; i < 12; ++i)
        if (scaled[i]) weights[i] = (MeshNumberInput){
            .numerator = {1, 1, &scaled[i]}, .denominator = {1, 1, &denominator},
        };
    const MeshWeightedAutomatonInput input = {MESH_DOMAIN_Q, 2, 2, weights, weights + 2, weights + 4};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &v) == MESH_OK);
    uint64_t word[4] = {0, 1, 0, 1};
    MeshAttr args[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = 2},
    };
    MeshRequest repeat = {"automata.repeat_word", args, 2};
    char expected[64];
    fraction(expected, path_weight(scaled, word, 4), 4096);
    check(ctx, v, &repeat, expected);
    args[1].as.u64 = 0;
    fraction(expected, path_weight(scaled, word, 0), 16);
    check(ctx, v, &repeat, expected);
    MeshRequest evaluate = {"automata.evaluate_word", args, 1};
    MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64};
    MeshRequest total = {"automata.total_length", &length, 1};
    for (size_t n = 0; n <= 4; ++n) {
        uint64_t summed = 0;
        args[0].as.u64_list.length = n;
        const uint64_t divisor = UINT64_C(1) << (2 * n + 4);
        for (size_t assignment = 0; assignment < ((size_t)1 << n); ++assignment) {
            for (size_t i = 0; i < n; ++i) word[i] = (assignment >> i) & 1u;
            const uint64_t numerator = path_weight(scaled, word, n);
            fraction(expected, numerator, divisor);
            check(ctx, v, &evaluate, expected);
            summed += numerator;
        }
        length.as.u64 = n;
        fraction(expected, summed, divisor);
        check(ctx, v, &total, expected);
    }
    MeshValue *unchanged = v;
    word[0] = 2;
    check_weighted_refusal(ctx, v, &evaluate, MESH_INVALID);
    check_weighted_refusal(ctx, v, &repeat, MESH_INVALID);
    weights[4].numerator.sign = -1;
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &unchanged) == MESH_INVALID);
    assert(unchanged == v);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    report_word_oracles(MESH_DOMAIN_Q, MESH_DOMAIN_Q, "enumerated-rational-paths", 31, 2, 5);
}

static void check_boolean_power(void)
{
    const uint32_t one = 1;
    const MeshNumberInput z = {0}, u = {.numerator = {1, 1, &one}};
    const MeshNumberInput start[] = {u, z}, transitions[] = {u, z, z, u, z, u, u, z};
    const MeshWeightedAutomatonInput input = {MESH_DOMAIN_BOOL, 2, 2, start, start, transitions};
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &v) == MESH_OK);
    const uint64_t word[] = {0, 1};
    MeshAttr attrs[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX},
    };
    MeshRequest repeat = {"automata.repeat_word", attrs, 2};
    const MeshValue *in[] = {v};
    MeshValue *result = NULL;
    assert(mesh_call_specialist(ctx, "S31", &repeat, in, 1, NULL, &result) == MESH_OK);
    const size_t admitted_work = mesh_context_usage(ctx).charged_work;
    assert(admitted_work > 1);
    mesh_value_release(result);
    /* The two-letter word flips once. Only an even repetition accepts. */
    check(ctx, v, &repeat, "0");
    attrs[1].as.u64--;
    check(ctx, v, &repeat, "1");
    const MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX};
    const MeshRequest total = {"automata.total_length", &length, 1};
    /* All-zero words preserve the accepting start state at any length. */
    check(ctx, v, &total, "1");
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);

    MeshConfig config = mesh_config_default();
    config.budget.work_units = admitted_work - 1;
    ctx = NULL;
    v = NULL;
    attrs[1].as.u64++;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &v) == MESH_OK);
    in[0] = v;
    result = v;
    assert(mesh_call_specialist(ctx, "S31", &repeat, in, 1, NULL, &result) == MESH_BUDGET);
    assert(result == v);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_deterministic_word_bounds(void)
{
    enum { STATES = 2048, START = 17 };
    size_t transitions[2 * STATES];
    uint8_t accept[STATES];
    for (size_t i = 0; i < STATES; ++i) {
        transitions[i] = (i + 1) % STATES;
        transitions[STATES + i] = (i + 3) % STATES;
        accept[i] = (uint8_t)((i / 7) % 2);
    }
    const MeshDeterministicAutomatonInput input = {STATES, 2, START, transitions, accept};
    uint64_t word[] = {1, 0, 1};
    MeshAttr attrs[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 3}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = UINT64_MAX - 11},
    };
    MeshRequest repeat = {"automata.repeat_word", attrs, 2};
    MeshRequest eval = {"automata.evaluate_word", attrs, 1};
    const size_t final = (START + 7 * (attrs[1].as.u64 % STATES)) % STATES;
    MeshConfig config = mesh_config_default();
    config.budget.live_bytes = 256 * 1024;
    config.budget.work_units = 16 * 1024 * 1024;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1", &input, sizeof input, &v) == MESH_OK);
    const MeshValue *in[] = {v};
    MeshValue *out = NULL;
    assert(mesh_call_specialist(ctx, "S31", &repeat, in, 1, NULL, &out) == MESH_OK);
    int64_t decoded = -1;
    assert(mesh_value_get_i64(ctx, out, &decoded) == MESH_OK && decoded == accept[final]);
    mesh_value_release(out);
    check(ctx, v, &repeat, accept[final] ? "1" : "0");
    check(ctx, v, &eval, accept[START + 7] ? "1" : "0");
    attrs[1].as.u64 = 0;
    check(ctx, v, &repeat, accept[START] ? "1" : "0");
    attrs[1].as.u64 = UINT64_MAX;
    attrs[0].as.u64_list.length = 0;
    check(ctx, v, &repeat, accept[START] ? "1" : "0");
    attrs[0].as.u64_list.length = 3;
    word[1] = 2;
    out = v;
    assert(mesh_call_specialist(ctx, "S31", &repeat, in, 1, NULL, &out) == MESH_INVALID && out == v);
    assert(mesh_context_usage(ctx).peak_bytes < config.budget.live_bytes);
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_deterministic_paths(void)
{
    const size_t transition[] = {1, 2, 2, 0, 2, 1};
    const uint8_t accept[] = {0, 1, 1};
    const MeshDeterministicAutomatonInput input = {3, 2, 0, transition, accept};
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1", &input, sizeof input, &v) == MESH_OK);
    uint64_t word[4] = {0};
    MeshAttr attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 0}},
                        {.key = "repeat", .kind = MESH_ATTR_U64}};
    MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64};
    const MeshRequest evaluate = {"automata.evaluate_word", attrs, 1};
    const MeshRequest total = {"automata.total_length", &length, 1};
    const MeshRequest repeat = {"automata.repeat_word", attrs, 2};
    for (size_t n = 0; n <= 4; ++n) {
        size_t accepted = 0;
        attrs[0].as.u64_list.length = n;
        for (size_t w = 0; w < ((size_t)1 << n); ++w) {
            size_t state = 0;
            for (size_t j = 0; j < n; ++j) {
                word[j] = (w >> j) & 1u;
                state = transition[3 * word[j] + state];
            }
            accepted += accept[state];
            check(ctx, v, &evaluate, accept[state] ? "1" : "0");
        }
        char expected[64];
        snprintf(expected, sizeof expected, "%zu", accepted);
        length.as.u64 = n;
        check(ctx, v, &total, expected);
    }
    word[0] = 1;
    word[1] = 0;
    attrs[0].as.u64_list.length = 2;
    size_t state = 0;
    for (uint64_t n = 0; n <= 4; ++n) {
        attrs[1].as.u64 = n;
        check(ctx, v, &repeat, accept[state] ? "1" : "0");
        state = transition[transition[3 + state]];
    }
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    report_word_oracles(MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, "deterministic-word-enumeration", 31, 5, 5);
}

static void check_natural_and_boolean_paths(MeshDomain domain)
{
    const bool boolean = domain == MESH_DOMAIN_BOOL;
    const uint32_t integer[] = {1, 0, 0, 1, 1, 1, 0, 1, 0, boolean ? 1u : 2u, 1, 0};
    MeshNumberInput weights[12] = {0};
    for (size_t i = 0; i < 12; ++i)
        if (integer[i]) weights[i].numerator = (MeshIntegerInput){1, 1, &integer[i]};
    const MeshWeightedAutomatonInput input = {domain, 2, 2, weights, weights + 2, weights + 4};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &v) == MESH_OK);
    uint64_t word[3] = {0};
    MeshAttr word_attr = {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 0}};
    MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64};
    MeshRequest evaluate = {"automata.evaluate_word", &word_attr, 1};
    MeshRequest total = {"automata.total_length", &length, 1};
    for (size_t n = 0; n <= 3; ++n) {
        uint64_t runs = 0, accepted_words = 0;
        char expected[64];
        word_attr.as.u64_list.length = n;
        for (size_t k = 0; k < ((size_t)1 << n); ++k) {
            for (size_t i = 0; i < n; ++i) word[i] = (k >> i) & 1;
            const uint64_t weight = path_weight(integer, word, n);
            snprintf(expected, sizeof expected, "%" PRIu64, boolean ? (uint64_t)(weight != 0) : weight);
            check(ctx, v, &evaluate, expected);
            runs += weight;
            accepted_words += weight != 0;
        }
        if (n == 1) assert(runs == (boolean ? 2u : 3u) && accepted_words == 2);
        length.as.u64 = n;
        snprintf(expected, sizeof expected, "%" PRIu64, boolean ? (uint64_t)(runs != 0) : runs);
        check(ctx, v, &total, expected);
    }
    const uint64_t pattern[] = {0, 1, 0, 1, 0, 1};
    MeshAttr attributes[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pattern, 2}},
        {.key = "repeat", .kind = MESH_ATTR_U64},
    };
    const MeshRequest repeat = {"automata.repeat_word", attributes, 2};
    for (size_t n = 0; n <= 3; ++n) {
        char expected[64];
        attributes[1].as.u64 = n;
        const uint64_t weight = path_weight(integer, pattern, 2 * n);
        snprintf(expected, sizeof expected, "%" PRIu64, boolean ? (uint64_t)(weight != 0) : weight);
        check(ctx, v, &repeat, expected);
    }
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    report_word_oracles(domain, domain, "enumerated-weighted-paths", 15, 4, 4);
}

static void check_signed_minplus(void)
{
    const uint32_t one = 1, two = 2, four = 4;
    const MeshNumberInput start = {.numerator = {1, 1, &one}, .denominator = {1, 1, &four}}, end = {0};
    const MeshNumberInput transitions[] = {
        {.numerator = {-1, 1, &one}, .denominator = {1, 1, &two}},
        {.positive_infinity = true},
    };
    const MeshWeightedAutomatonInput input = {MESH_DOMAIN_MINPLUS, 1, 2, &start, &end, transitions};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &v) == MESH_OK);
    uint64_t word[] = {0, 0};
    MeshAttr attrs[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = 5},
    };
    MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 2};
    MeshRequest evaluate = {"automata.evaluate_word", attrs, 1};
    MeshRequest repeat = {"automata.repeat_word", attrs, 2};
    MeshRequest total = {"automata.total_length", &length, 1};
    /* A zero symbol costs -1/2 and any one symbol blocks the only run. */
    check(ctx, v, &evaluate, "-3/4");
    check(ctx, v, &total, "-3/4");
    word[0] = 1;
    check(ctx, v, &evaluate, "+inf");
    word[0] = 0;
    attrs[0].as.u64_list.length = 1;
    check(ctx, v, &repeat, "-9/4");
    attrs[1].as.u64 = 0;
    check(ctx, v, &repeat, "1/4");
    attrs[0].as.u64_list.length = 0;
    check(ctx, v, &evaluate, "1/4");
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { BLOCKED_PATH = 10000 };

static int minplus_cost(const int costs[12], const uint64_t *word, size_t length)
{
    int best = BLOCKED_PATH;
    for (size_t path = 0; path < ((size_t)2 << length); ++path) {
        size_t state = path & 1u;
        int value = costs[state];
        if (value == BLOCKED_PATH) continue;
        for (size_t i = 0; i < length; ++i) {
            const size_t next = (path >> (i + 1)) & 1u;
            const int edge = costs[4 + 4 * word[i] + 2 * state + next];
            if (edge == BLOCKED_PATH) {
                value = BLOCKED_PATH;
                break;
            }
            value += edge;
            state = next;
        }
        if (value != BLOCKED_PATH && costs[2 + state] != BLOCKED_PATH && value + costs[2 + state] < best)
            best = value + costs[2 + state];
    }
    return best;
}

static void minplus_text(char text[64], int cost)
{
    if (cost == BLOCKED_PATH) {
        memcpy(text, "+inf", sizeof "+inf");
        return;
    }
    char absolute[64];
    fraction(absolute, (uint64_t)(cost < 0 ? -cost : cost), 4);
    snprintf(text, 64, "%s%.62s", cost < 0 ? "-" : "", absolute);
}

static void check_dense_minplus_paths(void)
{
    const int costs[] = {3, BLOCKED_PATH, -1, 2, -3, 8, BLOCKED_PATH, -4, BLOCKED_PATH, BLOCKED_PATH, 2, 1};
    const uint32_t denominator = 4;
    uint32_t magnitude[12];
    MeshNumberInput values[12] = {0};
    for (size_t i = 0; i < 12; ++i) {
        const int cost = costs[i];
        magnitude[i] = (uint32_t)(cost < 0 ? -cost : cost);
        if (cost == BLOCKED_PATH)
            values[i].positive_infinity = true;
        else
            values[i] = (MeshNumberInput){.numerator = {cost < 0 ? -1 : 1, 1, &magnitude[i]},
                                          .denominator = {1, 1, &denominator}};
    }
    const MeshWeightedAutomatonInput input = {MESH_DOMAIN_MINPLUS, 2, 2, values, values + 2, values + 4};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &input, sizeof input, &v) == MESH_OK);
    uint64_t word[] = {0, 1, 0, 1, 0, 1};
    MeshAttr attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
                        {.key = "repeat", .kind = MESH_ATTR_U64}};
    MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64};
    const MeshRequest repeat = {"automata.repeat_word", attrs, 2};
    const MeshRequest evaluate = {"automata.evaluate_word", attrs, 1};
    const MeshRequest total = {"automata.total_length", &length, 1};
    char expected[64];
    for (size_t n = 0; n <= 3; ++n) {
        attrs[1].as.u64 = n;
        minplus_text(expected, minplus_cost(costs, word, 2 * n));
        check(ctx, v, &repeat, expected);
    }
    for (size_t n = 0; n <= 3; ++n) {
        int best = BLOCKED_PATH;
        attrs[0].as.u64_list.length = n;
        for (size_t w = 0; w < ((size_t)1 << n); ++w) {
            for (size_t i = 0; i < n; ++i) word[i] = (w >> i) & 1u;
            const int cost = minplus_cost(costs, word, n);
            minplus_text(expected, cost);
            check(ctx, v, &evaluate, expected);
            if (cost < best) best = cost;
        }
        length.as.u64 = n;
        minplus_text(expected, best);
        check(ctx, v, &total, expected);
    }
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    report_word_oracles(MESH_DOMAIN_MINPLUS, MESH_DOMAIN_MINPLUS, "exhaustive-minimum-paths", 15, 4, 4);
}

static void check_wide_weighted_powers(void)
{
    const uint32_t one = 1, three = 3, magnitude[] = {0, 0, 2};
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, zero = {0};
    const struct {
        MeshDomain domain;
        const char *expected;
    } cases[] = {
        {MESH_DOMAIN_NAT, "1361129467683753853853498429727072845824"},
        {MESH_DOMAIN_Q, "1361129467683753853853498429727072845824/9"},
        {MESH_DOMAIN_MINPLUS, "-73786976294838206464/3"},
    };
    const uint64_t word[] = {0, 0};
    MeshAttr attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
                        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    const MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshRequest evaluate = {"automata.evaluate_word", attrs, 1};
    const MeshRequest repeat = {"automata.repeat_word", attrs, 2};
    const MeshRequest total = {"automata.total_length", &length, 1};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        const MeshDomain domain = cases[i].domain;
        const MeshNumberInput *endpoint = domain == MESH_DOMAIN_MINPLUS ? &zero : &unit;
        MeshNumberInput weight = {.numerator = {domain == MESH_DOMAIN_MINPLUS ? -1 : 1, 3, magnitude}};
        if (domain != MESH_DOMAIN_NAT) weight.denominator = (MeshIntegerInput){1, 1, &three};
        const MeshWeightedAutomatonInput model = {domain, 1, 1, endpoint, endpoint, &weight};
        MeshConfig cfg = mesh_config_default();
        cfg.budget.work_units = UINT32_MAX;
        MeshContext *ctx = NULL;
        MeshValue *v = NULL;
        assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &model, sizeof model, &v) == MESH_OK);
        /* Two transitions multiply weights in NAT/Q and add costs in min-plus. */
        attrs[0].as.u64_list.length = 2;
        check(ctx, v, &evaluate, cases[i].expected);
        check(ctx, v, &total, cases[i].expected);
        attrs[0].as.u64_list.length = 1;
        check(ctx, v, &repeat, cases[i].expected);
        mesh_value_release(v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
}

enum { WEIGHTED_WORK, WEIGHTED_LIVE, WEIGHTED_WIDTH };

static bool weighted_budget_trial(const MeshWeightedAutomatonInput *model, const MeshRequest *request,
                                  size_t limit, size_t cap, bool pinned, bool require_query)
{
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = UINT32_MAX;
    size_t *limits[] = {[WEIGHTED_WORK] = &cfg.budget.work_units, [WEIGHTED_LIVE] = &cfg.budget.live_bytes,
                        [WEIGHTED_WIDTH] = &cfg.budget.max_coefficient_bits};
    *limits[limit] = cap;
    MeshContext *ctx = NULL;
    MeshValue *v = NULL;
    MeshApiStatus status = mesh_context_create(&cfg, &ctx);
    if (status != MESH_OK) {
        assert(!require_query && status == MESH_BUDGET && !ctx);
        return false;
    }
    status = mesh_value_import(ctx, "automata.weighted@1/numeric-input", model, sizeof *model, &v);
    if (status != MESH_OK) {
        assert(!require_query && status == MESH_BUDGET && !v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
        return false;
    }
    const MeshAccounting before = mesh_context_usage(ctx);
    MeshValue *result = v;
    status = weighted_call(ctx, v, request, pinned, &result);
    if (status == MESH_OK) {
        assert(result != v);
        mesh_value_release(result);
    } else {
        assert(status == MESH_BUDGET && result == v);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(after.charged_work >= before.charged_work);
    }
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    return status == MESH_OK;
}

static void check_weighted_caps_and_guards(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_MINPLUS};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}}, zero = {0};
    const uint64_t word[] = {0, 1};
    const MeshAttr attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
                              {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = 2}};
    const MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 3};
    const MeshRequest requests[] = {{"automata.evaluate_word", attrs, 1}, {"automata.repeat_word", attrs, 2},
                                    {"automata.total_length", &length, 1}};
    const MeshConfig defaults = mesh_config_default();
    const size_t ceilings[] = {[WEIGHTED_WORK] = UINT32_MAX, [WEIGHTED_LIVE] = defaults.budget.live_bytes,
                               [WEIGHTED_WIDTH] = defaults.budget.max_coefficient_bits};
    size_t boundaries = 0;
    for (size_t i = 0; i < sizeof domains / sizeof *domains; ++i) {
        const MeshDomain domain = domains[i];
        MeshNumberInput weighted = {.numerator = {1, 1, &two}};
        if (domain == MESH_DOMAIN_BOOL) weighted = unit;
        if (domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS)
            weighted = (MeshNumberInput){.numerator = {domain == MESH_DOMAIN_Q ? 1 : -1, 1, &one},
                                         .denominator = {1, 1, &two}};
        const MeshNumberInput values[] = {unit, zero, zero, unit, unit, weighted, zero, unit, zero, unit, weighted, zero};
        const MeshWeightedAutomatonInput model = {domain, 2, 2, values, values + 2, values + 4};
        for (size_t op = 0; op < sizeof requests / sizeof *requests; ++op) {
            for (size_t limit = 0; limit < sizeof ceilings / sizeof *ceilings; ++limit) {
                if (limit == WEIGHTED_WIDTH && domain == MESH_DOMAIN_BOOL) continue;
                for (size_t pinned = 0; pinned < 2; ++pinned) {
                    size_t low = 0, high = ceilings[limit];
                    while (high - low > 1) {
                        const size_t mid = low + (high - low) / 2;
                        if (weighted_budget_trial(&model, &requests[op], limit, mid, pinned != 0, false)) high = mid;
                        else low = mid;
                    }
                    assert(!weighted_budget_trial(&model, &requests[op], limit, low, pinned != 0, true));
                    assert(weighted_budget_trial(&model, &requests[op], limit, high, pinned != 0, true));
                    ++boundaries;
                }
            }
        }
        MeshContext *ctx = NULL;
        assert(mesh_context_create(NULL, &ctx) == MESH_OK);
        MeshValue *v = NULL;
        assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &model, sizeof model, &v) == MESH_OK);
        const MeshAttr bad_attrs[] = {{.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {word, 2}},
                                      {.key = "repeat", .kind = MESH_ATTR_I64, .as.i64 = -1}};
        const MeshRequest bad_repeat = {"automata.repeat_word", bad_attrs, 2};
        const MeshRequest missing_length = {.operation_id = "automata.total_length"};
        check_weighted_refusal(ctx, v, &bad_repeat, MESH_INVALID);
        check_weighted_refusal(ctx, v, &missing_length, MESH_INVALID);
        MeshWeightedAutomatonInput malformed = model;
        malformed.states = SIZE_MAX;
        MeshValue *result = v;
        assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &malformed, sizeof malformed, &result) == MESH_RANGE);
        assert(result == v);
        malformed = model;
        malformed.domain = MESH_DOMAIN_INTERVAL;
        assert(mesh_value_import(ctx, "automata.weighted@1/numeric-input", &malformed, sizeof malformed, &result) == MESH_UNSUPPORTED);
        assert(result == v);
        mesh_value_release(v);
        assert(mesh_context_destroy(ctx) == MESH_OK);
    }
    printf("Weighted automata admission checked at %zu adjacent boundaries.\n", boundaries);
}

typedef struct { size_t calls, fail_at, live; } ProcessAllocator;
typedef struct { size_t allocations, work; } ProcessAccounting;
typedef struct {
    const char *specialist, *format;
    const void *data;
    size_t bytes;
    MeshPrecision precision;
} ProcessFixture;

static void *process_alloc(void *user, size_t size)
{
    ProcessAllocator *allocator = user;
    if (++allocator->calls == allocator->fail_at) return NULL;
    void *data = malloc(size);
    if (data) ++allocator->live;
    return data;
}

static void process_free(void *user, void *data)
{
    ProcessAllocator *allocator = user;
    if (data) {
        assert(allocator->live);
        --allocator->live;
        free(data);
    }
}

static void *process_realloc(void *user, void *data, size_t size)
{
    ProcessAllocator *allocator = user;
    if (!data) return process_alloc(user, size);
    if (++allocator->calls == allocator->fail_at) return NULL;
    if (size) return realloc(data, size);
    process_free(user, data);
    return NULL;
}

static void check_late_weighted_import_refusals(void)
{
    const MeshDomain domains[] = {MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT};
    const uint32_t one = 1, two = 2;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput bad[] = {{.numerator = {1, 1, &two}}, {.numerator = {-1, 1, &one}}};
    const uint64_t symbol = 1;
    const MeshAttr word = {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&symbol, 1}};
    const MeshRequest evaluate = {"automata.evaluate_word", &word, 1};
    const char *format = "automata.weighted@1/numeric-input";
    size_t malformed = 0, faults = 0;
    for (size_t d = 0; d < sizeof domains / sizeof *domains; ++d) {
        MeshNumberInput transitions[] = {unit, unit};
        const MeshWeightedAutomatonInput input = {domains[d], 1, 2, &unit, &unit, transitions};
        ProcessAllocator allocator = {0};
        MeshConfig config = mesh_config_default();
        config.allocator = (MeshAllocator){&allocator, process_alloc, process_realloc, process_free};
        MeshContext *ctx = NULL;
        MeshValue *retained = NULL;
        assert(mesh_context_create(&config, &ctx) == MESH_OK);
        assert(mesh_value_import(ctx, format, &input, sizeof input, &retained) == MESH_OK);
        transitions[1] = bad[d];
        const size_t live = allocator.live, before_calls = allocator.calls;
        const MeshAccounting before = mesh_context_usage(ctx);
        MeshValue *unchanged = retained;
        assert(mesh_value_import(ctx, format, &input, sizeof input, &unchanged) == MESH_INVALID);
        assert(mesh_context_diagnostic(ctx).code == MESH_INVALID && unchanged == retained);
        const size_t allocated = allocator.calls - before_calls;
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(allocated > 0 && allocator.live == live && after.live_bytes == before.live_bytes &&
               after.emitted_bytes == before.emitted_bytes && after.charged_work > before.charged_work);
        ++malformed;
        for (size_t fail = 1; fail <= allocated; ++fail) {
            const MeshAccounting checkpoint = mesh_context_usage(ctx);
            allocator.fail_at = allocator.calls + fail;
            assert(mesh_value_import(ctx, format, &input, sizeof input, &unchanged) == MESH_NOMEM);
            assert(mesh_context_diagnostic(ctx).code == MESH_NOMEM && unchanged == retained);
            const MeshAccounting failure = mesh_context_usage(ctx);
            assert(allocator.calls >= allocator.fail_at && allocator.live == live && failure.live_bytes == checkpoint.live_bytes &&
                   failure.emitted_bytes == checkpoint.emitted_bytes && failure.charged_work > checkpoint.charged_work);
            allocator.fail_at = 0;
            ++faults;
        }
        check(ctx, retained, &evaluate, "1");
        mesh_value_release(retained);
        assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    }
    printf("Weighted automata preserved prior handles for %zu MESH_INVALID weights and %zu MESH_NOMEM failures.\n", malformed, faults);
}

static ProcessAccounting process_allocation_case(const ProcessFixture *fixture,
                                                 const MeshRequest *request, size_t fail_offset)
{
    ProcessAllocator allocator = {0};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = UINT32_MAX;
    config.allocator = (MeshAllocator){&allocator, process_alloc, process_realloc, process_free};
    MeshContext *ctx = NULL;
    MeshValue *input = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, fixture->format, fixture->data, fixture->bytes, &input) == MESH_OK);
    const size_t calls_before = allocator.calls, live_before = allocator.live;
    const MeshAccounting before = mesh_context_usage(ctx);
    if (fail_offset) allocator.fail_at = calls_before + fail_offset;
    MeshValue *out = input;
    const MeshValue *in[] = {input};
    MeshPolicy policy = mesh_policy_default();
    policy.precision = fixture->precision;
    const MeshApiStatus status = request
        ? mesh_call_specialist(ctx, fixture->specialist, request, in, 1, &policy, &out)
        : mesh_value_import(ctx, fixture->format, fixture->data, fixture->bytes, &out);
    const MeshAccounting after = mesh_context_usage(ctx);
    const ProcessAccounting result = {allocator.calls - calls_before, after.charged_work - before.charged_work};
    if (fail_offset) {
        if (status != MESH_NOMEM)
            fprintf(stderr, "%s %s allocation %zu: %s\n", fixture->specialist,
                    request ? request->operation_id : fixture->format, fail_offset, mesh_status_string(status));
        assert(status == MESH_NOMEM && out == input);
        assert(allocator.live == live_before && after.live_bytes == before.live_bytes);
        assert(after.charged_work >= before.charged_work && after.emitted_bytes == before.emitted_bytes);
    } else {
        assert(status == MESH_OK && out != input);
        mesh_value_release(out);
        if (request) {
            MeshContext *other = NULL;
            assert(mesh_context_create(NULL, &other) == MESH_OK);
            out = input;
            assert(mesh_call_specialist(other, fixture->specialist, request, in, 1, &policy, &out) == MESH_INVALID);
            assert(out == input && mesh_context_destroy(other) == MESH_OK);
        }
    }
    mesh_value_release(input);
    assert(mesh_context_destroy(ctx) == MESH_OK && allocator.live == 0);
    return result;
}

static size_t sweep_process_allocations(const ProcessFixture *fixture, const MeshRequest *request)
{
    const ProcessAccounting success = process_allocation_case(fixture, request, 0);
    assert(success.allocations > 0 && success.work > 0);
    for (size_t i = 1; i <= success.allocations; ++i) {
        const ProcessAccounting failure = process_allocation_case(fixture, request, i);
        assert(failure.allocations >= i);
        if (i == success.allocations) assert(failure.work == success.work);
    }
    return success.allocations;
}

static void check_process_allocation_and_ownership(void)
{
    const uint32_t one = 1, two = 2, three = 3, large[] = {1, 0, 1};
    const int64_t coefficient = 2, initial = 3;
    const uint64_t residue = 96, initial_residue = 1;
    const MeshNumberInput unit = {.numerator = {1, 1, &one}};
    const MeshNumberInput rational = {.numerator = {1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshNumberInput interval = {.interval = {-0.25, 0.5}};
    const MeshRecurrenceI64Input integer = {1, &coefficient, &initial};
    const MeshRecurrenceInput numeric_integer = {MESH_DOMAIN_Z, 1, &unit, &unit};
    const MeshRecurrenceInput rational_recurrence = {MESH_DOMAIN_Q, 1, &rational, &unit};
    const MeshRecurrenceInput interval_recurrence = {MESH_DOMAIN_INTERVAL, 1, &interval, &interval};
    const MeshRecurrenceInput binary_recurrence = {MESH_DOMAIN_GF2, 1, &unit, &unit};
    const MeshModularRecurrenceInput modular = {1, 97, &residue, &initial_residue};
    const MeshAttr n = {.key = "n", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshRequest recurrence[] = {
        {"sequence.term", &n, 1}, {"sequence.prefix_sum", &n, 1}, {"sequence.advance", &n, 1},
    };
    const ProcessFixture recurrences[] = {
        {"S30", "sequence.linear_recurrence@1", &integer, sizeof integer, MESH_PRECISION_EXACT},
        {"S30", "sequence.linear_recurrence@1", &numeric_integer, sizeof numeric_integer, MESH_PRECISION_EXACT},
        {"S30", "sequence.linear_recurrence@1", &rational_recurrence, sizeof rational_recurrence, MESH_PRECISION_EXACT},
        {"S30", "sequence.linear_recurrence@1", &interval_recurrence, sizeof interval_recurrence, MESH_PRECISION_ENCLOSED},
        {"S30", "sequence.linear_recurrence@1", &binary_recurrence, sizeof binary_recurrence, MESH_PRECISION_EXACT},
        {"S30", "sequence.linear_recurrence@1/modular-input", &modular, sizeof modular, MESH_PRECISION_EXACT},
    };
    const MeshNumberInput weight = {.numerator = {1, 3, large}, .denominator = {1, 1, &two}};
    const MeshNumberInput multiplicity = {.numerator = {1, 3, large}};
    const MeshNumberInput identity_cost = {0};
    const MeshNumberInput cost = {.numerator = {-1, 1, &three}, .denominator = {1, 1, &two}};
    const MeshWeightedAutomatonInput weighted = {MESH_DOMAIN_Q, 1, 1, &unit, &unit, &weight};
    const MeshWeightedAutomatonInput natural = {MESH_DOMAIN_NAT, 1, 1, &unit, &unit, &multiplicity};
    const MeshWeightedAutomatonInput boolean = {MESH_DOMAIN_BOOL, 1, 1, &unit, &unit, &unit};
    const MeshWeightedAutomatonInput minplus = {MESH_DOMAIN_MINPLUS, 1, 1, &identity_cost, &identity_cost, &cost};
    const size_t states[] = {1, 0};
    const uint8_t accepts[] = {1, 0};
    const MeshDeterministicAutomatonInput deterministic = {2, 1, 0, states, accepts};
    const uint64_t symbol = 0;
    const MeshAttr word[] = {
        {.key = "word", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {&symbol, 1}},
        {.key = "repeat", .kind = MESH_ATTR_U64, .as.u64 = 2},
    };
    const MeshAttr length = {.key = "length", .kind = MESH_ATTR_U64, .as.u64 = 2};
    const MeshRequest automaton[] = {
        {"automata.evaluate_word", word, 1}, {"automata.total_length", &length, 1}, {"automata.repeat_word", word, 2},
    };
    const ProcessFixture automata[] = {
        {"S31", "automata.weighted@1", &deterministic, sizeof deterministic, MESH_PRECISION_EXACT},
        {"S31", "automata.weighted@1/numeric-input", &weighted, sizeof weighted, MESH_PRECISION_EXACT},
        {"S31", "automata.weighted@1/numeric-input", &natural, sizeof natural, MESH_PRECISION_EXACT},
        {"S31", "automata.weighted@1/numeric-input", &boolean, sizeof boolean, MESH_PRECISION_EXACT},
        {"S31", "automata.weighted@1/numeric-input", &minplus, sizeof minplus, MESH_PRECISION_EXACT},
    };
    size_t recurrence_failures = 0, automata_failures = 0;
    for (size_t i = 0; i < sizeof recurrences / sizeof recurrences[0]; ++i) {
        recurrence_failures += sweep_process_allocations(&recurrences[i], NULL);
        for (size_t j = 0; j < sizeof recurrence / sizeof recurrence[0]; ++j)
            recurrence_failures += sweep_process_allocations(&recurrences[i], &recurrence[j]);
    }
    for (size_t i = 0; i < sizeof automata / sizeof automata[0]; ++i) {
        automata_failures += sweep_process_allocations(&automata[i], NULL);
        for (size_t j = 0; j < sizeof automaton / sizeof automaton[0]; ++j)
            automata_failures += sweep_process_allocations(&automata[i], &automaton[j]);
    }
    printf("Process allocation checks passed (%zu recurrence failures, %zu automata failures).\n",
           recurrence_failures, automata_failures);
}

int main(void) {
    check_late_weighted_import_refusals();
    check_rational_paths();
    check_boolean_power();
    check_deterministic_word_bounds();
    check_deterministic_paths();
    check_natural_and_boolean_paths(MESH_DOMAIN_NAT);
    check_natural_and_boolean_paths(MESH_DOMAIN_BOOL);
    check_signed_minplus();
    check_dense_minplus_paths();
    check_wide_weighted_powers();
    check_weighted_caps_and_guards();
    check_process_allocation_and_ownership();
    MeshContext *ctx = NULL; MeshValue *v = NULL;
    MeshConfig config=mesh_config_default(); config.budget.work_units=SIZE_MAX;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    uint32_t one = 1, two = 2, three = 3;
    MeshNumberInput z = {0}, u = {.numerator={1,1,&one}}, t = {.numerator={1,1,&two}},
        th = {.numerator={1,1,&three}}, inf = {.positive_infinity=true};
    MeshNumberInput start[] = {u,z}, end[] = {u,u}, trans[] = {u,u,z,z};
    MeshWeightedAutomatonInput a = {MESH_DOMAIN_NAT,2,1,start,end,trans};
    assert(mesh_value_import(ctx,"automata.weighted@1/numeric-input",&a,sizeof a,&v)==MESH_OK);
    uint64_t symbol=0; MeshAttr attrs[2]={{.key="word",.kind=MESH_ATTR_U64_LIST,.as.u64_list={&symbol,1}},{.key="repeat",.kind=MESH_ATTR_U64,.as.u64=0}};
    MeshRequest word={"automata.evaluate_word",attrs,1}, repeat={"automata.repeat_word",attrs,2};
    MeshAttr length={.key="length",.kind=MESH_ATTR_U64,.as.u64=1}; MeshRequest total={"automata.total_length",&length,1};
    check(ctx,v,&word,"2"); check(ctx,v,&total,"2"); check(ctx,v,&repeat,"1");
    mesh_value_release(v); v=NULL;
    MeshNumberInput ms[]={z,inf}, me[]={inf,z}, mt[]={inf,t,inf,th};
    a=(MeshWeightedAutomatonInput){MESH_DOMAIN_MINPLUS,2,1,ms,me,mt};
    assert(mesh_value_import(ctx,"automata.weighted@1/numeric-input",&a,sizeof a,&v)==MESH_OK);
    check(ctx,v,&word,"2"); length.as.u64=2; check(ctx,v,&total,"5");
    attrs[1].as.u64=2; check(ctx,v,&repeat,"5");
    attrs[1].as.u64=0; check(ctx,v,&repeat,"+inf");
    symbol=1; const MeshValue *in[]={v}; MeshValue *out=NULL;
    assert(mesh_call(ctx,&word,in,1,NULL,&out)==MESH_INVALID);
    length.as.u64=UINT64_MAX; assert(mesh_call(ctx,&total,in,1,NULL,&out)==MESH_BUDGET);
    mesh_value_release(v); v=NULL; symbol=0;
    MeshNumberInput half={.numerator={1,1,&one},.denominator={1,1,&two}};
    a=(MeshWeightedAutomatonInput){MESH_DOMAIN_Q,1,1,&u,&u,&half};
    assert(mesh_value_import(ctx,"automata.weighted@1/numeric-input",&a,sizeof a,&v)==MESH_OK);
    length.as.u64=2; check(ctx,v,&total,"1/4"); mesh_value_release(v); v=NULL;
    a=(MeshWeightedAutomatonInput){MESH_DOMAIN_BOOL,1,1,&u,&u,&u};
    assert(mesh_value_import(ctx,"automata.weighted@1/numeric-input",&a,sizeof a,&v)==MESH_OK);
    check(ctx,v,&word,"1"); mesh_value_release(v);
    assert(mesh_context_destroy(ctx)==MESH_OK); return 0;
}
