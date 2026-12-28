static size_t check_discrete_bridge_allocations(void)
{
    const MeshIntegerAffine stages[] = {{-2, 3}, {3, 1}, {-1, 0}};
    const MeshModularAffineInput pipeline = {65, stages, 3};
    const MeshNonlinearMap legacy = {{5, 1, 7, 10, 3, 0, 2, 4, 8, 6, 15, 11, 12, 13, 9, 14}};
    const MeshAttr width = {"bits", MESH_ATTR_U64, {.u64 = 65}};
    const MeshAttr packed_control = {"bits", MESH_ATTR_U64, {.u64 = 129}};
    uint64_t labels[129];
    uint8_t tables[129];
    for (size_t i = 0; i < 129; ++i) {
        labels[i] = 1009 - 3 * i;
        tables[i] = (uint8_t)(i % 4);
    }
    const MeshUnaryInput unary = {129, labels, tables}, empty_unary = {0, NULL, NULL};
    const uint64_t arities[] = {3, 4, 2, 1, 5};
    const size_t offsets[] = {0, 2, 6, 7, 8, 10}, empty_offsets[] = {0, 2, 2, 2, 2, 2};
    const uint64_t members[] = {0, 2, 0, 1, 2, 3, 1, 0, 1, 4};
    const MeshProductSetInput product = {5, labels, arities, offsets, members};
    const MeshProductSetInput empty_factor = {5, labels, arities, empty_offsets, members};
    const MeshProductSetInput unit_product = {0, NULL, NULL, offsets, NULL};
    const FaultOperation ops[] = {
        {"B01.affine.modular.v1", "convert.modular_affine", "map.modular_affine@1", NO_SECOND_OPERAND, MESH_DOMAIN_MODULAR},
        {"B02.legacy.control.v1", "convert.control_xor", "bool.control_xor@1", NO_SECOND_OPERAND, MESH_DOMAIN_GF2},
        {"B03.unary.affine.v1", "convert.affine", "bool.affine@1", NO_SECOND_OPERAND, MESH_DOMAIN_GF2},
        {"B04.product.indicator.v1", "convert.indicator", "function.cp@1", NO_SECOND_OPERAND, MESH_DOMAIN_BOOL},
    };
    const struct {
        FaultInput source;
        const FaultOperation *operation;
        const MeshAttr *attr;
    } cases[] = {
        {{"legacy.integer_affine@1", &stages[0], sizeof stages[0]}, &ops[0], &width},
        {{"legacy.nonlinear_map@1", &legacy, sizeof legacy}, &ops[1], &packed_control},
        {{"bool.unary_product@1", &unary, sizeof unary}, &ops[2], NULL},
        {{"bool.unary_product@1", &empty_unary, sizeof empty_unary}, &ops[2], NULL},
        {{"set.product@1", &product, sizeof product}, &ops[3], NULL},
        {{"set.product@1", &empty_factor, sizeof empty_factor}, &ops[3], NULL},
        {{"set.product@1", &unit_product, sizeof unit_product}, &ops[3], NULL},
    };
    const FaultInput direct = {"map.modular_affine@1", &pipeline, sizeof pipeline};
    size_t checked = sweep_import(&direct);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        checked += sweep_import(&cases[i].source);
        checked += sweep_pinned_operations(&cases[i].source, NULL, cases[i].operation, 1, cases[i].attr, true);
    }
    return checked;
}

