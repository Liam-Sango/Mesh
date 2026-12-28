static void assert_relation_scalar(MeshContext *ctx, const MeshValue *cell, MeshDomain domain,
                                    int64_t expected, int64_t denominator)
{
    if (domain == MESH_DOMAIN_BOOL || domain == MESH_DOMAIN_NAT) {
        int64_t actual;
        assert(mesh_value_get_i64(ctx, cell, &actual) == MESH_OK && actual == expected);
    } else if (domain == MESH_DOMAIN_MINPLUS && expected == INT64_MAX) {
        assert_result(ctx, cell, "+inf");
    } else {
        assert(denominator > 0);
        uint64_t a = expected < 0 ? UINT64_C(0) - (uint64_t)expected : (uint64_t)expected;
        uint64_t b = (uint64_t)denominator;
        while (b) {
            const uint64_t remainder = a % b;
            a = b;
            b = remainder;
        }
        const int64_t numerator = expected / (int64_t)a, divisor = denominator / (int64_t)a;
        char value[64];
        if (divisor == 1)
            snprintf(value, sizeof value, "%" PRId64, numerator);
        else
            snprintf(value, sizeof value, "%" PRId64 "/%" PRId64, numerator, divisor);
        assert_result(ctx, cell, value);
    }
}

static MeshValue *check_relation_cells(MeshContext *ctx, MeshValue *matrix, MeshDomain domain,
                                       const int64_t expected[4], int64_t denominator)
{
    const MeshRequest full = {.operation_id = "relation.endpoint"};
    const MeshValue *args[] = {matrix};
    MeshValue *alias = NULL;
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &full, args, 1, NULL, &alias) == MESH_OK);
    assert(alias == matrix);
    mesh_value_release(matrix);
    const MeshValue *retained[] = {alias};
    for (size_t i = 0; i < 4; ++i) {
        const MeshAttr coordinate[] = {{"row", MESH_ATTR_U64, {.u64 = i / 2}},
                                        {"col", MESH_ATTR_U64, {.u64 = i % 2}}};
        const MeshRequest endpoint = {"relation.endpoint", coordinate, 2};
        MeshValue *cell = NULL;
        assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &endpoint, retained, 1, NULL, &cell) ==
               MESH_OK);
        assert_relation_scalar(ctx, cell, domain, expected[i], denominator);
        mesh_value_release(cell);
    }
    return alias;
}

