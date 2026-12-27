static int extended(void)
{
    puts("mesh comparative benchmark; mesh.work.v1; timings are median[min,max] of 7, microseconds; "
         "construction/import/plan single sample");
#ifdef __VERSION__
    printf("compiler=%s\n", __VERSION__);
#endif
    const size_t dims[] = {4, 8, 16, 32};
    for (size_t s = 1; s <= 3; s++)
        for (size_t i = 0; i < 4; i++)
            cp_case(dims[i], 2, 1, (unsigned)s);
    for (size_t s = 1; s <= 3; s++)
        for (size_t r = 1; r <= 4; r *= 2)
            for (unsigned w = 1; w <= 9; w += 4)
                cp_case(8, r, w, (unsigned)s);
    symbolic();
    contraction_refusals();
    const uint64_t counts[] = {8, 4096, UINT64_C(1000000000000)};
    for (uint32_t seed = 1; seed <= 3; seed++)
        for (size_t i = 0; i < 3; i++)
            instance_case(counts[i], seed);
    run_grouped_point_comparisons();
    run_weighted_automaton_comparisons();
    benchmark_binary_witnesses();
    if (SIZE_MAX > UINT32_MAX) {
        const size_t axis_sweep[] = {4, 16, 32};
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            for (size_t i = 0; i < sizeof axis_sweep / sizeof *axis_sweep; ++i)
                factor_case(axis_sweep[i], 2, 1, seed);
            for (size_t window = 2; window <= FACTOR_WINDOW; ++window)
                for (unsigned width = 1; width <= 9; width += 4)
                    factor_case(8, window, width, seed);
        }
        const char *operators[] = {"S17", "S18", "S19"};
        const size_t tensor_sweep[] = {4, 8, 16, 32, TENSOR_AXES};
        for (size_t op = 0; op < sizeof operators / sizeof *operators; ++op)
            for (uint32_t seed = 1; seed <= 3; ++seed) {
                for (size_t i = 0; i < sizeof tensor_sweep / sizeof *tensor_sweep; ++i)
                    compact_operator_case(operators[op], tensor_sweep[i], 2, 1, seed);
                for (size_t rank = 1; rank <= TENSOR_RANK; rank *= 2)
                    for (unsigned width = 1; width <= 9; width += 4)
                        if (rank != 2 || width != 1)
                            compact_operator_case(operators[op], 8, rank, width, seed);
            }
        const size_t grouped_sweep[] = {4, 8, 16, 48, 128};
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            for (size_t i = 0; i < sizeof grouped_sweep / sizeof *grouped_sweep; ++i)
                grouped_case(grouped_sweep[i], 2, 1, seed);
            for (size_t groups = 2; groups <= GROUPS_MAX; ++groups)
                for (unsigned width = 1; width <= 9; width += 4)
                    if (groups != 2 || width != 1)
                        grouped_case(8, groups, width, seed);
        }
    }
    const size_t dimensions[] = {4, 16, 128, 1024};
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i)
            low_rank_case(dimensions[i], 2, 1, seed);
        for (size_t rank = 1; rank <= LOW_RANK_MAX; rank *= 2)
            for (unsigned width = 1; width <= 9; width += 4)
                low_rank_case(16, rank, width, seed);
    }
    if (SIZE_MAX > UINT32_MAX)
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            for (size_t i = 0; i < sizeof dimensions / sizeof *dimensions; ++i) {
                csr_case(dimensions[i], 3, 1, seed);
                banded_case(dimensions[i], 2, 1, seed);
            }
            const size_t supports[] = {1, 3, 7}, lowers[] = {1, 2, 4};
            for (size_t i = 0; i < sizeof supports / sizeof *supports; ++i)
                for (unsigned width = 1; width <= 9; width += 4) {
                    csr_case(16, supports[i], width, seed);
                    banded_case(16, lowers[i], width, seed);
                }
            const size_t bdd_sizes[] = {4, 8, 16, 32, 60};
            for (size_t i = 0; i < sizeof bdd_sizes / sizeof *bdd_sizes; ++i) {
                const size_t n = bdd_sizes[i];
                bdd_case(n, n - n / 4, 3, seed);
            }
            for (size_t support = 4; support <= 16; support *= 2)
                bdd_case(16, support, 3, seed);
            for (size_t cap = 1; cap <= 9; cap += 4)
                bdd_case(16, 12, cap, seed);
            const uint64_t indices[] = {4, 16, 128, 1024, UINT64_C(1) << 20, UINT64_C(1) << 40};
            for (size_t i = 0; i < sizeof indices / sizeof *indices; ++i)
                recurrence_case(4, indices[i], 5, seed);
            for (size_t order = 2; order <= RECURRENCE_MAX_ORDER; order *= 2)
                for (unsigned width = 1; width <= 9; width += 4)
                    if (order != 4 || width != 5)
                        recurrence_case(order, 1024, width, seed);
            const size_t states[] = {4, 16, 128, 512, 2048};
            const uint64_t repetitions[] = {4, 16, 128, 16384, UINT64_C(1) << 40};
            for (size_t i = 0; i < sizeof states / sizeof *states; ++i)
                automaton_case(states[i], 2, 3, 1024, seed);
            for (size_t i = 0; i < sizeof repetitions / sizeof *repetitions; ++i)
                automaton_case(128, 2, 3, repetitions[i], seed);
            const size_t lengths[] = {1, 3, 16};
            for (size_t alphabet = 2; alphabet <= 8; alphabet *= 2)
                for (size_t i = 0; i < sizeof lengths / sizeof *lengths; ++i)
                    if (alphabet != 2 || lengths[i] != 3)
                        automaton_case(128, alphabet, lengths[i], 1024, seed);
            const size_t group_sizes[] = {4, 8, 16, 32, 128};
            const size_t cutoffs[] = {0, 1, 5, 8, 16, 32};
            const unsigned widths[] = {1, 4, 8};
            const uint64_t failures[] = {4, 16, 4096, UINT64_C(1) << 40};
            for (size_t i = 0; i < sizeof group_sizes / sizeof *group_sizes; ++i)
                pgf_case(group_sizes[i], 2, 3, 4, 128, seed);
            for (size_t uncertain = 1; uncertain <= 3; ++uncertain)
                for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i)
                    if (uncertain != 2 || widths[i] != 4)
                        pgf_case(8, uncertain, 3, widths[i], 128, seed);
            for (size_t i = 0; i < sizeof cutoffs / sizeof *cutoffs; ++i)
                pgf_case(8, 2, cutoffs[i], 4, 128, seed);
            for (size_t i = 0; i < sizeof failures / sizeof *failures; ++i)
                pgf_case(8, 2, 3, 4, failures[i], seed);
            const size_t markov_states[] = {4, 8, 16, 24};
            const uint64_t step_counts[] = {0, 1, 2, 6, 10};
            const uint64_t deterministic_steps[] = {4, 16, 4096, UINT64_C(1) << 40};
            for (size_t i = 0; i < sizeof markov_states / sizeof *markov_states; ++i)
                markov_case(markov_states[i], 2, 3, 4, seed);
            for (size_t support = 2; support <= 4; ++support)
                for (unsigned bits = 2; bits <= 8; bits *= 2)
                    if (support != 2 || bits != 4)
                        markov_case(8, support, 3, bits, seed);
            for (size_t i = 0; i < sizeof step_counts / sizeof *step_counts; ++i)
                markov_case(8, 2, step_counts[i], 4, seed);
            for (size_t i = 0; i < sizeof deterministic_steps / sizeof *deterministic_steps; ++i)
                markov_case(8, 1, deterministic_steps[i], 0, seed);
            const size_t features[] = {2, 4, 8, 16, STATS_MAX_DIMENSION};
            const uint64_t copies[] = {4, 4096, UINT64_C(1) << 20, UINT64_C(1) << 40};
            for (size_t i = 0; i < sizeof features / sizeof *features; ++i)
                stats_case(features[i], 2, 6, 512, seed);
            for (size_t pairs = 1; pairs <= STATS_MAX_PAIRS; pairs *= 2)
                for (unsigned width = 3; width <= 9; width += 3)
                    if (pairs != 2 || width != 6)
                        stats_case(8, pairs, width, 512, seed);
            for (size_t i = 0; i < sizeof copies / sizeof *copies; ++i)
                stats_case(8, 2, 6, copies[i], seed);
            const size_t symbolic_axes[] = {4, 8, 16, 32, 64, 65, SYMBOLIC_AXES};
            for (size_t i = 0; i < sizeof symbolic_axes / sizeof *symbolic_axes; ++i) {
                symbolic_case(symbolic_axes[i], 4, 0, 2, 1, seed);
                symbolic_case(symbolic_axes[i], 4, 4, 2, 1, seed);
            }
            for (size_t terms = 4; terms <= SYMBOLIC_TERMS; terms *= 2)
                for (unsigned width = 1; width <= 9; width += 4)
                    if (terms != 4 || width != 1) {
                        symbolic_case(8, terms, 0, 2, width, seed);
                        symbolic_case(8, terms, terms, 2, width, seed);
                    }
            for (size_t degree = 4; degree <= 8; degree *= 2) {
                symbolic_case(8, 8, 0, degree, 1, seed);
                symbolic_case(8, 8, 8, degree, 1, seed);
            }
            symbolic_case(SYMBOLIC_AXES, 4, SYMBOLIC_TERMS, 4, 5, seed);
            const uint64_t exponents[] = {64, 128, 1024, 65536, UINT64_C(1) << 23, UINT64_C(1) << 24,
                                          UINT64_C(1000000000000)};
            const unsigned count_widths[] = {2, 9, 31};
            for (size_t i = 0; i < sizeof exponents / sizeof *exponents; ++i)
                dyadic_case(exponents[i], 2, 9, seed);
            for (size_t terms = 2; terms <= DYADIC_TERMS; terms *= 2)
                for (size_t i = 0; i < sizeof count_widths / sizeof *count_widths; ++i)
                    dyadic_case(4096, terms, count_widths[i], seed);
            const uint64_t polynomial_degrees[] = {4, 16, 128, 1024, 65536, UINT64_C(1) << 18, UINT64_C(1) << 40};
            for (size_t i = 0; i < sizeof polynomial_degrees / sizeof *polynomial_degrees; ++i)
                univariate_case(polynomial_degrees[i], 4, 5, true, seed);
            for (size_t terms = 2; terms <= UNIVARIATE_TERMS; terms *= 2)
                for (unsigned width = 1; width <= 9; width += 4)
                    if (terms != 4 || width != 5)
                        univariate_case(128, terms, width, true, seed);
            for (uint64_t degree = 4; degree <= 16; degree *= 2)
                for (unsigned width = 1; width <= 9; width += 4)
                    univariate_case(degree, 4, width, false, seed);
            const size_t continuous_axes[] = {4, 8, 12, 16, 32, CONTINUOUS_AXES};
            for (size_t i = 0; i < sizeof continuous_axes / sizeof *continuous_axes; ++i)
                continuous_case(continuous_axes[i], 2, 3, 5, seed);
            for (size_t rank = 1; rank <= CONTINUOUS_RANK; rank *= 2)
                for (unsigned width = 5; width <= 13; width += 4)
                    if (rank != 2 || width != 5)
                        continuous_case(8, rank, 3, width, seed);
            continuous_case(8, 2, 1, 5, seed);
            continuous_case(8, 2, 7, 5, seed);
            for (size_t count = 4; count <= NEWTON_NODES; count *= 2)
                newton_case(count, 3, 9, seed);
            for (size_t degree = 1; degree <= 7; degree = 2 * degree + 1)
                for (unsigned width = 9; width <= 23; width += 7)
                    if (degree != 3 || width != 9)
                        newton_case(16, degree, width, seed);
            const size_t convolution_sizes[] = {8, 32, 128, 512, 2048, 16384, 65536};
            for (size_t i = 0; i < sizeof convolution_sizes / sizeof *convolution_sizes; ++i)
                convolution_case(convolution_sizes[i], convolution_sizes[i], 12, seed);
            const size_t convolution_right[] = {32, 64, 128, 512};
            const unsigned signal_widths[] = {4, 12, 24};
            for (size_t i = 0; i < sizeof convolution_right / sizeof *convolution_right; ++i)
                for (size_t j = 0; j < sizeof signal_widths / sizeof *signal_widths; ++j)
                    if (convolution_right[i] != 512 || signal_widths[j] != 12)
                        convolution_case(512, convolution_right[i], signal_widths[j], seed);
            const size_t dag_vertices[] = {4, 8, 16, 64, 128, 512, 1024, 4096, 8192};
            const size_t branch_counts[] = {0, 1, 2, 4, 8, 16, 28};
            for (size_t i = 0; i < sizeof dag_vertices / sizeof *dag_vertices; ++i)
                dag_case(dag_vertices[i], 2, 9, seed);
            for (size_t i = 0; i < sizeof branch_counts / sizeof *branch_counts; ++i)
                for (unsigned width = 1; width <= 17; width += 8)
                    if (branch_counts[i] != 2 || width != 9)
                        dag_case(128, branch_counts[i], width, seed);
            const size_t graph_vertices[] = {4, 8, 16, 64, 256, 1024, 4096, 16384, 32768};
            const size_t fanouts[] = {1, 3, 7};
            for (size_t i = 0; i < sizeof graph_vertices / sizeof *graph_vertices; ++i)
                reachability_case(graph_vertices[i], 2, 1, seed);
            for (size_t groups = 1; groups <= 8; groups *= 2)
                for (size_t i = 0; i < sizeof fanouts / sizeof *fanouts; ++i)
                    if (groups != 2 || fanouts[i] != 1)
                        reachability_case(256, groups, fanouts[i], seed);
            const size_t control_axes[] = {4, 8, 12, 16, 32, 64, 96, 128};
            const size_t control_bits[] = {1, 2, 4, 6};
            for (size_t i = 0; i < sizeof control_axes / sizeof *control_axes; ++i) {
                const size_t n = control_axes[i];
                control_case(n, 2, n > 48 ? n - 48 : 1, seed);
            }
            for (size_t i = 0; i < sizeof control_bits / sizeof *control_bits; ++i)
                for (size_t fixed = 1; fixed <= 4; fixed *= 2)
                    if (control_bits[i] != 2 || fixed != 1)
                        control_case(12, control_bits[i], fixed, seed);
            for (size_t n = 4; n <= PRODUCT_AXES; n *= 2)
                product_case(n, 2, 2, 2, seed);
            for (size_t active = 1; active <= PRODUCT_ACTIVE; active *= 2)
                for (size_t support = 2; support <= PRODUCT_LOCAL; support *= 2)
                    product_case(16, active, support, 4, seed);
            const unsigned coordinates[] = {1, 2, 4, 12, 40};
            for (size_t i = 0; i < sizeof coordinates / sizeof *coordinates; ++i) {
                if (coordinates[i] != 4)
                    product_case(16, 4, 2, coordinates[i], seed);
                if (coordinates[i] != 2)
                    product_case(4, 2, 2, coordinates[i], seed);
            }
            const size_t tropical_axes[] = {4, 8, 12, 16, 32, 64, 96, TROPICAL_AXES};
            const unsigned tropical_widths[] = {1, 5, 9, 17};
            for (size_t i = 0; i < sizeof tropical_axes / sizeof *tropical_axes; ++i)
                tropical_case(tropical_axes[i], 2, 5, seed);
            for (size_t rank = 1; rank <= TROPICAL_RANK; rank *= 2)
                for (size_t i = 0; i < sizeof tropical_widths / sizeof *tropical_widths; ++i)
                    if (rank != 2 || tropical_widths[i] != 5)
                        tropical_case(12, rank, tropical_widths[i], seed);
            const size_t unary_axes[] = {4, 8, 16, 32, 64, 128, 256, 1024, UNARY_AXES};
            const size_t constant_axes[] = {0, 1, 2, 4, 8, 16};
            for (size_t i = 0; i < sizeof unary_axes / sizeof *unary_axes; ++i)
                unary_case(unary_axes[i], 2, true, seed);
            for (size_t i = 0; i < sizeof constant_axes / sizeof *constant_axes; ++i) {
                if (constant_axes[i] != 2)
                    unary_case(16, constant_axes[i], true, seed);
                if (constant_axes[i])
                    unary_case(16, constant_axes[i], false, seed);
            }
            for (size_t constants = 32; constants <= 48; constants += 16) {
                unary_case(128, constants, true, seed);
                unary_case(128, constants, false, seed);
            }
            const struct {size_t rows, cols, rank;} affine_shapes[] = {
                {4, 4, 2}, {8, 8, 4}, {16, 12, 8}, {12, 16, 8}, {32, 64, 24}, {64, 32, 24},
                {64, 129, 24}, {192, 256, 24}, {256, 192, 24}, {256, 256, 24},
            }, constraint_shapes[] = {
                {4, 4, 2}, {8, 8, 4}, {16, 12, 8}, {12, 16, 8}, {32, 48, 24}, {64, 32, 16},
                {96, 129, 84}, {192, 192, 152}, {256, 192, 152}, {256, 256, 216},
            };
            for (size_t i = 0; i < sizeof affine_shapes / sizeof *affine_shapes; ++i)
                gf2_case(false, affine_shapes[i].rows, affine_shapes[i].cols, affine_shapes[i].rank, 80, false, seed);
            for (size_t i = 0; i < sizeof constraint_shapes / sizeof *constraint_shapes; ++i)
                gf2_case(true, constraint_shapes[i].rows, constraint_shapes[i].cols, constraint_shapes[i].rank, 80, false, seed);
            const size_t affine_ranks[] = {2, 4, 8, 16, 24, 32}, constraint_ranks[] = {2, 4, 8, 12};
            const unsigned fill_thresholds[] = {16, 80, 192};
            for (size_t i = 0; i < sizeof affine_ranks / sizeof *affine_ranks; ++i)
                for (size_t j = 0; j < sizeof fill_thresholds / sizeof *fill_thresholds; ++j)
                    gf2_case(false, 32, 48, affine_ranks[i], fill_thresholds[j], false, seed);
            for (size_t i = 0; i < sizeof constraint_ranks / sizeof *constraint_ranks; ++i)
                for (size_t j = 0; j < sizeof fill_thresholds / sizeof *fill_thresholds; ++j) {
                    if (constraint_ranks[i] != 8 || fill_thresholds[j] != 80)
                        gf2_case(true, 16, 12, constraint_ranks[i], fill_thresholds[j], false, seed);
                    gf2_case(true, 16, 12, constraint_ranks[i], fill_thresholds[j], true, seed);
                }
            const size_t response_dims[] = {1, 2, 4, 8, 12};
            const unsigned response_widths[] = {1, 7, 11};
            for (size_t i = 0; i < sizeof response_dims / sizeof *response_dims; ++i)
                response_case(response_dims[i], 4, 3, seed);
            for (size_t k = 1; k <= 128; k *= 2)
                if (k != 4)
                    response_case(4, k, 3, seed);
            for (size_t i = 0; i < sizeof response_widths / sizeof *response_widths; ++i)
                response_case(4, 16, response_widths[i], seed);
            const size_t woodbury_dims[] = {4, 8, 16, 32, 48, 64, 96};
            for (size_t i = 0; i < sizeof woodbury_dims / sizeof *woodbury_dims; ++i)
                woodbury_case(woodbury_dims[i], 2, 5, seed);
            for (size_t rank = 1; rank <= UPDATE_RANK; rank *= 2)
                for (unsigned width = 1; width <= 9; width += 4)
                    if (rank != 2 || width != 5)
                        woodbury_case(16, rank, width, seed);
            const struct {size_t rows, cols;} ridge_shapes[] = {
                {6, 4}, {8, 8}, {16, 8}, {24, 16}, {32, 24}, {48, 32}, {64, 48}, {96, 64},
            };
            for (size_t i = 0; i < sizeof ridge_shapes / sizeof *ridge_shapes; ++i)
                ridge_case(ridge_shapes[i].rows, ridge_shapes[i].cols, 2, 3, seed);
            const unsigned ridge_widths[] = {1, 3, 5, 9};
            for (size_t rank = 1; rank <= UPDATE_RANK; rank *= 2)
                for (size_t i = 0; i < sizeof ridge_widths / sizeof *ridge_widths; ++i)
                    if (rank != 2 || ridge_widths[i] != 3)
                        ridge_case(24, 16, rank, ridge_widths[i], seed);
        }
    run_process_variant_comparisons();
    run_interval_recurrence_comparisons();
    if (SIZE_MAX > UINT32_MAX) {
        relation_chain_sweep();
        interaction_sweep();
    }
    interaction_reuse_sweep();
    if (SIZE_MAX > UINT32_MAX) {
        benchmark_extraction();
        piecewise_bounds_sweep();
        instance_scaling_sweep();
    }
    benchmark_affine3();
    benchmark_constraint_projection();
    benchmark_affine_gf2_composition();
    legacy_probability_sweep();
    legacy_discrete_sweeps();
    benchmark_legacy_numeric();
    benchmark_field_ops();
    benchmark_ad();
    run_interval_ad_comparisons();
    if (SIZE_MAX <= UINT32_MAX)
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            continuous_case(4, 2, 3, 5, seed);
            continuous_case(8, 2, 3, 5, seed);
        }
    mixed_relation_power_sweep();
    run_interpolation_growth_comparisons();
    benchmark_enclosed_extraction();
    benchmark_enclosed_grid();
    benchmark_enclosed_tt_contraction();
    benchmark_boolean_support_products();
    benchmark_rational_tt_contraction();
    benchmark_rational_support_products();
    return 0;
}
