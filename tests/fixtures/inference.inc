/* Three binary variables with overlapping factors. */
static const size_t inference_xy[] = {0, 1}, inference_yz[] = {1, 2};
static const uint32_t inference_numbers[] = {1, 2, 3, 4, 2, 1, 4, 3};

static MeshInferenceInput inference_model(MeshNumberInput *entries, MeshInferenceFactor *factors)
{
    static const size_t arities[] = {2, 2, 2};
    static const uint64_t ids[] = {7, 11, 19};
    static const MeshInferenceBag bags[] = {{0, 2, inference_xy}, {0, 2, inference_yz}};
    static const uint32_t two = 2;
    static const int64_t statistics[] = {0, -1, 1, 0, 0, 1, 0, 1};

    for (size_t i = 0; i < 8; ++i) {
        entries[i] = NUMBER(inference_numbers[i]);
        if (i < 4)
            entries[i].denominator = (MeshIntegerInput){1, 1, &two};
    }
    factors[0] = (MeshInferenceFactor){0, 2, inference_xy, 4, entries, statistics};
    factors[1] = (MeshInferenceFactor){1, 2, inference_yz, 4, entries + 4, statistics + 4};
    return (MeshInferenceInput){MESH_DOMAIN_Q, 3, ids, arities, 2, bags, 2, factors, 0, NULL, 1};
}

/* Enumerate the joint table directly for mass and weighted statistics. */
static int64_t inference_numerator(bool weighted)
{
    int64_t total = 0;
    for (int x = 0; x < 2; ++x)
        for (int y = 0; y < 2; ++y)
            for (int z = 0; z < 2; ++z) {
                const int64_t numerator = inference_numbers[2 * x + y] * inference_numbers[4 + 2 * y + z];
                total += numerator * (weighted ? x - y + z : 1);
            }
    return total;
}

static void check_inference_validate(MeshContext *ctx)
{
    MeshNumberInput entries[8];
    MeshInferenceFactor factors[2];
    const MeshInferenceInput input = inference_model(entries, factors);
    MeshValue *value = NULL;
    assert(example_inference_validate(ctx, &input, NULL, &value) == MESH_OK);
    const MeshAttr bag = {.key = "bag", .kind = MESH_ATTR_U64, .as.u64 = 1};
    MeshValue *summary = run_pinned(ctx, "S51", "inference.bag", value, &bag, 1);
    const uint64_t separator[] = {1, 4, 4, 2, 1, 1};
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, summary, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == sizeof separator && !memcmp(blob.data, separator, sizeof separator));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(summary);
    mesh_value_release(value);
}

static void check_inference_prepare(MeshContext *ctx)
{
    MeshNumberInput entries[8];
    MeshInferenceFactor factors[2];
    const MeshInferenceInput input = inference_model(entries, factors);
    MeshValue *value = NULL;
    assert(example_inference_prepare(ctx, &input, NULL, &value) == MESH_OK);
    MeshValue *total = run_pinned(ctx, "S52", "inference.total", value, NULL, 0);
    expect_fraction(ctx, total, inference_numerator(false), 2);
    mesh_value_release(total);
    mesh_value_release(value);
}

static void check_inference_statistics(MeshContext *ctx)
{
    MeshNumberInput entries[8];
    MeshInferenceFactor factors[2];
    const MeshInferenceInput input = inference_model(entries, factors);
    MeshValue *value = NULL;
    assert(example_inference_statistics(ctx, &input, NULL, &value) == MESH_OK);
    for (size_t i = 0; i < 2; ++i) {
        MeshValue *term = read_vector_entry(ctx, value, i);
        expect_fraction(ctx, term, inference_numerator(i != 0), 2);
        mesh_value_release(term);
    }
    mesh_value_release(value);
}

static void check_inference_condition(MeshContext *ctx)
{
    MeshNumberInput entries[8];
    MeshInferenceFactor factors[2];
    MeshInferenceInput input = inference_model(entries, factors);

    /* Conditioning on y separates the two remaining variables. */
    const MeshInferenceBag residual[] = {{0, 1, inference_xy}, {0, 1, inference_yz + 1}};
    input.bags = residual;
    input.cutset_count = 1;
    input.cutset = inference_xy + 1;
    MeshValue *value = NULL;
    assert(example_inference_condition(ctx, &input, NULL, &value) == MESH_OK);
    expect_fraction(ctx, value, inference_numerator(false), 2);
    mesh_value_release(value);
}

static void check_inference_topk(MeshContext *ctx)
{
    MeshNumberInput entries[8];
    MeshInferenceFactor factors[2];
    MeshInferenceInput input = inference_model(entries, factors);

    /* With the numerators used as additive costs, the eight assignments
     * cost 3, 2, 6, 5, 5, 4, 8, 7 in binary order. The fourth slot breaks
     * the cost-five tie in favor of 011 over 100. */
    for (size_t i = 0; i < 4; ++i)
        entries[i].denominator = (MeshIntegerInput){0};
    input.domain = MESH_DOMAIN_MINPLUS;
    input.statistic_count = 0;
    factors[0].statistics = factors[1].statistics = NULL;
    MeshValue *value = NULL;
    assert(example_inference_topk(ctx, &input, 4, NULL, &value) == MESH_OK);
    const uint64_t expected[] = {4, 2, 0, 0, 1, 3, 0, 0, 0, 4, 1, 0, 1, 5, 0, 1, 1};
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    assert(blob.size == sizeof expected && !memcmp(blob.data, expected, sizeof expected));
    mesh_blob_release(ctx, &blob);
    mesh_value_release(value);
}
