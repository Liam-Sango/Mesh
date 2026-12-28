enum { TROPICAL_CAP_AXES = 12, TROPICAL_CAP_RANK = 4, TROPICAL_CAP_BYTES = 128 * 1024 };

typedef struct {
    int64_t minimum;
    uint64_t row, coordinates[TROPICAL_CAP_AXES];
} TropicalCapWitness;

typedef struct {
    uint64_t labels[TROPICAL_CAP_AXES], arities[TROPICAL_CAP_AXES];
    size_t axes, rank, row_cells, assignments, infinite;
    int64_t costs[3 * TROPICAL_CAP_AXES * TROPICAL_CAP_RANK];
    bool blocked[3 * TROPICAL_CAP_AXES * TROPICAL_CAP_RANK], feasible;
    TropicalCapWitness expected;
} TropicalCapFixture;

typedef struct {
    CpWorkTrial trial;
    size_t stored, bits, emitted;
    double times[3];
} TropicalCapTrial;

static const MeshAttr tropical_cap_mode = {"mode", MESH_ATTR_STRING, {.string = "min_with_witness"}};
static const MeshRequest tropical_cap_request = {"function.extrema", &tropical_cap_mode, 1};
static const char tropical_cap_pin[] = "S34.tropical.extrema.v1";

static TropicalCapFixture tropical_cap_fixture(size_t axes, size_t rank, unsigned width, uint32_t seed, bool feasible)
{
    if (axes < 2 || axes > TROPICAL_CAP_AXES || rank < 2 || rank > TROPICAL_CAP_RANK || width < 4 || width > 10) exit(2);
    TropicalCapFixture f = {.axes = axes, .rank = rank, .assignments = 1, .feasible = feasible};
    const size_t first = rank > 2 && seed % 2 ? 1 : 0;
    f.expected.row = first;
    for (size_t i = 0; i < axes; ++i) {
        f.labels[i] = 17 + 3 * (axes - i);
        f.arities[i] = 2 + (i + seed) % 2;
        f.row_cells += (size_t)f.arities[i];
        f.assignments *= (size_t)f.arities[i];
    }
    uint32_t state = seed;
    for (size_t r = 0; r < rank; ++r) {
        const bool dead_row = !feasible || r < first;
        size_t offset = r * f.row_cells;
        for (size_t i = 0; i < axes; ++i) {
            const size_t arity = (size_t)f.arities[i];
            const int64_t core = i ? -(int64_t)((i + seed) % 3) : -(INT64_C(1) << (width - 1)) - (int64_t)seed;
            const int64_t minimum = core + (!i && r > first + 1 ? 2 + (int64_t)r : 0);
            size_t preferred = next_tensor_word(&state) % arity;
            /* The tied second row has a smaller first coordinate. The
             * contract still chooses the first row before comparing axes. */
            if (!i) preferred = r == first ? arity - 1 : 0;
            if (i + 1 == axes) preferred = 0;
            if (r == first) {
                f.expected.minimum += minimum;
                f.expected.coordinates[i] = preferred;
            }
            for (size_t coordinate = 0; coordinate < arity; ++coordinate) {
                const uint32_t draw = next_tensor_word(&state);
                const bool local_tie = i + 1 == axes && coordinate == arity - 1;
                const size_t j = offset + coordinate;
                if (coordinate == preferred || local_tie) {
                    f.costs[j] = minimum;
                    f.blocked[j] = dead_row && i == (r + seed) % axes;
                } else {
                    f.costs[j] = minimum + 1 + draw % 5;
                    f.blocked[j] = (dead_row && i == (r + seed) % axes) || draw % 3 == 0;
                }
                f.infinite += f.blocked[j];
            }
            offset += arity;
        }
    }
    if (!f.infinite && !feasible) exit(2);
    return f;
}

static size_t tropical_cap_output(const TropicalCapFixture *f)
{
    return 2 * sizeof(int64_t) + f->axes * sizeof(uint64_t);
}

