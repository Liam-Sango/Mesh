enum { BDD_WORK_AXES = 16, BDD_WORK_NODES = 2 * BDD_WORK_AXES, BDD_WORK_SEARCH_BYTES = 256 * 1024 };

typedef struct { size_t work, bytes; } BddWorkCap;
typedef struct {
    MeshBddInput model;
    int64_t expected;
} BddWorkCase;
typedef struct {
    MeshApiStatus status;
    const char *stage;
    size_t work, peak, importing, counting, decoding;
} BddWorkTrial;
typedef enum { BDD_CLAUSES, BDD_PARITY, BDD_MIXED } BddWorkProfile;
typedef struct {
    size_t length;
    uint32_t negatives;
    bool parity, odd;
} BddWorkBlock;

static size_t bdd_cap_resident(void)
{
    return sizeof(BddWorkCase) + sizeof(MeshRequest) + BDD_WORK_AXES * sizeof(uint64_t) +
           BDD_WORK_NODES * sizeof(MeshBddNode);
}

static size_t bdd_cap_level(const MeshBddInput *model, size_t id)
{
    return id < 2 ? model->axis_count : model->nodes[id - 2].level;
}

static void bdd_cap_validate(const MeshBddInput *model)
{
    const size_t n = model->axis_count, nodes = model->node_count;
    if (n > BDD_WORK_AXES || nodes > BDD_WORK_NODES || model->root >= nodes + 2 ||
        (n && !model->axis_ids) || (nodes && !model->nodes)) exit(2);
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < i; ++j)
            if (model->axis_ids[i] == model->axis_ids[j]) exit(2);
    for (size_t i = 0; i < nodes; ++i) {
        const MeshBddNode x = model->nodes[i];
        if (x.level >= n || x.low >= i + 2 || x.high >= i + 2 || x.low == x.high ||
            bdd_cap_level(model, x.low) <= x.level || bdd_cap_level(model, x.high) <= x.level) exit(2);
        for (size_t j = 0; j < i; ++j) {
            const MeshBddNode *prior = &model->nodes[j];
            if (prior->level == x.level && prior->low == x.low && prior->high == x.high) exit(2);
        }
    }
}

static uint64_t bdd_cap_counts(const MeshBddInput *model)
{
    uint64_t *counts = malloc((model->node_count + 2) * sizeof *counts);
    if (!counts) exit(1);
    counts[0] = 0;
    counts[1] = 1;
    for (size_t i = 0; i < model->node_count; ++i) {
        const MeshBddNode x = model->nodes[i];
        const size_t next = x.level + 1;
        const uint64_t low = counts[x.low] << (bdd_cap_level(model, x.low) - next);
        const uint64_t high = counts[x.high] << (bdd_cap_level(model, x.high) - next);
        counts[i + 2] = low + high;
    }
    const uint64_t result = counts[model->root] << bdd_cap_level(model, model->root);
    free(counts);
    return result;
}

static uint64_t bdd_cap_assignments(const MeshBddInput *model)
{
    const uint64_t assignments = UINT64_C(1) << model->axis_count;
    uint64_t accepted = 0;
    for (uint64_t bits = 0; bits < assignments; ++bits) {
        size_t id = model->root;
        while (id >= 2) {
            const MeshBddNode *x = &model->nodes[id - 2];
            id = (bits >> x->level) & 1u ? x->high : x->low;
        }
        accepted += id == 1;
    }
    return accepted;
}

static BddWorkCap bdd_reference_cap(const BddWorkCase *test, bool explicit)
{
    const size_t n = test->model.axis_count, nodes = test->model.node_count;
    const size_t axis_pairs = n * (n - 1) / 2, node_pairs = nodes * (nodes - 1) / 2;
    const size_t assignments = (size_t)1 << n, slots = (nodes + 2) * sizeof(uint64_t);
    /* §02 mesh.work.v1 source ceilings. Both jobs validate the supplied
     * node order, axis uniqueness and reduction. Charge outer visits and
     * per-pair comparisons, including indexing and loop exits. The DP
     * visits every node once, with fixed-width shifts, table reads,
     * output writes and loop control. Explicit traversal budgets the
     * full ordered depth for every assignment, even for skipped levels
     * or early terminals. Output materialization includes the i64 bytes. */
    const size_t validation = 256 + 128 * (n + nodes) + 16 * axis_pairs + 32 * node_pairs;
    const size_t computation = explicit ? assignments * (32 + 64 * n) + 128 : 128 + 96 * nodes + slots;
    return (BddWorkCap){validation + computation + sizeof(int64_t),
                       bdd_cap_resident() + (explicit ? 0 : slots) + sizeof(int64_t) + 256};
}