static void check_relation_oracles(MeshDomain domain)
{
    const uint64_t from[] = {70, 2}, shared[] = {11, 25, 3}, to[] = {77, 42}, permuted[] = {25, 11, 3};
    const uint64_t repeated[] = {11, 11, 3};
    const uint32_t one = 1, two = 2;
    const int64_t ordinary_a[] = {1, 3, 0, 2, 1, 2}, ordinary_b[] = {2, 1, 0, 1, 3, 0};
    const int64_t bool_a[] = {1, 0, 0, 1, 1, 1}, bool_b[] = {1, 1, 0, 1, 1, 0};
    const int64_t tropical_a[] = {-3, 3, 0, INT64_MAX, -1, 2};
    const int64_t tropical_b[] = {2, INT64_MAX, -2, INT64_MAX, 3, INT64_MAX};
    const int64_t square_ordinary[] = {1, 3, 2, 0}, square_bool[] = {0, 1, 1, 0},
                  square_tropical[] = {INT64_MAX, -1, 3, INT64_MAX};
    const int64_t *a = domain == MESH_DOMAIN_BOOL ? bool_a : domain == MESH_DOMAIN_MINPLUS ? tropical_a : ordinary_a;
    const int64_t *b = domain == MESH_DOMAIN_BOOL ? bool_b : domain == MESH_DOMAIN_MINPLUS ? tropical_b : ordinary_b;
    const int64_t *sq = domain == MESH_DOMAIN_BOOL ? square_bool :
        domain == MESH_DOMAIN_MINPLUS ? square_tropical : square_ordinary;
    const int64_t zero = domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
    uint32_t magnitudes[16];
    MeshNumberInput le[6], re[6], se[4];
    relation_entries(domain, a, 6, &two, magnitudes, le);
    relation_entries(domain, b, 6, &two, magnitudes + 6, re);
    relation_entries(domain, sq, 4, &two, magnitudes + 12, se);
    const MeshRelationInput left = {domain, 2, 3, from, shared, le};
    const MeshRelationInput right = {domain, 3, 2, shared, to, re};
    const MeshRelationInput square = {domain, 2, 2, from, from, se};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    MeshContext *ctx = NULL;
    MeshValue *x = NULL, *y = NULL, *s = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &left, sizeof left, &x) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &right, sizeof right, &y) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &square, sizeof square, &s) == MESH_OK);
    const MeshRequest compose = {.operation_id = "relation.compose"};
    const MeshValue *args[] = {x, y};
    int64_t expected[4];
    for (size_t i = 0; i < 4; ++i) {
        expected[i] = zero;
        for (size_t k = 0; k < 3; ++k) {
            const int64_t path = relation_path_product(domain, a[3 * (i / 2) + k], b[2 * k + i % 2]);
            expected[i] = relation_path_sum(domain, expected[i], path);
        }
    }
    for (size_t pinned = 0; pinned < 2; ++pinned) {
        MeshValue *product = NULL;
        const MeshApiStatus status = pinned ?
            mesh_call_specialist(ctx, "S14.relation.compose.v1", &compose, args, 2, NULL, &product) :
            mesh_call(ctx, &compose, args, 2, NULL, &product);
        assert(status == MESH_OK);
        for (size_t i = 0; i < 2; ++i) {
            MeshAxisGroup group;
            assert(mesh_value_axis_group(product, "input", i, &group) == MESH_OK && group.id_base == from[i]);
            assert(mesh_value_axis_group(product, "output", i, &group) == MESH_OK && group.id_base == to[i]);
        }
        product = check_relation_cells(ctx, product, domain, expected,
                                       domain == MESH_DOMAIN_Q ? 4 : domain == MESH_DOMAIN_MINPLUS ? 2 : 1);
        mesh_value_release(product);
    }
    MeshRelationInput malformed = right;
    malformed.row_ids = repeated;
    MeshValue *unchanged = x;
    assert(mesh_value_import(ctx, "relation.chain@1", &malformed, sizeof malformed, &unchanged) == MESH_INVALID);
    assert(unchanged == x);
    malformed.row_ids = permuted;
    MeshValue *misaligned = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &malformed, sizeof malformed, &misaligned) == MESH_OK);
    const MeshValue *bad[] = {x, misaligned};
    assert(mesh_call_specialist(ctx, "S14.relation.compose.v1", &compose, bad, 2, NULL, &unchanged) == MESH_INVALID);
    assert(unchanged == x);
    mesh_value_release(misaligned);
    malformed = left;
    malformed.rows = SIZE_MAX;
    assert(mesh_value_import(ctx, "relation.chain@1", &malformed, sizeof malformed, &unchanged) == MESH_RANGE);
    assert(unchanged == x);
    if (domain == MESH_DOMAIN_Q) {
        le[0].numerator.sign = -1;
        assert(mesh_value_import(ctx, "relation.chain@1", &left, sizeof left, &unchanged) == MESH_INVALID);
    }

    MeshAttr exponent = {"power", MESH_ATTR_U64, {.u64 = 0}};
    const MeshRequest power = {"relation.power", &exponent, 1};
    const MeshValue *base[] = {s};
    assert(mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &unchanged) == MESH_INVALID);
    const MeshAttr wrong_cell[] = {{"row", MESH_ATTR_U64, {.u64 = 2}}, {"col", MESH_ATTR_U64, {.u64 = 0}}};
    const MeshRequest malformed_cell = {"relation.endpoint", wrong_cell, 2},
                      missing_coordinate = {"relation.endpoint", wrong_cell, 1};
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &malformed_cell, base, 1, NULL, &unchanged) ==
           MESH_INVALID);
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &missing_coordinate, base, 1, NULL, &unchanged) ==
           MESH_INVALID);
    assert(unchanged == x);
    for (size_t steps = 0; steps <= 3; ++steps) {
        for (size_t i = 0; i < 4; ++i) {
            const int64_t identity = domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
            expected[i] = steps == 0 && i / 2 == i % 2 ? identity : zero;
            if (!steps) continue;
            const size_t paths = (size_t)1 << (steps - 1);
            for (size_t bits = 0; bits < paths; ++bits) {
                size_t previous = i / 2;
                int64_t cost = identity;
                for (size_t hop = 0; hop < steps; ++hop) {
                    const size_t next = hop + 1 == steps ? i % 2 : (bits >> hop) & 1;
                    cost = relation_path_product(domain, cost, sq[2 * previous + next]);
                    previous = next;
                }
                expected[i] = relation_path_sum(domain, expected[i], cost);
            }
        }
        exponent.as.u64 = steps;
        MeshValue *powered = NULL;
        const MeshApiStatus status = steps % 2 ? mesh_call(ctx, &power, base, 1, NULL, &powered) :
            mesh_call_specialist(ctx, "S14.relation.power.v1", &power, base, 1, NULL, &powered);
        assert(status == MESH_OK);
        powered = check_relation_cells(ctx, powered, domain, expected,
                                       domain == MESH_DOMAIN_Q ? (int64_t)1 << steps :
                                       domain == MESH_DOMAIN_MINPLUS ? 2 : 1);
        mesh_value_release(powered);
    }
    if (domain == MESH_DOMAIN_BOOL) {
        exponent.as.u64 = UINT64_MAX;
        MeshValue *powered = NULL;
        assert(mesh_call_specialist(ctx, "S14.relation.power.v1", &power, base, 1, NULL, &powered) == MESH_OK);
        powered = check_relation_cells(ctx, powered, domain, square_bool, one);
        mesh_value_release(powered);
    }
    const int id = (int)domain;
    printf("registration_oracle S14.relation.compose.v1 inputs=%d,%d domain=%d case=rectangular-semiring-product checks=4\n",
           id, id, id);
    printf("registration_oracle S14.relation.power.v1 inputs=%d domain=%d case=enumerated-semiring-paths checks=%d\n",
           id, id, domain == MESH_DOMAIN_BOOL ? 12 : 8);
    printf("registration_oracle S14.relation.endpoint.v1 inputs=%d domain=%d case=enumerated-semiring-endpoints checks=%d\n",
           id, id, domain == MESH_DOMAIN_BOOL ? 28 : 24);
    mesh_value_release(s);
    mesh_value_release(y);
    mesh_value_release(x);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static MeshValue *relation_cell(MeshContext *ctx, const MeshValue *relation, size_t row, size_t col)
{
    const MeshAttr at[] = {{"row", MESH_ATTR_U64, {.u64 = row}}, {"col", MESH_ATTR_U64, {.u64 = col}}};
    const MeshRequest endpoint = {"relation.endpoint", at, 2};
    const MeshValue *args[] = {relation};
    MeshValue *value = NULL;
    assert(mesh_call_specialist(ctx, "S14.relation.endpoint.v1", &endpoint, args, 1, NULL, &value) == MESH_OK);
    return value;
}