static size_t tropical_cap_resident(void)
{
    return sizeof(TropicalCapFixture) + sizeof(MeshTropicalI64Input) + sizeof tropical_cap_request +
           sizeof tropical_cap_mode + sizeof "min_with_witness";
}

static MeshApiStatus tropical_cap_factored(const TropicalCapFixture *f, TropicalCapWitness *out)
{
    TropicalCapWitness best = {.minimum = INT64_MAX};
    for (size_t row = 0; row < f->rank; ++row) {
        TropicalCapWitness candidate = {.row = row};
        size_t offset = row * f->row_cells, axis = 0;
        for (; axis < f->axes; ++axis) {
            int64_t local = INT64_MAX;
            for (size_t x = 0; x < f->arities[axis]; ++x)
                if (!f->blocked[offset + x] && f->costs[offset + x] < local) {
                    local = f->costs[offset + x];
                    candidate.coordinates[axis] = x;
                }
            if (local == INT64_MAX) break;
            candidate.minimum += local;
            offset += (size_t)f->arities[axis];
        }
        if (axis == f->axes && candidate.minimum < best.minimum) best = candidate;
    }
    if (best.minimum == INT64_MAX) return MESH_INVALID;
    *out = best;
    return MESH_OK;
}

static MeshApiStatus tropical_cap_explicit(const TropicalCapFixture *f, TropicalCapWitness *out)
{
    TropicalCapWitness best = {.minimum = INT64_MAX};
    for (size_t row = 0; row < f->rank; ++row)
        for (size_t index = 0; index < f->assignments; ++index) {
            TropicalCapWitness candidate = {.row = row};
            size_t coordinates = index, end = (row + 1) * f->row_cells;
            bool valid = true;
            for (size_t axis = f->axes; axis-- > 0;) {
                const size_t arity = (size_t)f->arities[axis];
                const size_t x = coordinates % arity;
                coordinates /= arity;
                end -= arity;
                candidate.coordinates[axis] = x;
                if (f->blocked[end + x]) {
                    valid = false;
                    break;
                }
                candidate.minimum += f->costs[end + x];
            }
            if (valid && candidate.minimum < best.minimum) best = candidate;
        }
    if (best.minimum == INT64_MAX) return MESH_INVALID;
    *out = best;
    return MESH_OK;
}

static bool tropical_cap_completed(const TropicalCapFixture *f, MeshApiStatus status)
{
    return status == (f->feasible ? MESH_OK : MESH_INVALID);
}

static void tropical_cap_check(const TropicalCapFixture *f, MeshApiStatus status, const char *stage)
{
    if (!tropical_cap_completed(f, status)) {
        fprintf(stderr, "S34 witness axes=%zu rank=%zu feasible=%d at %s: %s\n",
                f->axes, f->rank, (int)f->feasible, stage, mesh_status_string(status));
        exit(2);
    }
}

static CpWorkLimit tropical_cap_reference_limit(const TropicalCapFixture *f, bool explicit)
{
    /* mesh.work.v1 ceiling includes canonical output materialization.
     * Allow 56 units per local min/flag read, 48 per axis to add and
     * update a witness, 64 per mixed-radix explicit axis plus a complete
     * fixed-size witness initialization and copy per assignment or row. */
    const size_t witness = 32 + 2 * sizeof(TropicalCapWitness);
    const size_t compute = explicit ? f->rank * f->assignments * (witness + 64 * f->axes)
                                    : f->rank * (witness + 56 * f->row_cells + 48 * f->axes);
    return (CpWorkLimit){compute + 128 + tropical_cap_output(f),
                         tropical_cap_resident() + 3 * sizeof(TropicalCapWitness) + 160};
}

