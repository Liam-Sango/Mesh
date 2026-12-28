static void check_relation_power(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, four = 4;
    const uint64_t states[] = {10, 20};
    const MeshNumberInput entries[] = {NUMBER(one), NUMBER(two), NUMBER(three), NUMBER(four)};
    const MeshRelationInput relation = {MESH_DOMAIN_NAT, 2, 2, states, states, entries};
    const int matrix[][2] = {{1, 2}, {3, 4}};
    MeshValue *result = NULL;
    for (unsigned power = 0; power <= 3; power++) {
        assert(example_relation_power(ctx, &relation, power, NULL, &result) == MESH_OK);
        int buffer[2][2] = {{1, 0}, {0, 1}};
        for (unsigned t = 0; t < power; t++) {
            int next[2][2] = {{0}};
            for (unsigned i = 0; i < 2; i++)
                for (unsigned j = 0; j < 2; j++)
                    for (unsigned k = 0; k < 2; k++)
                        next[i][j] += buffer[i][k] * matrix[k][j];
            memcpy(buffer, next, sizeof buffer);
        }
        for (unsigned i = 0; i < 2; i++) {
            for (unsigned j = 0; j < 2; j++) {
                const MeshAttr attrs[] = {
                    {.key = "row", .kind = MESH_ATTR_U64, .as.u64 = i},
                    {.key = "col", .kind = MESH_ATTR_U64, .as.u64 = j}
                };
                MeshValue *scalar = run_pinned(ctx, "S14", "relation.endpoint", result, attrs, 2);
                expect_integer(ctx, scalar, buffer[i][j]);
                mesh_value_release(scalar);
            }
        }
        mesh_value_release(result);
    }
}

static void check_univariate_integral(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0};
    const MeshPolynomialTermInput uni_terms[] = {{0, NUMBER(one)}, {1, NUMBER(two)}, {2, NUMBER(one)}};
    const MeshUnivariateInput univariate = {MESH_DOMAIN_Z, 3, uni_terms};
    const MeshNumberInput unit_end = NUMBER(one);
    MeshValue *result = NULL;
    assert(example_univariate_integral(ctx, &univariate, &zero, &unit_end, NULL, &result) == MESH_OK);
    expect_fraction(ctx, result, 3 + 3 + 1, 3);
    mesh_value_release(result);
}

static void check_continuous_box_integral(MeshContext *ctx)
{
    const uint32_t one = 1;
    const MeshNumberInput zero = {0};
    const uint64_t states[] = {10, 20};
    const MeshPolynomialTermInput x_terms[] = {{0, NUMBER(one)}, {1, NUMBER(one)}};
    const MeshPolynomialTermInput y_terms[] = {{0, NUMBER(one)}, {2, NUMBER(one)}};
    const MeshUnivariateInput factors[] = {{MESH_DOMAIN_Q, 2, x_terms}, {MESH_DOMAIN_Q, 2, y_terms}};
    const MeshNumberInput lower[] = {zero, zero}, upper[] = {NUMBER(one), NUMBER(one)};
    const MeshContinuousCpInput cp = {MESH_DOMAIN_Q, 2, 1, states, factors, 2, lower, upper};
    const MeshNumericVectorInput from = {MESH_DOMAIN_Z, 2, states, lower};
    const MeshNumericVectorInput to = {MESH_DOMAIN_NAT, 2, states, upper};
    MeshValue *result = NULL;
    assert(example_continuous_box_integral(ctx, &cp, &from, &to, NULL, &result) == MESH_OK);
    expect_fraction(ctx, result, (2 + 1) * (3 + 1), 2 * 3);
    mesh_value_release(result);
}

static void check_rank_one_response(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumberInput negative_one = {.numerator = {-1, 1, &one}};
    const MeshNumberInput base[] = {NUMBER(three), NUMBER(one), NUMBER(two)};
    const MeshNumberInput direction[] = {NUMBER(one), negative_one}, forcing[] = {NUMBER(one), NUMBER(two)};
    const MeshNumberInput weights[] = {NUMBER(one), NUMBER(one)};
    const MeshRankOneFamilyInput family = {MESH_DOMAIN_Q, 2, 2, base, direction, forcing, weights, NUMBER(two)};
    MeshValue *result = NULL;
    assert(example_rank_one_response(ctx, &family, NULL, &result) == MESH_OK);
    for (uint64_t bits = 0; bits < 4; bits++) {
        const uint64_t config_bits[] = {bits & 1, (bits >> 1) & 1};
        const MeshAttr query = {.key = "configuration", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {config_bits, 2}};
        MeshValue *vector = run_pinned(ctx, "S27", "function.evaluate", result, &query, 1);
        const int64_t t = 2 * (config_bits[0] + config_bits[1]);
        const int64_t a = 3 + t, b = 1 - t, d = 2 + t;
        const int64_t det = a * d - b * b;
        MeshValue *number = read_vector_entry(ctx, vector, 0);
        expect_fraction(ctx, number, d - 2 * b, det);
        mesh_value_release(number);
        number = read_vector_entry(ctx, vector, 1);
        expect_fraction(ctx, number, 2 * a - b, det);
        mesh_value_release(number);
        mesh_value_release(vector);
    }
    mesh_value_release(result);
}

