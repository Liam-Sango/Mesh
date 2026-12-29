static MeshApiStatus product_count_reference_at_cap(const CountWorkCase *test, size_t axes, unsigned width,
                                                     bool explicit, RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const int64_t result = explicit ? product_enumerate(test->input, axes, width)
                                    : product_cardinality(test->input, axes, 0);
    if (result != test->expected) exit(2);
    return MESH_OK;
}

static void product_count_work_cap_case(size_t axes, size_t active, size_t support, unsigned width, uint32_t seed)
{
    enum { AXES = 8, CAPACITY = AXES * 4 };
    if (!axes || axes > AXES || active > axes || !width || width > 3 ||
        !support || support > 4 || support > ((size_t)1 << width) || axes * width > 16) exit(2);
    uint64_t ids[AXES], arities[AXES], values[CAPACITY];
    size_t offsets[AXES + 1], used = 0;
    uint32_t state = seed;
    const uint64_t arity = UINT64_C(1) << width;
    const size_t points = (size_t)1 << (axes * width);
    const bool empty = seed == 2;
    int64_t expected = 1;
    for (size_t i = 0; i < active; ++i) expected *= (int64_t)support;
    if (empty) expected = 0;
    for (size_t i = 0; i < axes; ++i) {
        ids[i] = 41 + 7 * i;
        arities[i] = arity;
        offsets[i] = used;
        if (empty && i == axes - 1) continue;
        const size_t count = i < active ? support : 1;
        /* Disjoint sorted coordinate segments preserve the prescribed
         * local cardinality as their positions change with the seed. */
        const uint64_t segment = arity / count;
        for (size_t j = 0; j < count; ++j)
            values[used++] = j * segment + (matrix_word(&state) >> 10) % segment;
    }
    offsets[axes] = used;
    const MeshProductSetInput input = {axes, ids, arities, offsets, values};
    const size_t resident = sizeof input + sizeof ids + sizeof arities + sizeof offsets + sizeof values;
    const CountWorkCase test = {"set.product@1", "S13.product.count.v1", "set.count",
                                &input, sizeof input, resident, expected};
    /* Counting uses two offset reads and a checked-width product per axis.
     * The explicit bound charges digit extraction and all member tests at
     * every axis for each assignment, including condition and loop work. */
    const size_t output_bytes = resident + sizeof(int64_t);
    const RecurrenceWorkCap factored = {128 + 24 * axes, output_bytes};
    const RecurrenceWorkCap assignments = {128 + points * (24 + axes * (24 + 24 * support)), output_bytes};
    const RecurrenceWorkCap common = count_common_cap(&test, factored, assignments);
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 1), common.bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        CountWorkTrial direct = {.status = MESH_INTERNAL};
        CountWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus a = MESH_INTERNAL;
        MeshApiStatus b = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, count_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, count_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, a, product_count_reference_at_cap(&test, axes, width, false, factored, cap)),
            MEASURE(samples.explicit_job, b, product_count_reference_at_cap(&test, axes, width, true, assignments, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && a == MESH_OK && b == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_product_count%s axes=%zu active=%zu support=%zu width=%u seed=%u"
               " arity=%" PRIu64 " assignments=%zu model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu"
               " output=i64:8 result=%" PRId64 " factored=%s explicit=%s direct=%s routed=%s"
               " direct_stage=%s routed_stage=%s factored_upper_work=%zu explicit_upper_work=%zu"
               " reference_upper_bytes=%zu direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_count_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_count_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", axes, active, support, width, (unsigned)seed, arity, points,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, expected,
               recurrence_cap_status(a), recurrence_cap_status(b), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, factored.work, assignments.work,
               output_bytes, direct.work, routed.work, direct.peak, routed.peak, direct.import_work,
               direct.count_work, direct.decode_work, routed.import_work, routed.count_work, routed.decode_work);
        if (!edge) bench_timing_next_row();
    }
}

static void run_product_count_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        product_count_work_cap_case(8, 3, 2, 1, seed);
        product_count_work_cap_case(6, 4, 3, 2, seed);
        product_count_work_cap_case(5, 5, 4, 3, seed);
    }
}