static MeshApiStatus tropical_cap_reference_at_limit(const TropicalCapFixture *f, bool explicit,
                                                      CpWorkLimit need, CpWorkLimit cap)
{
    if (cap.work < need.work || cap.bytes < need.bytes) return MESH_BUDGET;
    TropicalCapWitness result = {.minimum = INT64_MIN, .row = UINT64_MAX};
    const MeshApiStatus status = explicit ? tropical_cap_explicit(f, &result) : tropical_cap_factored(f, &result);
    tropical_cap_check(f, status, explicit ? "enumeration" : "factored");
    if (status == MESH_OK) {
        if (result.minimum != f->expected.minimum || result.row != f->expected.row ||
            memcmp(result.coordinates, f->expected.coordinates, f->axes * sizeof *result.coordinates)) exit(2);
        sink = result.minimum;
    } else if (result.minimum != INT64_MIN || result.row != UINT64_MAX) {
        exit(2);
    }
    return status;
}

static MeshApiStatus tropical_cap_import(MeshContext *ctx, const TropicalCapFixture *f, MeshValue **out)
{
    const size_t cells = f->row_cells * f->rank;
    const MeshTropicalI64Input input = {{f->labels, f->arities, f->axes, f->rank, f->costs, cells}, f->blocked, cells};
    return mesh_value_import(ctx, "function.cp_tropical@1", &input, sizeof input, out);
}

static MeshApiStatus tropical_cap_context(CpWorkLimit cap, size_t output, MeshContext **ctx)
{
    MeshConfig config = mesh_config_default();
    config.budget.work_units = cap.work;
    config.budget.live_bytes = cap.bytes;
    config.budget.resident_bytes = tropical_cap_resident();
    config.budget.output_bytes = output;
    return mesh_context_create(&config, ctx);
}

static MeshApiStatus tropical_cap_decode(MeshContext *ctx, const TropicalCapFixture *f, MeshValue *tuple,
                                          size_t *emitted)
{
    size_t children = 0;
    CHECK(mesh_tuple_size(tuple, &children));
    if (children != 3) exit(2);
    const int64_t expected[] = {f->expected.minimum, (int64_t)f->expected.row};
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *scalar = NULL;
        MeshApiStatus status = mesh_tuple_get(ctx, tuple, i, &scalar);
        if (status != MESH_OK) return status;
        int64_t got = INT64_MIN;
        status = mesh_value_get_i64(ctx, scalar, &got);
        mesh_value_release(scalar);
        if (status != MESH_OK) {
            if (got != INT64_MIN) exit(2);
            return status;
        }
        if (got != expected[i]) exit(2);
        *emitted += sizeof got;
    }
    MeshValue *vector = NULL;
    MeshApiStatus status = mesh_tuple_get(ctx, tuple, 2, &vector);
    if (status != MESH_OK) return status;
    MeshBlob coordinates = {0};
    status = mesh_value_export(ctx, vector, "array/row-major-u64", NULL, 0, &coordinates);
    mesh_value_release(vector);
    if (status == MESH_OK) {
        if (coordinates.size != f->axes * sizeof(uint64_t) ||
            memcmp(coordinates.data, f->expected.coordinates, coordinates.size)) exit(2);
        *emitted += coordinates.size;
        mesh_blob_release(ctx, &coordinates);
    } else if (coordinates.data || coordinates.size || coordinates._owned) {
        exit(2);
    }
    return status;
}