enum { CHAIN_LINKS = 4, CHAIN_CELLS = 6, CHAIN_COMMON = 210 };
static const size_t relation_chain_width[] = {2, 3, 2, 3, 2};
static const uint64_t relation_chain_ids[][3] = {{73, 19}, {4, 99, 22}, {81, 32}, {17, 7, 54}, {18, 109}};
static const uint32_t relation_chain_denominators[] = {6, 10, 14, 15};

typedef struct { int64_t entries[CHAIN_LINKS][CHAIN_CELLS]; } RelationChainFixture;

static RelationChainFixture relation_chain_fixture(MeshDomain domain)
{
    RelationChainFixture result = {{{2, 0, 0, 0, 5, 7}, {4, 0, 1, 2, 0, 3},
                                    {3, 0, 4, 0, 2, 5}, {1, 0, 0, 2, 3, 0}}};
    if (domain == MESH_DOMAIN_MINPLUS) {
        const int64_t inf = INT64_MAX;
        result = (RelationChainFixture){{{-3, inf, inf, 2, -5, 7}, {6, inf, -4, 1, inf, -2},
                                         {-7, inf, 3, inf, -5, 2}, {2, inf, inf, -6, 3, inf}}};
    } else if (domain == MESH_DOMAIN_BOOL) {
        for (size_t link = 0; link < CHAIN_LINKS; ++link)
            for (size_t i = 0; i < CHAIN_CELLS; ++i)
                result.entries[link][i] = result.entries[link][i] != 0;
    }
    return result;
}

/* Enumerate complete state sequences without contracting intermediate tables.
 * Products in Q use the product of the source denominators. In min-plus,
 * 210 is a common unit for every finite edge cost before taking the minimum. */
