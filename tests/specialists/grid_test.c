#include <mesh/formats/grid.h>
#include <mesh/formats/structured_fields.h>
#include <mesh/formats/tensor.h>
#include <mesh/adapters/fields.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <fenv.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeshValue *import(MeshContext *ctx, const char *id, const void *data, size_t size)
{
    MeshValue *value = NULL;
    assert(mesh_value_import(ctx, id, data, size, &value) == MESH_OK);
    return value;
}

static MeshValue *call(MeshContext *ctx, const char *id, const MeshAttr *attr, const MeshValue *left,
                       const MeshValue *right)
{
    MeshValue *value = NULL;
    const MeshRequest request = {id, attr, attr ? 1u : 0u};
    const MeshValue *args[] = {left, right};
    MeshApiStatus status = mesh_call(ctx, &request, args, right ? 2 : 1, NULL, &value);
    if (status != MESH_OK) {
        MeshValueInfo info;
        assert(mesh_value_describe(left, &info) == MESH_OK);
        fprintf(stderr, "%s on %s (bits=%zu rank=%zu): %s (%s)\n", id, info.format_id,
                info.coefficient_bits_upper, info.rank_upper, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    }
    assert(status == MESH_OK);
    return value;
}

static void check(MeshContext *ctx, MeshValue *value, int64_t expected)
{
    int64_t result;
    assert(mesh_value_get_i64(ctx, value, &result) == MESH_OK && result == expected);
    mesh_value_release(value);
}

static bool grid_upward_call(MeshContext *ctx, const char *pin, const MeshRequest *request,
                             const MeshValue *const *inputs, size_t count, const MeshPolicy *policy,
                             MeshApiStatus expected, MeshValue **output)
{
    const int saved = fegetround();
    if (saved == -1 || fesetround(FE_UPWARD) != 0) return false;
    MeshValue *marker = *output;
    const MeshAccounting before = mesh_context_usage(ctx);
    const MeshApiStatus status = mesh_call_specialist(ctx, pin, request, inputs, count, policy, output);
    const int after_rounding = fegetround();
    assert(fesetround(saved) == 0);
    assert(after_rounding == FE_UPWARD);
    if (status != expected)
        fprintf(stderr, "%s under FE_UPWARD returned %s (%s)\n", pin, mesh_status_string(status),
                mesh_context_diagnostic(ctx).message);
    assert(status == expected);
    if (expected != MESH_OK) {
        const MeshAccounting after = mesh_context_usage(ctx);
        assert(*output == marker && after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
        assert(after.charged_work >= before.charged_work);
    }
    printf("FE_UPWARD %s %s\n", pin, expected == MESH_OK ? "exact arithmetic succeeded" : "interval arithmetic refused");
    return true;
}

enum { GRID_AXES = 2, GRID_TAPS = 6, GRID_CELLS = 6 };
#include "grid/stencils.inc"
#include "grid/separable_bridge.inc"
#include "grid/filters.inc"
#include "grid/allocation.inc"
#include "grid/tiles.inc"

int main(void)
{
    check_stencil_bridge(MESH_BOUNDARY_ZERO);
    check_stencil_bridge(MESH_BOUNDARY_PERIODIC);
    check_stencil_caps();
    check_interval_stencil_bridge();
    check_rayleigh_distinct_axis_denominators();
    check_stencil_rank(MESH_BOUNDARY_ZERO, 5);
    check_stencil_rank(MESH_BOUNDARY_ZERO, 6);
    check_stencil_rank(MESH_BOUNDARY_PERIODIC, 5);
    check_stencil_rank(MESH_BOUNDARY_PERIODIC, 6);
    printf("registration_oracle B11.grid.kronecker.v1 inputs=4 domain=4 case=dense-stencil-action-and-trace checks=%d\n",
           2 * (GRID_CELLS * GRID_CELLS + 1));
    printf("registration_oracle S47.grid.cp.v1 inputs=4,4 domain=4 case=dense-stencil-action checks=%d\n",
           2 * GRID_CELLS * (GRID_CELLS + 1));
    printf("registration_oracle S47.grid.tt.v1 inputs=4,4 domain=4 case=dense-stencil-action checks=%d\n",
           2 * GRID_CELLS * (GRID_CELLS + 1));
    puts("registration_oracle S47.grid.rayleigh.v1 inputs=4,4 domain=4 case=dense-rayleigh-quotient checks=2");
    const size_t s47_faults = check_stencil_operator_faults();
    printf("S47 and B11 passed 32 adjacent work/live cap pairs (%zu refusals at the call).\n",
           check_grid_envelopes(bounded_stencil_call, 4));
    check_filter_tap_cap();
    printf("S48 and B10 passed 40 adjacent work/live cap pairs (%zu refusals at the call).\n",
           check_grid_envelopes(bounded_filter_call, 5));
    size_t s48_faults = 0;
    for (size_t periodic = 0; periodic < 2; ++periodic)
        for (size_t empty = 0; empty < 2; ++empty)
            for (size_t interval = 0; interval < 2; ++interval)
                s48_faults += check_filter_support(periodic ? MESH_BOUNDARY_PERIODIC : MESH_BOUNDARY_ZERO,
                                                   empty != 0, interval != 0);
    const MeshDomain filter_domains[] = {MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
    for (size_t i = 0; i < sizeof filter_domains / sizeof *filter_domains; ++i) {
        const int domain = (int)filter_domains[i];
        printf("registration_oracle S48.filter.cp.v1 inputs=%d,%d domain=%d case=dense-filter-and-sum checks=%d\n",
               domain, domain, domain, 4 * (FILTER_CELLS + 1));
        printf("registration_oracle S48.filter.field.v1 inputs=%d,%d domain=%d case=dense-filter-and-sum checks=%d\n",
               domain, domain, domain, 4 * (FILTER_CELLS + 1));
        printf("registration_oracle S48.field.eval.v1 inputs=%d domain=%d case=dense-filter-values checks=%d\n",
               domain, domain, 8 * FILTER_CELLS);
        printf("registration_oracle S48.field.sum.v1 inputs=%d domain=%d case=dense-filter-total checks=8\n",
               domain, domain);
    }
    check_separable_field_bridge();
    const size_t b11_faults = check_stencil_allocation_failures();
    size_t b10_faults = 0, b15_faults = 0, s49_faults = 0;
    check_field_allocation_failures(&b10_faults, &b15_faults, &s49_faults);
    size_t f06_planning = 0, f06_execution = 0;
    const size_t f06_fusions = check_multi_output_projected_tiles(&f06_planning, &f06_execution);
    printf("F06 multi-output plans selected %zu fusions and passed %zu planning and %zu execution allocation failures.\n",
           f06_fusions, f06_planning, f06_execution);
    printf("Grid and field bridges passed %zu B10, %zu B11 and %zu B15 allocation failures.\n",
           b10_faults, b11_faults, b15_faults);
    printf("Grid and field operations passed %zu S47, %zu S48 and %zu S49 allocation failures.\n",
           s47_faults, s48_faults, s49_faults);
    MeshConfig cfg = mesh_config_default();
    cfg.budget.work_units = SIZE_MAX / 16;
    MeshContext *ctx = NULL;
    assert(mesh_context_create(&cfg, &ctx) == MESH_OK);
    const uint64_t ids[] = {10, 11}, arities[] = {2, 2}, ranks[] = {1, 1, 1};
    const uint32_t limb1 = 1, limb2 = 2, limb3 = 3, limb4 = 4;
    const MeshNumberInput a = {.numerator = {1, 1, &limb1}}, b = {.numerator = {1, 1, &limb2}},
                          c = {.numerator = {1, 1, &limb3}}, d = {.numerator = {1, 1, &limb4}},
                          m = {.numerator = {-1, 1, &limb1}};
    const MeshNumberInput factors[] = {a, a, a, a}, stencil[] = {m, b, m};
    const int64_t offsets[] = {-1, 0, 1};
    const MeshGridKernelAxis axes[] = {
        {ids[0], 2, 3, offsets, stencil, a},
        {ids[1], 2, 3, offsets, stencil, a},
    };
    const MeshGridKernelInput info = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, axes};
    MeshValue *L = import(ctx, "linear.grid_stencil@1", &info, sizeof info);
    const MeshCpInput basis = {MESH_DOMAIN_Q, ids, arities, 2, 1, factors, 4};
    MeshValue *cp = import(ctx, "function.cp@1", &basis, sizeof basis);
    MeshValue *acted = call(ctx, "linear.apply", NULL, L, cp);
    check(ctx, call(ctx, "function.sum", NULL, acted, NULL), 8);
    check(ctx, call(ctx, "linear.rayleigh", NULL, L, cp), 2);
    const uint64_t pt[] = {0, 1};
    const MeshAttr coords = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {pt, 2}};
    check(ctx, call(ctx, "function.evaluate", &coords, acted, NULL), 2);
    MeshValue *kron = call(ctx, "linear.to_kronecker", NULL, L, NULL);
    const MeshRequest apply = {.operation_id = "linear.apply"};
    const MeshValue *apply_args[] = {kron, cp};
    MeshValue *applied = NULL;
    assert(mesh_call_specialist(ctx, "S17", &apply, apply_args, 2, NULL, &applied) == MESH_OK);
    check(ctx, call(ctx, "function.sum", NULL, applied, NULL), 8);
    const MeshRequest trace = {.operation_id = "linear.trace"};
    const MeshValue *grid_input[] = {L};
    MeshValue *trace_result = NULL;
    assert(mesh_call_specialist(ctx, "S17", &trace, grid_input, 1, NULL, &trace_result) == MESH_NO_ROUTE);
    assert(!trace_result);
    check(ctx, call(ctx, "linear.trace", NULL, L, NULL), 16);
    check(ctx, call(ctx, "linear.trace", NULL, kron, NULL), 16);
    mesh_value_release(applied);
    mesh_value_release(kron);
    mesh_value_release(acted);

    const MeshTtInput input_tt = {MESH_DOMAIN_Q, ids, arities, ranks, 2, factors, 4};
    MeshValue *tt = import(ctx, "function.tt@1", &input_tt, sizeof input_tt);
    MeshValue *out_tt = call(ctx, "linear.apply", NULL, L, tt);
    check(ctx, call(ctx, "function.sum", NULL, out_tt, NULL), 8);
    mesh_value_release(out_tt);
    mesh_value_release(tt);
    mesh_value_release(L);
    mesh_value_release(cp);

    const MeshNumberInput image_factors[] = {a, b, c, d}, taps[] = {a, a};
    const int64_t causal[] = {0, 1};
    const MeshGridKernelAxis k_axes[] = {
        {ids[0], 2, 2, causal, taps, a},
        {ids[1], 2, 2, causal, taps, a},
    };
    const MeshGridKernelInput filter = {MESH_DOMAIN_Q, MESH_BOUNDARY_ZERO, 2, k_axes};
    MeshValue *kernel = import(ctx, "signal.separable_kernel@1", &filter, sizeof filter);
    const MeshCpInput image = {MESH_DOMAIN_Q, ids, arities, 2, 1, image_factors, 4};
    MeshValue *source = import(ctx, "function.cp@1", &image, sizeof image);
    const MeshSeparableFieldInput wrapper = {source};
    MeshValue *field = import(ctx, "field.separable_discrete@1", &wrapper, sizeof wrapper);
    MeshValue *filtered = call(ctx, "signal.filter", NULL, kernel, field);
    const uint64_t j[] = {1, 1};
    const MeshAttr point = {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {j, 2}};
    check(ctx, call(ctx, "function.evaluate", &point, filtered, NULL), 21);
    check(ctx, call(ctx, "function.sum", NULL, filtered, NULL), 40);
    MeshValue *alias = call(ctx, "convert.cp", NULL, filtered, NULL);
    check(ctx, call(ctx, "function.evaluate", &point, alias, NULL), 21);
    mesh_value_release(alias);
    const MeshGridKernelInput cyclic = {MESH_DOMAIN_Q, MESH_BOUNDARY_PERIODIC, 2, k_axes};
    MeshValue *periodic = import(ctx, "signal.separable_kernel@1", &cyclic, sizeof cyclic);
    MeshValue *wrapped = call(ctx, "signal.filter", NULL, periodic, field);
    check(ctx, call(ctx, "function.evaluate", &point, wrapped, NULL), 21);
    check(ctx, call(ctx, "function.sum", NULL, wrapped, NULL), 84);
    mesh_value_release(wrapped);
    mesh_value_release(periodic);
    mesh_value_release(filtered);
    mesh_value_release(field);
    mesh_value_release(source);
    mesh_value_release(kernel);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("g4 grid and filters: ok");
}