static TropicalCapTrial tropical_cap_mesh_at_limit(const TropicalCapFixture *f, bool pinned, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshValue *input = NULL, *witness = NULL;
    TropicalCapTrial run = {0};
    CpWorkTrial *trial = &run.trial;
    trial->status = tropical_cap_context(cap, tropical_cap_output(f), &ctx);
    trial->stage = "context";
    if (trial->status == MESH_OK) {
        trial->stage = "import";
        const double start = now();
        trial->status = tropical_cap_import(ctx, f, &input);
        run.times[0] = now() - start;
        trial->importing = mesh_context_usage(ctx).charged_work;
        if (trial->status != MESH_OK && input) exit(2);
    }
    if (trial->status == MESH_OK) {
        MeshValueInfo info;
        CHECK(mesh_value_describe(input, &info));
        if (info.domain != MESH_DOMAIN_MINPLUS || info.rank_upper != f->rank) exit(2);
        run.stored = info.stored_bytes;
        run.bits = info.coefficient_bits_upper;
        const MeshValue *operands[] = {input};
        MeshValue *value = input;
        const MeshAccounting before = mesh_context_usage(ctx);
        trial->stage = "extrema";
        const double start = now();
        trial->status = pinned ? mesh_call_specialist(ctx, tropical_cap_pin, &tropical_cap_request, operands, 1, NULL, &value)
                               : mesh_call(ctx, &tropical_cap_request, operands, 1, NULL, &value);
        run.times[1] = now() - start;
        const MeshAccounting after = mesh_context_usage(ctx);
        trial->summing = after.charged_work - before.charged_work;
        if (trial->status == MESH_OK) {
            if (!f->feasible) exit(2);
            witness = value;
        } else if (value != input || after.live_bytes != before.live_bytes || after.emitted_bytes != before.emitted_bytes) {
            exit(2);
        }
        if (!f->feasible && trial->status == MESH_INVALID) trial->stage = "infeasible";
    }
    if (trial->status == MESH_OK) {
        const size_t before = mesh_context_usage(ctx).charged_work;
        trial->stage = "decode";
        const double start = now();
        trial->status = tropical_cap_decode(ctx, f, witness, &run.emitted);
        run.times[2] = now() - start;
        trial->decoding = mesh_context_usage(ctx).charged_work - before;
        if (trial->status == MESH_OK) trial->stage = "complete";
    }
    if (trial->status != MESH_BUDGET) {
        tropical_cap_check(f, trial->status, trial->stage);
        if (!f->feasible && strcmp(trial->stage, "infeasible")) exit(2);
    }
    if (ctx) {
        const MeshAccounting used = mesh_context_usage(ctx);
        trial->work = used.charged_work;
        trial->peak = used.peak_bytes;
        if (strcmp(used.work_model, "mesh.work.v1") || used.charged_work > cap.work || used.peak_bytes > cap.bytes ||
            used.emitted_bytes != run.emitted || (trial->status == MESH_OK && run.emitted != tropical_cap_output(f)) ||
            (!f->feasible && run.emitted != 0)) exit(2);
        mesh_value_release(witness);
        mesh_value_release(input);
        CHECK(mesh_context_destroy(ctx));
    }
    return run;
}

static size_t tropical_cap_minimum(const TropicalCapFixture *f, bool pinned, CpWorkLimit cap, bool bytes)
{
    size_t *limit = bytes ? &cap.bytes : &cap.work, lo = 0, hi = *limit;
    tropical_cap_check(f, tropical_cap_mesh_at_limit(f, pinned, cap).trial.status, "initial cap");
    while (hi - lo > 1) {
        *limit = lo + (hi - lo) / 2;
        if (tropical_cap_completed(f, tropical_cap_mesh_at_limit(f, pinned, cap).trial.status)) hi = *limit;
        else lo = *limit;
    }
    return hi;
}

static void tropical_cap_explain(const TropicalCapFixture *f, CpWorkLimit cap)
{
    MeshContext *ctx = NULL;
    MeshGraph *graph = NULL;
    MeshPlan *plan = NULL;
    MeshValue *input = NULL;
    MeshNodeId slot, output;
    CHECK(tropical_cap_context(cap, mesh_config_default().budget.output_bytes, &ctx));
    CHECK(tropical_cap_import(ctx, f, &input));
    const MeshValue *operands[] = {input};
    CHECK(mesh_graph_create(ctx, &graph));
    CHECK(mesh_graph_input(graph, 0, &slot));
    CHECK(mesh_graph_add(graph, &tropical_cap_request, &slot, 1, &output));
    CHECK(mesh_graph_set_outputs(graph, &output, 1));
    CHECK(mesh_plan_compile(ctx, graph, operands, 1, NULL, &plan));
    MeshBlob explanation = {0};
    CHECK(mesh_plan_explain(ctx, plan, &explanation));
    if (!strstr(explanation.data, "implementation=S34.tropical.extrema.v1")) exit(2);
    printf("route=%s\n", tropical_cap_pin);
    mesh_blob_release(ctx, &explanation);
    mesh_plan_release(plan);
    mesh_graph_release(graph);
    mesh_value_release(input);
    CHECK(mesh_context_destroy(ctx));
}

