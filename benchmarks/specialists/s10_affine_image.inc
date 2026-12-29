static MeshApiStatus affine_image_reference_at_cap(const MeshAffineGF2Input *input, bool explicit, int64_t expected,
                                                    RecurrenceWorkCap required, RecurrenceWorkCap cap)
{
    if (cap.work < required.work || cap.bytes < required.bytes) return MESH_BUDGET;
    const BinarySystemFixture fixture = {input, false};
    const int64_t value = explicit ? gf2_enumerate(&fixture, input->cols, 1)
                                   : gf2_eliminate_packed(&fixture, input->cols, 1);
    if (value != expected) exit(2);
    return MESH_OK;
}

static void affine_image_work_cap_case(size_t rows, size_t cols, size_t rank, uint32_t seed)
{
    enum { MAX_AXES = 16 };
    if (!rank || rank > rows || rank > cols || rows > MAX_AXES || cols > MAX_AXES) exit(2);
    uint64_t input_ids[MAX_AXES], output_ids[MAX_AXES], matrix[MAX_AXES] = {0};
    uint32_t state = seed;
    const size_t rotation = (matrix_word(&state) >> 4) % cols;
    const uint64_t pivot_free_mask = ((UINT64_C(1) << cols) - 1) ^ ((UINT64_C(1) << rank) - 1);
    const uint64_t bias = matrix_word(&state) & ((UINT64_C(1) << rows) - 1);
    for (size_t i = 0; i < cols; ++i) input_ids[i] = 147 + 7 * i;
    for (size_t i = 0; i < rows; ++i) {
        output_ids[i] = 573 - 3 * i;
        if (i < rank) {
            const uint64_t local = (UINT64_C(1) << i) | (matrix_word(&state) & pivot_free_mask);
            matrix[i] = ((local << rotation) | (local >> (cols - rotation))) & ((UINT64_C(1) << cols) - 1);
        } else {
            for (size_t j = 0; j < rank; ++j)
                if ((matrix_word(&state) >> 13) & 1u) matrix[i] ^= matrix[j];
        }
    }
    /* The independent row pivots fix the image cardinality. Bias shifts
     * the image by a fixed vector and preserves its cardinality. */
    const int64_t expected = INT64_C(1) << rank;
    const MeshAffineGF2Input input = {rows, cols, input_ids, output_ids, matrix, &bias};
    const size_t resident = sizeof input + sizeof input_ids + sizeof output_ids + sizeof matrix + sizeof bias;
    const CountWorkCase test = {"bool.affine@1", "S10.affine.image_count.v1", "map.image_count",
                                &input, sizeof input, resident, expected};
    const size_t scratch = 2 * rows * sizeof(uint64_t);
    const size_t seen = ((size_t)1 << rows) * sizeof(uint8_t);
    const size_t points = (size_t)1 << cols;
    /* Include augmented rows for elimination and the initialized tally of
     * distinct outputs for enumeration. The parity bound covers every bit
     * of a packed row, including indices, branches and counter updates. */
    const RecurrenceWorkCap elimination = {256 + scratch + 128 * rows * cols + 32 * rows,
                                            resident + scratch + sizeof(int64_t)};
    const RecurrenceWorkCap assignments = {256 + seen + points * (32 + 256 * rows),
                                           resident + seen + sizeof(int64_t)};
    const RecurrenceWorkCap common = count_common_cap(&test, elimination, assignments);
    for (size_t edge = 0; edge < 3; ++edge) {
        RecurrenceWorkCap cap = {common.work - (edge == 1), common.bytes - (edge == 2)};
        const bool fixed = edge == 1 && bench_fixed_limits(&cap.work, &cap.bytes);
        BenchTimes samples = {0};
        CountWorkTrial direct = {.status = MESH_INTERNAL};
        CountWorkTrial routed = {.status = MESH_INTERNAL};
        MeshApiStatus packed = MESH_INTERNAL;
        MeshApiStatus explicit = MESH_INTERNAL;
        MEASURE_SET(edge == 0,
            MEASURE_TRIAL(samples.direct, direct, count_mesh_at_cap(&test, true, cap)),
            MEASURE_TRIAL(samples.routed, routed, count_mesh_at_cap(&test, false, cap)),
            MEASURE(samples.structured, packed, affine_image_reference_at_cap(&input, false, expected, elimination, cap)),
            MEASURE(samples.explicit_job, explicit, affine_image_reference_at_cap(&input, true, expected, assignments, cap)));
        const bool all = direct.status == MESH_OK && routed.status == MESH_OK && packed == MESH_OK && explicit == MESH_OK;
        if (fixed) bench_finish_probe();
        if (!fixed && all != (edge == 0)) exit(2);
        print_times(&samples, edge == 0);
        printf("work_caps_affine_image%s cols=%zu rows=%zu rank=%zu seed=%u width=1"
               " model=mesh.work.v1 limit=%s work_cap=%zu byte_cap=%zu output=i64:8 result=%" PRId64
               " packed=%s explicit=%s direct=%s routed=%s direct_stage=%s routed_stage=%s"
               " packed_upper_work=%zu explicit_upper_work=%zu packed_upper_bytes=%zu explicit_upper_bytes=%zu"
               " direct_work=%zu routed_work=%zu direct_peak=%zu routed_peak=%zu"
               " direct_import_work=%zu direct_count_work=%zu direct_decode_work=%zu"
               " routed_import_work=%zu routed_count_work=%zu routed_decode_work=%zu\n",
               edge ? "_adjacent" : "", cols, rows, rank, (unsigned)seed,
               edge == 1 ? "work" : edge == 2 ? "bytes" : "common", cap.work, cap.bytes, expected,
               recurrence_cap_status(packed), recurrence_cap_status(explicit), recurrence_cap_status(direct.status),
               recurrence_cap_status(routed.status), direct.stage, routed.stage, elimination.work, assignments.work,
               elimination.bytes, assignments.bytes, direct.work, routed.work, direct.peak, routed.peak,
               direct.import_work, direct.count_work, direct.decode_work, routed.import_work, routed.count_work, routed.decode_work);
        if (!edge) bench_timing_next_row();
    }
}

static void run_affine_image_work_cap_comparisons(void)
{
    for (uint32_t seed = 1; seed <= seed_count; ++seed) {
        affine_image_work_cap_case(6, 8, 3 + (seed == 3), seed);
        affine_image_work_cap_case(10, 12, 7 + (seed == 3), seed);
        affine_image_work_cap_case(16, 16, 11 + (seed == 3), seed);
    }
}