static void check_layered_response(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2;
    const MeshNumberInput zero = {0};
    const uint64_t layers[] = {0, 1, 2};
    const MeshNumberInput demand[] = {zero, zero, NUMBER(one)};
    const MeshNilpotentEdgeInput interactions[] = {
        {0, 1, 0, NUMBER(two)}, {0, 2, 2, NUMBER(one)}, {1, 2, 1, NUMBER(one)}
    };
    const MeshNilpotentFamilyInput layered = {MESH_DOMAIN_Z, 3, 3, 2, layers, demand, interactions, 3};
    MeshValue *result = NULL;
    assert(example_layered_response(ctx, &layered, NULL, &result) == MESH_OK);
    int64_t sum[3] = {0};
    for (uint64_t bits = 0; bits < 8; bits++) {
        const uint64_t point[] = {bits & 1, (bits >> 1) & 1, (bits >> 2) & 1};
        const MeshAttr query = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, 3}};
        MeshValue *vector = run_pinned(ctx, "S29", "function.evaluate", result, &query, 1);
        const int64_t expected[] = {2 * point[0] * point[1] + point[2], point[1], 1};
        for (size_t i = 0; i < 3; i++) {
            MeshValue *number = read_vector_entry(ctx, vector, i);
            expect_integer(ctx, number, expected[i]);
            mesh_value_release(number);
            sum[i] += expected[i];
        }
        mesh_value_release(vector);
    }
    const uint64_t pn[] = {1, 1, 1}, pd[] = {2, 2, 2};
    const MeshAttr probs[] = {
        {.key = "numerators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pn, 3}},
        {.key = "denominators", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pd, 3}}
    };
    MeshValue *expected_vector = run_pinned(ctx, "S29", "distribution.expectation", result, probs, 2);
    for (size_t i = 0; i < 3; i++) {
        MeshValue *number = read_vector_entry(ctx, expected_vector, i);
        expect_fraction(ctx, number, sum[i], 8);
        mesh_value_release(number);
    }
    mesh_value_release(expected_vector);
    mesh_value_release(result);
}

static void check_tropical_minimum(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3, five = 5;
    const MeshNumberInput zero = {0};
    const uint64_t states[] = {10, 20};
    const uint64_t arities[] = {2, 2};
    const MeshNumberInput inf = {.positive_infinity = true};
    const MeshNumberInput costs[] = {NUMBER(three), NUMBER(one), zero, NUMBER(two),
                                     zero, NUMBER(five), NUMBER(three), inf};
    const int dense_costs[][2][2] = {{{3, 1}, {0, 2}}, {{0, 5}, {3, 1000}}};
    const MeshCpInput tropical = {MESH_DOMAIN_MINPLUS, states, arities, 2, 2, costs, 8};
    int best = 1000;
    uint64_t best_term = 10, best_x = 10, best_y = 10;
    for (uint64_t term = 0; term < 2; term++) {
        for (uint64_t x = 0; x < 2; x++) {
            for (uint64_t y = 0; y < 2; y++) {
                int v = dense_costs[term][0][x] + dense_costs[term][1][y];
                if (v < best) {
                    best = v;
                    best_term = term;
                    best_x = x;
                    best_y = y;
                }
            }
        }
    }
    MeshValue *result = NULL;
    assert(example_tropical_minimum(ctx, &tropical, NULL, &result) == MESH_OK);
    MeshValue *child = NULL;
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    expect_integer(ctx, child, best);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    expect_integer(ctx, child, (int64_t)best_term);
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 2, &child) == MESH_OK);
    MeshBlob blob = {0};
    assert(mesh_value_export(ctx, child, "array/row-major-u64", NULL, 0, &blob) == MESH_OK);
    const uint64_t *coordinate = blob.data;
    assert(blob.size == 2 * sizeof *coordinate && coordinate[0] == best_x && coordinate[1] == best_y);
    mesh_blob_release(ctx, &blob);
    mesh_value_release(child);
    mesh_value_release(result);
}