static const char *tropical_cap_status(MeshApiStatus status)
{
    if (status == MESH_INVALID) return "infeasible";
    return cp_cap_status(status);
}

static void tropical_cap_adjacent(const char *label, const TropicalCapFixture *f, CpWorkLimit cap,
                                   CpWorkLimit factored, CpWorkLimit explicit, bool bytes)
{
    if (bytes) --cap.bytes;
    else --cap.work;
    const bool fixed = !bytes && bench_fixed_limits(&cap.work, &cap.bytes);
    const TropicalCapTrial direct = tropical_cap_mesh_at_limit(f, true, cap), routed = tropical_cap_mesh_at_limit(f, false, cap);
    const MeshApiStatus a = tropical_cap_reference_at_limit(f, false, factored, cap),
                        b = tropical_cap_reference_at_limit(f, true, explicit, cap);
    if (fixed) bench_finish_probe();
    if (!fixed && tropical_cap_completed(f, direct.trial.status) && tropical_cap_completed(f, routed.trial.status) &&
        tropical_cap_completed(f, a) && tropical_cap_completed(f, b)) exit(2);
    printf("work_caps_tropical_witness_adjacent %s limit=%s work_cap=%zu byte_cap=%zu"
           " factored=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s direct_emitted=%zu routed_emitted=%zu\n",
           label, bytes ? "bytes" : "work", cap.work, cap.bytes, tropical_cap_status(a), tropical_cap_status(b),
           tropical_cap_status(direct.trial.status), tropical_cap_status(routed.trial.status), direct.trial.stage,
           routed.trial.stage, direct.emitted, routed.emitted);
}