static int64_t relation_chain_oracle(const RelationChainFixture *fixture, MeshDomain domain, size_t links,
                                     int64_t *expected)
{
    size_t paths = 1;
    int64_t denominator = domain == MESH_DOMAIN_MINPLUS ? CHAIN_COMMON : 1;
    for (size_t k = 0; k < links; ++k) {
        if (k) paths *= relation_chain_width[k];
        if (domain == MESH_DOMAIN_Q) denominator *= relation_chain_denominators[k];
    }
    const size_t rows = relation_chain_width[0], cols = relation_chain_width[links];
    for (size_t row = 0; row < rows; ++row)
        for (size_t col = 0; col < cols; ++col) {
            int64_t aggregate = domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
            for (size_t path = 0; path < paths; ++path) {
                int64_t term = domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
                size_t digits = path, from = row;
                for (size_t k = 0; k < links; ++k) {
                    const size_t width = relation_chain_width[k + 1];
                    const size_t to = k + 1 == links ? col : digits % width;
                    digits /= width;
                    int64_t weight = fixture->entries[k][from * width + to];
                    if (domain == MESH_DOMAIN_MINPLUS && weight != INT64_MAX)
                        weight *= CHAIN_COMMON / relation_chain_denominators[k];
                    term = relation_path_product(domain, term, weight);
                    from = to;
                }
                aggregate = relation_path_sum(domain, aggregate, term);
            }
            expected[row * cols + col] = aggregate;
        }
    return denominator;
}

static MeshValue *import_relation_chain_link(MeshContext *ctx, MeshDomain domain, const int64_t *units,
                                             uint32_t denominator, size_t from, size_t to, const uint64_t *row_ids)
{
    const size_t rows = relation_chain_width[from], cols = relation_chain_width[to];
    uint32_t magnitudes[CHAIN_CELLS];
    MeshNumberInput entries[CHAIN_CELLS];
    assert(rows * cols <= CHAIN_CELLS);
    relation_entries(domain, units, rows * cols, &denominator, magnitudes, entries);
    const MeshRelationInput input = {domain, rows, cols, row_ids, relation_chain_ids[to], entries};
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &value) == MESH_OK);
    return value;
}

static void check_chain_relation(MeshContext *ctx, const MeshValue *relation, MeshDomain domain,
                                 size_t from, size_t to, const int64_t *expected, int64_t denominator)
{
    const size_t rows = relation_chain_width[from], cols = relation_chain_width[to];
    MeshValueInfo info;
    assert(mesh_value_describe(relation, &info) == MESH_OK && info.domain == domain &&
           info.guarantee == MESH_PRECISION_EXACT && !strcmp(info.format_id, "relation.chain@1"));
    for (size_t i = 0; i < rows; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(relation, "input", i, &axis) == MESH_OK && axis.id_base == relation_chain_ids[from][i]);
    }
    for (size_t i = 0; i < cols; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(relation, "output", i, &axis) == MESH_OK && axis.id_base == relation_chain_ids[to][i]);
    }
    MeshAxisGroup extra;
    assert(mesh_value_axis_group(relation, "input", rows, &extra) == MESH_RANGE);
    assert(mesh_value_axis_group(relation, "output", cols, &extra) == MESH_RANGE);
    for (size_t i = 0; i < rows; ++i)
        for (size_t j = 0; j < cols; ++j) {
            MeshValue *cell = relation_cell(ctx, relation, i, j);
            assert_relation_scalar(ctx, cell, domain, expected[i * cols + j], denominator);
            mesh_value_release(cell);
        }
}

static MeshApiStatus compose_chain_pair(MeshContext *ctx, const MeshValue *left, const MeshValue *right,
                                        bool pinned, MeshValue **out)
{
    const MeshValue *args[] = {left, right};
    const MeshRequest compose = {.operation_id = "relation.compose"};
    return pinned ? mesh_call_specialist(ctx, "S14.relation.compose.v1", &compose, args, 2, NULL, out) :
                    mesh_call(ctx, &compose, args, 2, NULL, out);
}