static size_t check_control_allocations(void)
{
    const uint64_t axes[] = {3, 8, 17, 21, 35}, ids[] = {55};
    const uint64_t control[] = {17, 18}, masks_a[] = {2, 5, 0, 8}, masks_b[] = {0, 16, 4, 1};
    const uint64_t row_a[] = {4}, row_b[] = {20}, rhs_a[] = {1}, rhs_b[] = {0};
    const MeshControlXorInput a = {5, 2, axes, control, masks_a}, b = {5, 2, axes, control, masks_b};
    const MeshConstraintsInput x = {1, 5, axes, ids, row_a, rhs_a}, y = {1, 5, axes, ids, row_b, rhs_b};
    const FaultInput input[] = {{"bool.control_xor@1", &a, sizeof a}, {"bool.control_xor@1", &b, sizeof b},
                                {"bool.constraints@1", &x, sizeof x}, {"bool.constraints@1", &y, sizeof y}};
    const uint64_t point[] = {1, 0, 1, 1, 0};
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 5}};
    const PublicFaultCase cases[] = {
        {"S12.control.evaluate.v1", "vector.u64@1", {&input[0]},
         {"map.evaluate", &query, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S12.control.compose.v1", "bool.control_xor@1", {&input[0], &input[1]},
         {.operation_id = "map.compose"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S12.control.compare.v1", "tuple@1", {&input[0], &input[1]},
         {.operation_id = "map.compare"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"F04.control.compare_composed.v1", "tuple@1", {&input[0], &input[1], &input[0]},
         {.operation_id = "map.compare_composed"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S12.control.count_constraints.v1", "scalar.natural@1", {&input[0], &input[2], &input[3]},
         {.operation_id = "map.count_constraints"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_product_allocations(void)
{
    const uint64_t axes[] = {3, 8, 17}, arities[] = {UINT64_MAX, 6, UINT64_MAX};
    const uint64_t values_a[] = {2, UINT64_MAX - 1, 1, 5, 0, UINT64_MAX - 3};
    const uint64_t values_b[] = {UINT64_MAX - 1, 0, 1, UINT64_MAX - 3};
    const size_t offsets_a[] = {0, 2, 4, 6}, offsets_b[] = {0, 1, 3, 4};
    const MeshProductSetInput a = {3, axes, arities, offsets_a, values_a}, b = {3, axes, arities, offsets_b, values_b};
    const FaultInput input[] = {{"set.product@1", &a, sizeof a}, {"set.product@1", &b, sizeof b}};
    const uint64_t point[] = {UINT64_MAX - 1, 1, UINT64_MAX - 3};
    const uint64_t images[] = {UINT64_MAX - 2, UINT64_MAX - 2, 3, 3, 1, UINT64_MAX - 1};
    const MeshAttr query = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
    const MeshAttr replacements = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, 6}};
    const PublicFaultCase cases[] = {
        {"S13.product.contains.v1", "scalar.bool@1", {&input[0]},
         {"set.contains", &query, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S13.product.count.v1", "scalar.natural@1", {&input[0]},
         {.operation_id = "set.count"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S13.product.intersect.v1", "set.product@1", {&input[0], &input[1]},
         {.operation_id = "set.intersect"}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
        {"S13.product.map.v1", "set.product@1", {&input[0]},
         {"set.map_coordinatewise", &replacements, 1}, MESH_PRECISION_EXACT, PUBLIC_DIRECT},
    };
    return sweep_public_faults(input, sizeof input / sizeof *input, cases, sizeof cases / sizeof *cases);
}

static size_t check_pgf_allocations(void)
{
    const MeshBernoulliGroup mixed[] = {{2, 1, 3}, {2, 1, 1}, {7, 0, 1}};
    const MeshBernoulliGroup certain = {UINT64_MAX, 1, 1};
    const MeshBernoulliPgfInput pgf[] = {{3, mixed}, {1, &certain}};
    const MeshAttr cutoff = {"k", MESH_ATTR_U64, {.u64 = 3}};
    const FaultOperation ops[] = {
        {"S38.pgf.cdf_prefix.v1", "distribution.cdf_prefix", "scalar.rational@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
        {"S38.pgf.prefix_pmf.v1", "distribution.prefix_pmf", "vector.number@1", NO_SECOND_OPERAND, MESH_DOMAIN_Q},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof pgf / sizeof *pgf; ++i) {
        const FaultInput input = {"distribution.bernoulli_pgf@1", &pgf[i], sizeof pgf[i]};
        checked += sweep_import(&input);
        checked += sweep_pinned_operations(&input, NULL, ops, sizeof ops / sizeof *ops, &cutoff, true);
    }
    return checked;
}

static size_t check_markov_allocations(void)
{
    const uint64_t initial[] = {3, 4, 0}, iden[] = {7, 7, 1};
    const uint64_t transition[] = {1, 2, 0, 1, 3, 1, 0, 0, 1}, tden[] = {3, 3, 1, 5, 5, 5, 1, 1, 1};
    const MeshMarkovRationalInput process = {3, initial, iden, transition, tden};
    const FaultInput input[] = {{"distribution.markov@1", &process, sizeof process},
                                 {"distribution.markov@1/enclosed-input", &process, sizeof process}};
    const uint64_t select[] = {2, 0}, reward[] = {UINT64_MAX, 4, 3}, denominators[] = {3, 5, 2}, negative[] = {1, 0, 0};
    const MeshAttr steps = {"steps", MESH_ATTR_U64, {.u64 = 3}};
    const MeshAttr condition[] = {steps, {"indices", MESH_ATTR_U64_LIST, {.u64_list = {select, 2}}}};
    const MeshAttr expectation[] = {steps, {"numerators", MESH_ATTR_U64_LIST, {.u64_list = {reward, 3}}},
                                      {"denominators", MESH_ATTR_U64_LIST, {.u64_list = {denominators, 3}}},
                                      {"negative", MESH_ATTR_U64_LIST, {.u64_list = {negative, 3}}}};
    size_t checked = 0;
    for (size_t i = 0; i < sizeof input / sizeof *input; ++i) {
        const MeshPrecision precision = i ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        const PublicFaultCase cases[] = {
            {"S37.markov.evolve.v1", "vector.number@1", {&input[i], NULL, NULL},
             {"distribution.evolve", &steps, 1}, precision, PUBLIC_DIRECT},
            {"S37.markov.expectation.v1", i ? "scalar.interval@1" : "scalar.rational@1", {&input[i], NULL, NULL},
             {"distribution.expectation", expectation, 4}, precision, PUBLIC_DIRECT},
            {"S37.markov.condition.v1", "vector.number@1", {&input[i], NULL, NULL},
             {"distribution.condition", condition, 2}, precision, PUBLIC_DIRECT},
        };
        checked += sweep_public_faults(&input[i], 1, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t check_pgf_interval_and_moments_allocations(void)
{
    const MeshBernoulliGroup huge[] = {{UINT64_MAX, 2, 3}, {UINT64_MAX, 1, 1}, {5, 0, 1}};
    const MeshBernoulliPgfInput q = {3, huge};
    const MeshBernoulliIntervalGroup mixture[] = {{2, {0.25, 0.5}}, {1, {0.5, 0.75}}, {1, {1, 1}}};
    const MeshBernoulliIntervalGroup certain = {UINT64_MAX, {1, 1}};
    const MeshBernoulliIntervalPgfInput enclosed[] = {{3, mixture}, {1, &certain}};
    const FaultInput input[] = {{"distribution.bernoulli_pgf@1", &q, sizeof q},
                                 {"distribution.bernoulli_pgf@1/interval-input", &enclosed[0], sizeof enclosed[0]},
                                 {"distribution.bernoulli_pgf@1/interval-input", &enclosed[1], sizeof enclosed[1]}};
    const PublicFaultCase exact = {"S38.pgf.moments12.v1", "tuple@1", {&input[0], NULL, NULL},
                                   {"distribution.moments12", NULL, 0}, MESH_PRECISION_EXACT, PUBLIC_DIRECT};
    const MeshAttr cutoff = {"k", MESH_ATTR_U64, {.u64 = 3}};
    size_t checked = sweep_public_faults(&input[0], 1, &exact, 1);
    for (size_t i = 1; i < sizeof input / sizeof *input; ++i) {
        const PublicFaultCase cases[] = {
            {"S38.pgf.prefix_pmf.v1", "vector.number@1", {&input[i], NULL, NULL}, {"distribution.prefix_pmf", &cutoff, 1},
             MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
            {"S38.pgf.cdf_prefix.v1", "scalar.interval@1", {&input[i], NULL, NULL}, {"distribution.cdf_prefix", &cutoff, 1},
             MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
            {"S38.pgf.moments12.v1", "tuple@1", {&input[i], NULL, NULL}, {"distribution.moments12", NULL, 0},
             MESH_PRECISION_ENCLOSED, PUBLIC_DIRECT},
        };
        checked += sweep_public_faults(&input[i], 1, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}

static size_t check_stats_allocations(void)
{
    const int64_t rows[] = {3, -2, 1, 4, -5, 1, 0, -3};
    const uint64_t weights[] = {1, 3, 2, 1}, repeats[] = {2, 1, 3, 2}, large_repeats = UINT64_MAX;
    const MeshStatsInput z_a = {2, 2, rows, weights, repeats}, z_b = {2, 2, rows + 4, weights + 2, repeats + 2};
    const uint32_t one = 1, three = 3, wide[] = {1, 0, 1};
    const MeshNumberInput positive = {.numerator = {1, 3, wide}}, negative = {.numerator = {-1, 3, wide}};
    const MeshNumberInput third = {.numerator = {1, 1, &one}, .denominator = {1, 1, &three}};
    const MeshNumericStatsInput q_a = {MESH_DOMAIN_Q, 1, 1, &positive, &third, &large_repeats};
    const MeshNumericStatsInput q_b = {MESH_DOMAIN_Q, 1, 1, &negative, &third, &large_repeats};
    const MeshNumberInput ir[] = {{.interval = {-1.5, -1}}, {.interval = {2, 2.25}}, {.interval = {3, 3.5}},
                                  {.interval = {-3, -2.5}}, {.interval = {0.5, 0.75}}, {.interval = {1, 1.25}},
                                  {.interval = {-1, -0.75}}, {.interval = {3, 3}}};
    const MeshNumberInput iw[] = {{.interval = {1, 1.125}}, {.interval = {3, 3.25}}, {.interval = {2, 2.125}},
                                  {.interval = {1, 1}}};
    const MeshNumericStatsInput i_a = {MESH_DOMAIN_INTERVAL, 2, 2, ir, iw, repeats};
    const MeshNumericStatsInput i_b = {MESH_DOMAIN_INTERVAL, 2, 2, ir + 4, iw + 2, repeats + 2};
    const char *plain = "stats.weighted_summary@1", *numeric = "stats.weighted_summary@1/numeric-input";
    const FaultInput input[][2] = {
        {{plain, &z_a, sizeof z_a}, {plain, &z_b, sizeof z_b}},
        {{numeric, &q_a, sizeof q_a}, {numeric, &q_b, sizeof q_b}},
        {{numeric, &i_a, sizeof i_a}, {numeric, &i_b, sizeof i_b}},
    };
    size_t checked = 0;
    for (size_t i = 0; i < sizeof input / sizeof *input; ++i) {
        const MeshPrecision precision = i == 2 ? MESH_PRECISION_ENCLOSED : MESH_PRECISION_EXACT;
        const PublicFaultCase cases[] = {
            {"S39.stats.summarize.v1", plain, {&input[i][0], NULL, NULL},
             {"stats.summarize", NULL, 0}, precision, PUBLIC_ALIAS},
            {"S39.stats.merge.v1", plain, {&input[i][0], &input[i][1], NULL},
             {"stats.merge", NULL, 0}, precision, PUBLIC_DIRECT},
            {"S39.stats.moments12.v1", "tuple@1", {&input[i][0], NULL, NULL},
             {"distribution.moments12", NULL, 0}, precision, PUBLIC_DIRECT},
        };
        checked += sweep_public_faults(input[i], 2, cases, sizeof cases / sizeof *cases);
    }
    return checked;
}