static void tropical_cap_work_case(size_t axes, size_t rank, unsigned width, uint32_t seed, bool feasible)
{
    const double start = now();
    const TropicalCapFixture f = tropical_cap_fixture(axes, rank, width, seed, feasible);
    const double construction = now() - start;
    const CpWorkLimit factored = tropical_cap_reference_limit(&f, false), explicit = tropical_cap_reference_limit(&f, true);
    const CpWorkLimit search = {UINT32_MAX, TROPICAL_CAP_BYTES};
    const size_t pin_work = tropical_cap_minimum(&f, true, search, false),
                 auto_work = tropical_cap_minimum(&f, false, search, false);
    const size_t work = cp_cap_max(cp_cap_max(pin_work, auto_work), cp_cap_max(factored.work, explicit.work));
    const CpWorkLimit search_bytes = {work, search.bytes};
    const size_t pin_bytes = tropical_cap_minimum(&f, true, search_bytes, true),
                 auto_bytes = tropical_cap_minimum(&f, false, search_bytes, true);
    const CpWorkLimit cap = {work, cp_cap_max(cp_cap_max(pin_bytes, auto_bytes), cp_cap_max(factored.bytes, explicit.bytes))};
    tropical_cap_explain(&f, search);
    TropicalCapTrial paths[2];
    BenchSeries baseline[2] = {0}, times[2][3] = {0};
    MeshApiStatus status[2];
    MEASURE_SET(true,
        MEASURE(baseline[0], status[0], tropical_cap_reference_at_limit(&f, false, factored, cap)),
        MEASURE(baseline[1], status[1], tropical_cap_reference_at_limit(&f, true, explicit, cap)),
        MEASURE_PHASES(NULL, times[0], (feasible ? 3 : 2), paths[0], paths[0].trial.status, tropical_cap_mesh_at_limit(&f, true, cap),
                       paths[0].times[0], paths[0].times[1], paths[0].times[2]),
        MEASURE_PHASES(NULL, times[1], (feasible ? 3 : 2), paths[1], paths[1].trial.status, tropical_cap_mesh_at_limit(&f, false, cap),
                       paths[1].times[0], paths[1].times[1], paths[1].times[2]));
    for (size_t path = 0; path < 2; ++path) {
        tropical_cap_check(&f, status[path], "reference common cap");
        tropical_cap_check(&f, paths[path].trial.status, paths[path].trial.stage);
    }
    char label[160];
    snprintf(label, sizeof label, "axes=%zu rank=%zu bits=%zu seed=%" PRIu32 " logical=%zu infinity=%zu feasible=%s",
             f.axes, f.rank, paths[0].bits, seed, f.assignments, f.infinite, feasible ? "yes" : "no");
    printf("work_caps_tropical_witness %s model=mesh.work.v1 work_cap=%zu byte_cap=%zu output_bytes=%zu",
           label, cap.work, cap.bytes, paths[0].emitted);
    if (feasible) {
        char coordinates[TROPICAL_CAP_AXES + 1] = {0};
        for (size_t i = 0; i < f.axes; ++i) coordinates[i] = (char)('0' + f.expected.coordinates[i]);
        printf(" minimum=%" PRId64 " row=%" PRIu64 " coordinates=%s", f.expected.minimum, f.expected.row, coordinates);
    }
    const char *outcome = feasible ? "ok" : "infeasible";
    printf(" factored=%s explicit=%s direct=%s routed=%s input_bytes=%zu stored_bytes=%zu construction_us=%.3f"
           " factored_upper_work=%zu explicit_upper_work=%zu factored_upper_bytes=%zu explicit_upper_bytes=%zu"
           " direct_min_work=%zu routed_min_work=%zu direct_min_bytes=%zu routed_min_bytes=%zu",
           outcome, outcome, outcome, outcome, tropical_cap_resident(), paths[0].stored, construction * 1e6,
           factored.work, explicit.work, factored.bytes, explicit.bytes, pin_work, auto_work, pin_bytes, auto_bytes);
    report_series("factored", &baseline[0]);
    report_series("explicit", &baseline[1]);
    const char *names[] = {"direct", "routed"}, *stages[] = {"import", "extrema", "decode"};
    for (size_t path = 0; path < 2; ++path) {
        const CpWorkTrial *trial = &paths[path].trial;
        printf(" %s_work=%zu %s_peak_bytes=%zu %s_import_work=%zu %s_extrema_work=%zu %s_decode_work=%zu",
               names[path], trial->work, names[path], trial->peak, names[path], trial->importing,
               names[path], trial->summing, names[path], trial->decoding);
        for (size_t stage = 0; stage < (feasible ? 3u : 2u); ++stage) {
            char metric[32];
            snprintf(metric, sizeof metric, "%s_%s", names[path], stages[stage]);
            report_series(metric, &times[path][stage]);
        }
    }
    putchar('\n');
    bench_timing_next_row();
    tropical_cap_adjacent(label, &f, cap, factored, explicit, false);
    tropical_cap_adjacent(label, &f, cap, factored, explicit, true);
}

static void run_tropical_witness_work_cap_comparisons(void)
{
    const struct { size_t axes, rank; unsigned bits; } profiles[] = {{4, 2, 4}, {8, 3, 7}, {12, 4, 10}};
    for (size_t i = 0; i < sizeof profiles / sizeof *profiles; ++i) {
        for (uint32_t seed = 1; seed <= seed_count; ++seed)
            tropical_cap_work_case(profiles[i].axes, profiles[i].rank, profiles[i].bits, seed, true);
        tropical_cap_work_case(profiles[i].axes, profiles[i].rank, profiles[i].bits, (uint32_t)i + 1, false);
    }
}