static size_t check_relation_chain_plan(MeshContext *ctx, MeshDomain domain, const RelationChainFixture *fixture,
                                        MeshValue *const *links, const int64_t *expected, int64_t denominator)
{
    MeshGraph *graph = NULL;
    assert(mesh_graph_create(ctx, &graph) == MESH_OK);
    MeshNodeId slots[CHAIN_LINKS], parts[2], outputs[2];
    const MeshRequest compose = {.operation_id = "relation.compose"};
    for (size_t i = 0; i < CHAIN_LINKS; ++i)
        assert(mesh_graph_input(graph, i, &slots[i]) == MESH_OK);
    assert(mesh_graph_add(graph, &compose, slots, 2, &parts[0]) == MESH_OK);
    assert(mesh_graph_add(graph, &compose, slots + 2, 2, &parts[1]) == MESH_OK);
    assert(mesh_graph_add(graph, &compose, parts, 2, &outputs[1]) == MESH_OK);
    outputs[0] = parts[0];
    assert(mesh_graph_set_outputs(graph, outputs, 2) == MESH_OK);
    const MeshValue *args[] = {links[0], links[1], links[2], links[3]};
    MeshPlan *plan = NULL;
    assert(mesh_plan_compile(ctx, graph, args, CHAIN_LINKS, NULL, &plan) == MESH_OK);
    mesh_graph_release(graph);
    int64_t prefix[4];
    const int64_t prefix_denominator = relation_chain_oracle(fixture, domain, 2, prefix);
    size_t width = 0;
    for (size_t replay = 0; replay < 2; ++replay) {
        MeshValue *values[2] = {NULL, NULL};
        assert(mesh_plan_run(ctx, plan, args, CHAIN_LINKS, values, 2) == MESH_OK);
        check_chain_relation(ctx, values[0], domain, 0, 2, prefix, prefix_denominator);
        check_chain_relation(ctx, values[1], domain, 0, 4, expected, denominator);
        MeshValueInfo info;
        assert(mesh_value_describe(values[1], &info) == MESH_OK);
        width = info.coefficient_bits_upper;
        if (!replay) {
            const uint64_t reversed[] = {relation_chain_ids[2][1], relation_chain_ids[2][0]};
            MeshValue *changed = import_relation_chain_link(ctx, domain, fixture->entries[2],
                                                           relation_chain_denominators[2], 2, 3, reversed);
            const MeshValue *replacement[] = {links[0], links[1], changed, links[3]};
            MeshValue *untouched[] = {values[0], values[1]};
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(mesh_plan_run(ctx, plan, replacement, CHAIN_LINKS, untouched, 2) == MESH_STALE_PLAN);
            assert(untouched[0] == values[0] && untouched[1] == values[1]);
            const MeshAccounting after = mesh_context_usage(ctx);
            assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            mesh_value_release(changed);
        }
        mesh_value_release(values[1]);
        mesh_value_release(values[0]);
    }
    mesh_plan_release(plan);
    return width;
}

static void import_chain_links(MeshContext *ctx, MeshDomain domain, const RelationChainFixture *fixture, MeshValue **links)
{
    for (size_t k = 0; k < CHAIN_LINKS; ++k)
        links[k] = import_relation_chain_link(ctx, domain, fixture->entries[k], relation_chain_denominators[k],
                                             k, k + 1, relation_chain_ids[k]);
}