static void check_dag_path_total(MeshContext *ctx)
{
    const uint32_t one = 1, two = 2, three = 3;
    const MeshNumericDagEdge edges[] = {{0, 1, NUMBER(one)}, {0, 1, NUMBER(two)}, {0, 2, NUMBER(one)},
                                         {1, 3, NUMBER(three)}, {2, 3, NUMBER(two)}};
    const size_t sources[] = {0, 2}, sinks[] = {0, 3};
    const MeshNumericDagInput graph = {MESH_DOMAIN_NAT, 4, 5, 2, 2, edges, sources, sinks};
    const bool is_sink[] = {true, false, false, true};
    const unsigned adjacency[4][4] = {{0, 3, 1, 0}, {0, 0, 0, 3}, {0, 0, 0, 2}, {0, 0, 0, 0}};
    MeshValue *result = NULL;
    assert(example_dag_path_total(ctx, &graph, NULL, &result) == MESH_OK);
    expect_integer(ctx, result, enumerate_dag(adjacency, is_sink, 0) + enumerate_dag(adjacency, is_sink, 2));
    mesh_value_release(result);
}

static void check_markov_evolve(MeshContext *ctx)
{
    const uint64_t pi_n[] = {1, 0}, pi_d[] = {1, 1}, tr_n[] = {2, 2, 1, 3}, tr_d[] = {4, 4, 4, 4};
    const MeshMarkovRationalInput markov = {2, pi_n, pi_d, tr_n, tr_d};
    int64_t probs_unscaled[] = {1, 0}, scale = 1;
    MeshValue *result = NULL;
    for (uint64_t step = 0; step < 5; step++) {
        assert(example_markov_evolve(ctx, &markov, step, NULL, &result) == MESH_OK);
        for (size_t i = 0; i < 2; i++) {
            MeshValue *number = read_vector_entry(ctx, result, i);
            expect_fraction(ctx, number, probs_unscaled[i], scale);
            mesh_value_release(number);
        }
        mesh_value_release(result);
        const int64_t p0 = 2 * probs_unscaled[0] + probs_unscaled[1];
        probs_unscaled[1] = 2 * probs_unscaled[0] + 3 * probs_unscaled[1];
        probs_unscaled[0] = p0;
        scale *= 4;
    }
}

static void check_bernoulli_cdf(MeshContext *ctx)
{
    const MeshBernoulliGroup groups[] = {{3, 1, 2}, {2, 1, 4}};
    const MeshBernoulliPgfInput distribution = {2, groups};
    int64_t cdf_numerator = 0;
    for (unsigned bits = 0; bits < 32; bits++) {
        unsigned successes = 0;
        int64_t probability_numerator = 1;
        for (unsigned i = 0; i < 5; i++) {
            const unsigned success = (bits >> i) & 1;
            successes += success;
            if (i >= 3 && !success)
                probability_numerator *= 3;
        }
        if (successes <= 2)
            cdf_numerator += probability_numerator;
    }
    MeshValue *result = NULL;
    assert(example_bernoulli_cdf(ctx, &distribution, 2, NULL, &result) == MESH_OK);
    expect_fraction(ctx, result, cdf_numerator, 2 * 2 * 2 * 4 * 4);
    mesh_value_release(result);
}

static void check_weighted_population_moments(MeshContext *ctx)
{
    const int64_t rows[] = {1, 3, 4, -2, 2, 5};
    const uint64_t row_weights[] = {2, 3, 1}, repeats[] = {1, 2, 3};
    const MeshStatsInput stats = {2, 3, rows, row_weights, repeats};
    int64_t actual_rows[11][2];
    int64_t w = 0, linear[2] = {0}, centered[2][2] = {{0}};
    for (size_t group = 0; group < 3; group++) {
        for (size_t r = 0; r < repeats[group] * row_weights[group]; r++) {
            actual_rows[w][0] = rows[2 * group];
            actual_rows[w][1] = rows[2 * group + 1];
            linear[0] += actual_rows[w][0];
            linear[1] += actual_rows[w][1];
            w++;
        }
    }
    for (int64_t k = 0; k < w; k++) {
        for (size_t i = 0; i < 2; i++) {
            for (size_t j = 0; j < 2; j++)
                centered[i][j] += (w * actual_rows[k][i] - linear[i]) *
                                  (w * actual_rows[k][j] - linear[j]);
        }
    }
    MeshValue *result = NULL, *child = NULL;
    assert(example_weighted_population_moments(ctx, &stats, NULL, &result) == MESH_OK);
    assert(mesh_tuple_get(ctx, result, 0, &child) == MESH_OK);
    for (size_t i = 0; i < 2; i++) {
        MeshValue *number = read_vector_entry(ctx, child, i);
        expect_fraction(ctx, number, linear[i], w);
        mesh_value_release(number);
    }
    mesh_value_release(child);
    assert(mesh_tuple_get(ctx, result, 1, &child) == MESH_OK);
    for (size_t i = 0; i < 2; i++) {
        for (size_t j = 0; j < 2; j++) {
            MeshValue *number = read_vector_entry(ctx, child, i * 2 + j);
            expect_fraction(ctx, number, centered[i][j], w * w * w);
            mesh_value_release(number);
        }
    }
    mesh_value_release(child);
    mesh_value_release(result);
}