static MeshApiStatus bdd_reference_at_cap(const BddWorkCase *test, bool explicit, BddWorkCap bound, BddWorkCap cap)
{
    if (cap.work < bound.work || cap.bytes < bound.bytes) return MESH_BUDGET;
    bdd_cap_validate(&test->model);
    const uint64_t count = explicit ? bdd_cap_assignments(&test->model) : bdd_cap_counts(&test->model);
    const int64_t value = (int64_t)count; /* At most 2^16 assignments. */
    if (value != test->expected) exit(2);
    return MESH_OK;
}

static BddWorkTrial bdd_mesh_at_cap(const BddWorkCase *test, bool pinned, BddWorkCap cap)
{
    const MeshRequest request = {.operation_id = "constraints.count"};
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = bdd_cap_resident();
    config.budget.output_bytes = sizeof(int64_t);
    MeshContext *ctx = NULL;
    MeshValue *diagram = NULL, *answer = NULL;
    BddWorkTrial trial = {.status = mesh_context_create(&config, &ctx), .stage = "context"};
    if (trial.status == MESH_OK) {
        trial.stage = "import";
        trial.status = mesh_value_import(ctx, "bool.robdd@1", &test->model, sizeof test->model, &diagram);
        trial.importing = mesh_context_usage(ctx).charged_work;
        if (trial.status != MESH_OK && diagram) exit(2);
    }
    if (trial.status == MESH_OK) {
        const MeshValue *operands[] = {diagram};
        MeshValue *value = diagram;
        trial.stage = "count";
        trial.status = pinned ? mesh_call_specialist(ctx, "S32.robdd.count.v1", &request, operands, 1, NULL, &value)
                              : mesh_call(ctx, &request, operands, 1, NULL, &value);
        trial.counting = mesh_context_usage(ctx).charged_work - trial.importing;
        if (trial.status == MESH_OK) answer = value;
        else if (value != diagram) exit(2);
    }
    if (trial.status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(answer, &info));
        if (info.domain != MESH_DOMAIN_NAT || info.guarantee != MESH_PRECISION_EXACT) exit(2);
        const size_t before = mesh_context_usage(ctx).charged_work;
        int64_t decoded = INT64_MIN;
        trial.stage = "decode";
        trial.status = mesh_value_get_i64(ctx, answer, &decoded);
        trial.decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial.status == MESH_OK) {
            if (decoded != test->expected) exit(2);
            trial.stage = "complete";
        } else if (decoded != INT64_MIN) {
            exit(2);
        }
    }
    if (trial.status != MESH_BUDGET) CHECK(trial.status);
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial.work = used.charged_work;
        trial.peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || trial.work > cap.work || trial.peak > cap.bytes ||
            used.emitted_bytes != (trial.status == MESH_OK ? sizeof(int64_t) : 0)) exit(2);
        mesh_value_release(answer);
        mesh_value_release(diagram);
        CHECK(mesh_context_destroy(ctx));
    }
    return trial;
}