static void check_chain_relation_cap(MeshDomain domain, const RelationChainFixture *fixture,
                                     const int64_t *expected, int64_t denominator, size_t width, bool admit)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    config.budget.max_coefficient_bits = width - !admit;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *links[CHAIN_LINKS], *left = NULL, *right = NULL;
    import_chain_links(ctx, domain, fixture, links);
    assert(compose_chain_pair(ctx, links[0], links[1], true, &left) == MESH_OK);
    assert(compose_chain_pair(ctx, links[2], links[3], true, &right) == MESH_OK);
    MeshValue *out = left;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = compose_chain_pair(ctx, left, right, true, &out);
    if (admit) {
        assert(status == MESH_OK);
        check_chain_relation(ctx, out, domain, 0, 4, expected, denominator);
        mesh_value_release(out);
    } else {
        assert(status == MESH_BUDGET && out == left);
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
    }
    mesh_value_release(right);
    mesh_value_release(left);
    for (size_t i = 0; i < CHAIN_LINKS; ++i) mesh_value_release(links[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

static void check_rectangular_relation_chain(MeshDomain domain)
{
    const RelationChainFixture fixture = relation_chain_fixture(domain);
    int64_t expected[4];
    const int64_t denominator = relation_chain_oracle(&fixture, domain, CHAIN_LINKS, expected);
    assert(expected[1] == (domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0));
    assert(expected[0] != (domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0));
    MeshConfig config = mesh_config_default();
    config.budget.work_units = SIZE_MAX;
    if (domain == MESH_DOMAIN_BOOL) config.budget.max_coefficient_bits = 1;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    MeshValue *links[CHAIN_LINKS], *left = NULL, *right = NULL;
    import_chain_links(ctx, domain, &fixture, links);
    for (size_t association = 0; association < 2; ++association) {
        const bool reverse = association != 0;
        const size_t head = reverse ? CHAIN_LINKS - 1 : 0;
        MeshValue *chain = links[head];
        assert(mesh_value_retain(chain) == MESH_OK);
        for (size_t k = 1; k < CHAIN_LINKS; ++k) {
            const size_t next = reverse ? head - k : k;
            const MeshValue *a = reverse ? links[next] : chain;
            const MeshValue *b = reverse ? chain : links[next];
            MeshValue *product = NULL;
            assert(compose_chain_pair(ctx, a, b, !reverse, &product) == MESH_OK);
            mesh_value_release(chain);
            chain = product;
        }
        check_chain_relation(ctx, chain, domain, 0, 4, expected, denominator);
        mesh_value_release(chain);
    }
    const size_t width = check_relation_chain_plan(ctx, domain, &fixture, links, expected, denominator);
    const int64_t zero = domain == MESH_DOMAIN_MINPLUS ? INT64_MAX : 0;
    const int64_t one = domain == MESH_DOMAIN_MINPLUS ? 0 : 1;
    const int64_t identity[] = {one, zero, zero, one};
    MeshValue *first = import_relation_chain_link(ctx, domain, identity, 1, 0, 0, relation_chain_ids[0]);
    MeshValue *last = import_relation_chain_link(ctx, domain, identity, 1, 4, 4, relation_chain_ids[4]);
    assert(compose_chain_pair(ctx, first, links[0], true, &left) == MESH_OK);
    assert(compose_chain_pair(ctx, links[3], last, false, &right) == MESH_OK);
    const bool rational = domain == MESH_DOMAIN_Q || domain == MESH_DOMAIN_MINPLUS;
    check_chain_relation(ctx, left, domain, 0, 1, fixture.entries[0], rational ? relation_chain_denominators[0] : 1);
    check_chain_relation(ctx, right, domain, 3, 4, fixture.entries[3], rational ? relation_chain_denominators[3] : 1);
    mesh_value_release(right);
    mesh_value_release(left);
    mesh_value_release(last);
    mesh_value_release(first);
    for (size_t i = 0; i < CHAIN_LINKS; ++i) mesh_value_release(links[i]);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    if (domain == MESH_DOMAIN_BOOL) {
        assert(width == 1);
    } else {
        assert(width > 1);
        check_chain_relation_cap(domain, &fixture, expected, denominator, width, false);
        check_chain_relation_cap(domain, &fixture, expected, denominator, width, true);
    }
}

static void check_default_relation_power(void)
{
    enum { states = 16, hops = 4 };
    const uint32_t one = 1;
    uint64_t labels[states];
    MeshNumberInput entries[states * states] = {0};
    for (size_t i = 0; i < states; ++i) {
        labels[i] = 20 + 2 * i;
        entries[states * i + (i + 1) % states].numerator = (MeshIntegerInput){1, 1, &one};
        entries[states * i + (i + 2) % states].numerator = (MeshIntegerInput){1, 1, &one};
    }
    const MeshRelationInput input = {MESH_DOMAIN_NAT, states, states, labels, labels, entries};
    const MeshAttr exponent = {.key = "power", .kind = MESH_ATTR_U64, .as.u64 = hops};
    const MeshRequest power = {"relation.power", &exponent, 1};
    MeshContext *ctx = NULL;
    MeshValue *matrix = NULL, *powered = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "relation.chain@1", &input, sizeof input, &matrix) == MESH_OK);
    const MeshValue *args[] = {matrix};
    const MeshApiStatus status = mesh_call_specialist(ctx, "S14.relation.power.v1", &power, args, 1, NULL, &powered);
    if (status != MESH_OK)
        fprintf(stderr, "16-state natural relation power: %s\n", mesh_status_string(status));
    assert(status == MESH_OK);
    const int64_t counts[] = {1, 4, 6, 4, 1};
    for (size_t col = 0; col < states; ++col) {
        MeshValue *value = relation_cell(ctx, powered, 0, col);
        int64_t actual = -1;
        const int64_t expected = col >= hops && col <= 2 * hops ? counts[col - hops] : 0;
        assert(mesh_value_get_i64(ctx, value, &actual) == MESH_OK && actual == expected);
        mesh_value_release(value);
    }
    mesh_value_release(powered);
    mesh_value_release(matrix);
    assert(mesh_context_destroy(ctx) == MESH_OK);
}

enum { MIXED_RELATION_STATES = 3, MIXED_RELATION_HOPS = 6, MIXED_RELATION_CELLS = 9 };