static size_t bdd_mesh_minimum(const BddWorkCase *test, bool pinned, BddWorkCap cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work;
    size_t lo = 0, hi = *limit;
    CHECK(bdd_mesh_at_cap(test, pinned, cap).status);
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (bdd_mesh_at_cap(test, pinned, cap).status == MESH_OK) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void bdd_cap_adjacent(const char *label, const BddWorkCase *test, BddWorkCap cap,
                             BddWorkCap dp, BddWorkCap explicit, bool by_bytes)
{
    if (by_bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !by_bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const BddWorkTrial direct = bdd_mesh_at_cap(test, true, cap);
    const BddWorkTrial routed = bdd_mesh_at_cap(test, false, cap);
    const MeshApiStatus a = bdd_reference_at_cap(test, false, dp, cap);
    const MeshApiStatus b = bdd_reference_at_cap(test, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK) exit(2);
    printf("work_caps_bdd_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " dp=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s\n",
           label, by_bytes ? "bytes" : "work", cap.work, cap.bytes, recurrence_cap_status(a), recurrence_cap_status(b),
           recurrence_cap_status(direct.status), recurrence_cap_status(routed.status), direct.stage, routed.stage);
}

static size_t bdd_cap_add_node(MeshBddNode *nodes, size_t *count, size_t level, size_t low, size_t high)
{
    if (*count == BDD_WORK_NODES || low == high) exit(2);
    nodes[*count] = (MeshBddNode){level, low, high};
    return (*count)++ + 2;
}

static size_t bdd_cap_block(const BddWorkBlock *block, const size_t *levels, size_t tail,
                            MeshBddNode *nodes, size_t *count)
{
    if (!block->parity) {
        size_t fail = 0;
        for (size_t j = block->length; j-- > 0;) {
            const bool negative = (block->negatives >> j) & 1u;
            fail = bdd_cap_add_node(nodes, count, levels[j], negative ? tail : fail, negative ? fail : tail);
        }
        return fail;
    }
    /* A parity block shares the two residual parity states at each
     * deeper level. Append only the selected state at the root. */
    size_t residual[2] = {tail, 0};
    for (size_t j = block->length; j-- > 1;) {
        const bool negative = (block->negatives >> j) & 1u;
        const size_t even = bdd_cap_add_node(nodes, count, levels[j], residual[negative], residual[!negative]);
        const size_t odd = bdd_cap_add_node(nodes, count, levels[j], residual[!negative], residual[negative]);
        residual[0] = even;
        residual[1] = odd;
    }
    const bool required = block->odd ^ ((block->negatives & 1u) != 0);
    return bdd_cap_add_node(nodes, count, levels[0], residual[required], residual[!required]);
}

static BddWorkCase bdd_cap_fixture(size_t n, size_t active, size_t block_cap, BddWorkProfile profile, uint32_t seed,
                                  uint64_t *axes, MeshBddNode *nodes)
{
    if (!active || active > n || n > BDD_WORK_AXES || !block_cap || block_cap > 4) exit(2);
    uint32_t state = seed;
    size_t levels[BDD_WORK_AXES];
    BddWorkBlock blocks[BDD_WORK_AXES];
    size_t count = 0, block_count = 0, root = 1;
    int64_t expected = INT64_C(1) << (n - active);
    for (size_t i = 0; i < n; ++i) axes[i] = UINT64_C(1000) + 31 * seed + 7 * i;
    /* Partition the ordered axes into segments and pick one level in
     * each segment. All unselected axes are free in the count. */
    for (size_t i = 0; i < active; ++i) {
        const size_t first = i * n / active, end = (i + 1) * n / active;
        levels[i] = first + (matrix_word(&state) >> 16) % (end - first);
    }
    for (size_t remaining = active; remaining;) {
        const size_t max = remaining < block_cap ? remaining : block_cap;
        const size_t length = block_count ? 1 + (matrix_word(&state) >> 16) % max : max;
        const bool parity = profile == BDD_PARITY || (profile == BDD_MIXED && block_count % 2 != 0);
        const uint32_t word = matrix_word(&state), mask = (UINT32_C(1) << length) - 1;
        blocks[block_count++] = (BddWorkBlock){length, (word >> 8) & mask, parity, (word >> 31) != 0};
        /* Signed OR excludes exactly one assignment. Either parity
         * accepts half. The blocks use disjoint axes, so multiply. */
        expected *= parity ? INT64_C(1) << (length - 1) : (INT64_C(1) << length) - 1;
        remaining -= length;
    }
    for (size_t j = block_count; j-- > 0;) {
        active -= blocks[j].length;
        root = bdd_cap_block(&blocks[j], levels + active, root, nodes, &count);
    }
    return (BddWorkCase){{n, count, root, axes, nodes}, expected};
}

static void bdd_work_cap_case(size_t n, size_t active, size_t block_cap, BddWorkProfile profile, uint32_t seed)
{
    uint64_t axes[BDD_WORK_AXES];
    MeshBddNode nodes[BDD_WORK_NODES];
    const BddWorkCase test = bdd_cap_fixture(n, active, block_cap, profile, seed, axes, nodes);
    const BddWorkCap dp = bdd_reference_cap(&test, false), explicit = bdd_reference_cap(&test, true);
    const BddWorkCap search = {UINT32_MAX, BDD_WORK_SEARCH_BYTES};
    const size_t direct_work = bdd_mesh_minimum(&test, true, search, false);
    const size_t routed_work = bdd_mesh_minimum(&test, false, search, false);
    const size_t work = recurrence_cap_max(recurrence_cap_max(direct_work, routed_work),
                                           recurrence_cap_max(dp.work, explicit.work));
    const BddWorkCap fixed_work = {work, search.bytes};
    const size_t direct_bytes = bdd_mesh_minimum(&test, true, fixed_work, true);
    const size_t routed_bytes = bdd_mesh_minimum(&test, false, fixed_work, true);
    const BddWorkCap cap = {work, recurrence_cap_max(recurrence_cap_max(direct_bytes, routed_bytes),
                                                     recurrence_cap_max(dp.bytes, explicit.bytes))};
    BenchTimes samples = {0};
    BddWorkTrial direct = {.status = MESH_INTERNAL};
    BddWorkTrial routed = {.status = MESH_INTERNAL};
    MeshApiStatus checked2 = MESH_INTERNAL;
    MeshApiStatus checked3 = MESH_INTERNAL;
    MEASURE_SET(true,
        MEASURE_TRIAL(samples.direct, direct, bdd_mesh_at_cap(&test, true, cap)),
        MEASURE_TRIAL(samples.routed, routed, bdd_mesh_at_cap(&test, false, cap)),
        MEASURE(samples.structured, checked2, bdd_reference_at_cap(&test, false, dp, cap)),
        MEASURE(samples.explicit_job, checked3, bdd_reference_at_cap(&test, true, explicit, cap)));
    CHECK(direct.status);
    CHECK(routed.status);
    CHECK(checked2);
    CHECK(checked3);
    const char *profiles[] = {"clauses", "parity", "mixed"};
    char label[160];
    snprintf(label, sizeof label, "profile=%s axes=%zu active=%zu nodes=%zu block_cap=%zu width=1 seed=%u assignments=%zu",
             profiles[profile], n, active, test.model.node_count, block_cap, (unsigned)seed, (size_t)1 << n);
    print_times(&samples, true);
    printf("work_caps_bdd %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output=i64:%zu result=%" PRId64
           " dp=ok explicit=ok direct=ok routed=ok dp_upper_work=%zu explicit_upper_work=%zu"
           " dp_upper_bytes=%zu explicit_upper_bytes=%zu direct_min_work=%zu routed_min_work=%zu work_search_byte_cap=%d"
           " direct_min_bytes=%zu routed_min_bytes=%zu direct_charged_work=%zu routed_charged_work=%zu"
           " direct_import_work=%zu direct_count_work=%zu direct_decode_work=%zu"
           " routed_import_work=%zu routed_count_work=%zu routed_decode_work=%zu"
           " direct_peak_bytes=%zu routed_peak_bytes=%zu\n",
           label, cap.work, cap.bytes, sizeof test.expected, test.expected, dp.work, explicit.work, dp.bytes, explicit.bytes,
           direct_work, routed_work, BDD_WORK_SEARCH_BYTES, direct_bytes, routed_bytes, direct.work, routed.work,
           direct.importing, direct.counting, direct.decoding, routed.importing, routed.counting, routed.decoding,
           direct.peak, routed.peak);
    bench_timing_next_row();
    bdd_cap_adjacent(label, &test, cap, dp, explicit, false);
    bdd_cap_adjacent(label, &test, cap, dp, explicit, true);
}

static void run_bdd_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        bdd_work_cap_case(6, 4, 2, BDD_CLAUSES, seed);
        bdd_work_cap_case(11, 7, 3, BDD_PARITY, seed);
        bdd_work_cap_case(16, 13, 4, BDD_MIXED, seed);
    }
}
