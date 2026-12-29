#include <mesh/formats/separated.h>
#include <mesh/formats/tensor.h>
#include <mesh/mesh.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void unary_oracle(const char *pin, MeshDomain input, MeshDomain output, const char *fixture, size_t checks) {
  printf("registration_oracle %s inputs=%d domain=%d case=%s checks=%zu\n", pin, (int)input, (int)output,
         fixture, checks);
}

static void binary_oracle(const char *pin, MeshDomain left, MeshDomain right, MeshDomain output,
                          const char *fixture, size_t checks) {
  printf("registration_oracle %s inputs=%d,%d domain=%d case=%s checks=%zu\n", pin, (int)left, (int)right,
         (int)output, fixture, checks);
}

static void transfer_oracle(const char *pin, MeshDomain domain, const char *fixture, size_t checks) {
  printf("registration_oracle %s inputs=%d,%d,%d domain=%d case=%s checks=%zu\n", pin, (int)domain, (int)domain,
         (int)domain, (int)domain, fixture, checks);
}

#include "tensor/transfer.inc"
#include "tensor/bridges.inc"
#include "tensor/probabilities.inc"
#include "tensor/rectangular.inc"
#include "tensor/operator_growth.inc"
#include "tensor/domains.inc"
#include "tensor/faults.inc"
#include "tensor/discrete_fusions.inc"
#include "tensor/rationals.inc"
#include "tensor/uneven_ranks.inc"
#include "tensor/bounds.inc"

int main(void) {
  check_malformed_mpo_imports();
  check_rectangular_operator_caps();
  check_tensor_registration_faults();
  check_discrete_tensor_import_faults();
  check_discrete_tensor_fusions();
  check_f02_allocation_failures();
  check_small_q_mpo_composition();
  check_mixed_arity_operator_growth();
  check_uneven_mpo_fill();
  check_enclosed_uneven_mpo();
  check_f02_growth();
  check_fixed_tt_width();
  const MeshDomain operator_domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
  for (size_t d = 0; d < sizeof operator_domains / sizeof *operator_domains; ++d) {
    check_rectangular_operator(false, operator_domains[d]);
    check_rectangular_operator(true, operator_domains[d]);
  }
  const MeshDomain train_domains[] = {MESH_DOMAIN_Z, MESH_DOMAIN_BOOL, MESH_DOMAIN_NAT, MESH_DOMAIN_Q, MESH_DOMAIN_INTERVAL};
  for (size_t d = 0; d < sizeof train_domains / sizeof *train_domains; ++d) check_typed_tt(train_domains[d]);
  check_f01();
  check_long_enclosed_contraction();
  check_tt_q_growth();
  check_f03();
  check_rational_f02();
  check_cp_bridge_domains();
  check_small_rational_cp_bridge();
  check_rectangular_mpo_bridge();
  check_interval_mpo_bridge();
  check_tensor_bridge_limits();
  check_rational_mpo_bridge();
  check_probability_bound();
  check_typed_probability(MESH_DOMAIN_Q);
  check_typed_probability(MESH_DOMAIN_INTERVAL);
  MeshContext *ctx = NULL;
  MeshValue *v = NULL, *scalar = NULL;
  const uint64_t ids[] = {3, 7}, dims[] = {2, 2}, ranks[] = {1, 2, 1};
  const int64_t cores[] = {1, 0, 0, 1, 2, 3, 5, 7};
  MeshTtI64Input tt = {ids, dims, ranks, 2, cores, 8};
  MeshConfig config = mesh_config_default();
  /* The unfused probability graph propagates conservative rational widths. */
  config.budget.work_units = SIZE_MAX / 16;
  assert(mesh_context_create(&config, &ctx) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &v) ==
         MESH_OK);
  const MeshValue *args[] = {v};
  MeshRequest sum = {"function.sum", NULL, 0};
  int64_t got;
  assert(mesh_call(ctx, &sum, args, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 17);
  mesh_value_release(scalar);
  const int64_t oracle[] = {2, 3, 5, 7};
  for (uint64_t i = 0; i < 2; i++)
    for (uint64_t j = 0; j < 2; j++) {
      uint64_t idx[] = {i, j};
      MeshAttr a = {.key = "indices",
                    .kind = MESH_ATTR_U64_LIST,
                    .as.u64_list = {idx, 2}};
      MeshRequest req = {"function.evaluate", &a, 1};
      scalar = NULL;
      assert(mesh_call(ctx, &req, args, 1, NULL, &scalar) == MESH_OK);
      assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK &&
             got == oracle[2 * i + j]);
      mesh_value_release(scalar);
    }
  const MeshValue *pair[] = {v, v};
  MeshRequest contract = {"function.contract", NULL, 0};
  scalar = NULL;
  assert(mesh_call(ctx, &contract, pair, 2, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 87);
  mesh_value_release(scalar);
  MeshValue *transformed = NULL;
  MeshRequest add = {"function.add", NULL, 0},
              mul = {"function.multiply", NULL, 0};
  assert(mesh_call(ctx, &add, pair, 2, NULL, &transformed) == MESH_OK);
  const MeshValue *tr[] = {transformed};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, tr, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 34);
  mesh_value_release(scalar);
  mesh_value_release(transformed);
  assert(mesh_call(ctx, &mul, pair, 2, NULL, &transformed) == MESH_OK);
  tr[0] = transformed;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, tr, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 87);
  mesh_value_release(scalar);
  mesh_value_release(transformed);
  uint64_t sel_axis[] = {3}, sel_index[] = {1};
  MeshAttr sel[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sel_axis, 1}},
      {.key = "indices",
       .kind = MESH_ATTR_U64_LIST,
       .as.u64_list = {sel_index, 1}}};
  MeshRequest cond = {"function.condition", sel, 2};
  MeshValue *conditioned = NULL;
  assert(mesh_call(ctx, &cond, args, 1, NULL, &conditioned) == MESH_OK);
  const MeshValue *condargs[] = {conditioned};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 12);
  mesh_value_release(scalar);
  mesh_value_release(conditioned);
  sel_axis[0] = 7;
  sel_index[0] = 0;
  conditioned = NULL;
  assert(mesh_call(ctx, &cond, args, 1, NULL, &conditioned) == MESH_OK);
  condargs[0] = conditioned;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 7);
  mesh_value_release(scalar);
  mesh_value_release(conditioned);
  const uint64_t ids3[] = {3, 7, 9}, dims3[] = {2, 2, 2},
                 ranks3[] = {1, 1, 1, 1};
  const int64_t core3[] = {2, 3, 5, 7, 11, 13};
  MeshTtI64Input tt3 = {ids3, dims3, ranks3, 3, core3, 6};
  MeshValue *v3 = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &tt3, sizeof tt3, &v3) ==
         MESH_OK);
  uint64_t sel3[] = {3, 9}, idx3[] = {0, 1};
  MeshAttr attrs3[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {sel3, 2}},
      {.key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {idx3, 2}}};
  MeshRequest c3 = {"function.condition", attrs3, 2};
  const MeshValue *arg3[] = {v3};
  conditioned = NULL;
  assert(mesh_call(ctx, &c3, arg3, 1, NULL, &conditioned) == MESH_OK);
  condargs[0] = conditioned;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 312);
  mesh_value_release(scalar);
  mesh_value_release(conditioned);
  uint64_t all_axes[] = {9, 3, 7}, all_indices[] = {1, 1, 0};
  MeshAttr all_attrs[] = {
      {.key = "axes", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {all_axes, 3}},
      {.key = "indices",
       .kind = MESH_ATTR_U64_LIST,
       .as.u64_list = {all_indices, 3}}};
  MeshRequest all_cond = {"function.condition", all_attrs, 2};
  conditioned = NULL;
  assert(mesh_call(ctx, &all_cond, arg3, 1, NULL, &conditioned) == MESH_OK);
  MeshValueInfo scalar_info;
  assert(mesh_value_describe(conditioned, &scalar_info) == MESH_OK &&
         scalar_info.logical_axis_count == 0);
  condargs[0] = conditioned;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 195);
  mesh_value_release(scalar);
  MeshAttr no_indices = {
      .key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {NULL, 0}};
  MeshRequest scalar_eval = {"function.evaluate", &no_indices, 1};
  scalar = NULL;
  assert(mesh_call(ctx, &scalar_eval, condargs, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 195);
  mesh_value_release(scalar);
  const uint64_t scalar_rank[] = {1};
  const int64_t scalar_value = 3;
  MeshTtI64Input scalar_input = {NULL, NULL, scalar_rank, 0, &scalar_value, 1};
  MeshValue *imported_scalar = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &scalar_input,
                           sizeof scalar_input, &imported_scalar) == MESH_OK);
  const MeshValue *scalar_pair[] = {conditioned, imported_scalar};
  MeshValue *scalar_tt = NULL;
  assert(mesh_call(ctx, &mul, scalar_pair, 2, NULL, &scalar_tt) == MESH_OK);
  const MeshValue *scalar_tt_arg[] = {scalar_tt};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, scalar_tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 585);
  mesh_value_release(scalar);
  mesh_value_release(scalar_tt);
  scalar = NULL;
  assert(mesh_call(ctx, &contract, scalar_pair, 2, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 585);
  mesh_value_release(scalar);
  scalar_tt = NULL;
  assert(mesh_call(ctx, &add, scalar_pair, 2, NULL, &scalar_tt) == MESH_OK);
  scalar_tt_arg[0] = scalar_tt;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, scalar_tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 198);
  mesh_value_release(scalar);
  mesh_value_release(scalar_tt);
  const int64_t cp_scalar_coeffs[] = {4, -2};
  MeshCpI64Input cp_scalar = {NULL, NULL, 0, 2, cp_scalar_coeffs, 2};
  MeshValue *cp_scalar_value = NULL, *cp_scalar_tt = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &cp_scalar, sizeof cp_scalar,
                           &cp_scalar_value) == MESH_OK);
  const MeshValue *cp_scalar_arg[] = {cp_scalar_value};
  MeshRequest scalar_convert = {"convert.tt", NULL, 0};
  assert(mesh_call(ctx, &scalar_convert, cp_scalar_arg, 1, NULL,
                   &cp_scalar_tt) == MESH_OK);
  scalar_tt_arg[0] = cp_scalar_tt;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, scalar_tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 2);
  mesh_value_release(scalar);
  mesh_value_release(cp_scalar_tt);
  mesh_value_release(cp_scalar_value);
  mesh_value_release(imported_scalar);
  mesh_value_release(conditioned);
  mesh_value_release(v3);
  uint64_t badr[] = {2, 2, 1};
  MeshTtI64Input bad = {ids, dims, badr, 2, cores, 8};
  MeshValue *unchanged = v;
  assert(mesh_value_import(ctx, "function.tt@1", &bad, sizeof bad,
                           &unchanged) == MESH_INVALID &&
         unchanged == v);
  mesh_value_release(v);
  const int64_t factors[] = {1, 2, 3, 4, 2, 0, 1, 1};
  MeshCpI64Input cp = {ids, dims, 2, 2, factors, 8};
  MeshValue *cv = NULL, *converted = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &cp, sizeof cp, &cv) ==
         MESH_OK);
  const MeshValue *cp_arg[] = {cv};
  MeshRequest convert = {"convert.tt", NULL, 0};
  assert(mesh_call(ctx, &convert, cp_arg, 1, NULL, &converted) == MESH_OK);
  const MeshValue *tt_arg[] = {converted};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, tt_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 25);
  mesh_value_release(scalar);
  const int64_t cp_oracle[] = {5, 6, 6, 8};
  for (uint64_t i = 0; i < 2; i++)
    for (uint64_t j = 0; j < 2; j++) {
      uint64_t idx[] = {i, j};
      MeshAttr a = {.key = "indices",
                    .kind = MESH_ATTR_U64_LIST,
                    .as.u64_list = {idx, 2}};
      MeshRequest req = {"function.evaluate", &a, 1};
      scalar = NULL;
      assert(mesh_call(ctx, &req, tt_arg, 1, NULL, &scalar) == MESH_OK);
      assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK &&
             got == cp_oracle[2 * i + j]);
      mesh_value_release(scalar);
    }
  mesh_value_release(converted);
  mesh_value_release(cv);
  const uint64_t oneid[] = {3}, onedim[] = {2}, onerank[] = {1, 1};
  MeshNumberInput icore[] = {{.interval = {0.1, 0.1}},
                             {.interval = {0.2, 0.2}}};
  MeshTtInput interval = {
      MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1, icore, 2};
  MeshValue *iv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &interval, sizeof interval,
                           &iv) == MESH_OK);
  const MeshValue *ia[] = {iv};
  MeshPolicy policy = mesh_policy_default();
  policy.precision = MESH_PRECISION_ENCLOSED;
  scalar = NULL;
  assert(mesh_call(ctx, &sum, ia, 1, &policy, &scalar) == MESH_OK);
  MeshInterval enclosure;
  assert(mesh_value_get_interval(ctx, scalar, &enclosure) == MESH_OK);
  assert(enclosure.lower <= 0.3 && enclosure.upper >= 0.3);
  mesh_value_release(scalar);
  mesh_value_release(iv);
  check_enclosed_f01(ctx);
  const uint32_t one_limb = 1, two_limb = 2, three_limb = 3;
  MeshNumberInput qcore[] = {
      {.numerator = {1, 1, &one_limb}, .denominator = {1, 1, &two_limb}},
      {.numerator = {1, 1, &one_limb}, .denominator = {1, 1, &three_limb}}};
  MeshTtInput rational = {MESH_DOMAIN_Q, oneid, onedim, onerank, 1, qcore, 2};
  MeshValue *qv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &rational, sizeof rational,
                           &qv) == MESH_OK);
  const MeshValue *qa[] = {qv};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, qa, 1, NULL, &scalar) == MESH_OK);
  MeshBlob rational_text = {0};
  assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0,
                           &rational_text) == MESH_OK);
  assert(strcmp(rational_text.data, "5/6") == 0);
  mesh_blob_release(ctx, &rational_text);
  mesh_value_release(scalar);
  mesh_value_release(qv);
  const uint64_t prob_ranks[] = {1, 1, 1};
  const int64_t weight_cores[] = {1, 3, 2, 1},
                observable_cores[] = {0, 1, 1, 1};
  MeshTtI64Input weights = {ids, dims, prob_ranks, 2, weight_cores, 4};
  MeshTtI64Input observable = {ids, dims, prob_ranks, 2, observable_cores, 4};
  MeshValue *weight = NULL, *obs = NULL, *normal = NULL, *expect = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &weights, sizeof weights,
                           &weight) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &observable, sizeof observable,
                           &obs) == MESH_OK);
  const MeshValue *prob_args[] = {weight, obs};
  MeshRequest expectation = {"distribution.expectation", NULL, 0},
              normalize = {"distribution.normalize", NULL, 0};
  assert(mesh_call(ctx, &expectation, prob_args, 2, NULL, &expect) == MESH_OK);
  MeshBlob expectation_text = {0};
  assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0,
                           &expectation_text) == MESH_OK);
  assert(strcmp(expectation_text.data, "3/4") == 0);
  mesh_blob_release(ctx, &expectation_text);
  mesh_value_release(expect);

  MeshGraph *probability_graph = NULL;
  assert(mesh_graph_create(ctx, &probability_graph) == MESH_OK);
  MeshNodeId probability_inputs[2], normalized, average;
  assert(mesh_graph_input(probability_graph, 0, &probability_inputs[0]) == MESH_OK);
  assert(mesh_graph_input(probability_graph, 1, &probability_inputs[1]) == MESH_OK);
  assert(mesh_graph_add(probability_graph, &normalize, probability_inputs, 1, &normalized) == MESH_OK);
  const MeshNodeId average_inputs[] = {normalized, probability_inputs[1]};
  assert(mesh_graph_add(probability_graph, &expectation, average_inputs, 2, &average) == MESH_OK);
  assert(mesh_graph_set_outputs(probability_graph, &average, 1) == MESH_OK);
  for (size_t i = 0; i < 2; ++i) {
    MeshPolicy fusion_policy = mesh_policy_default();
    fusion_policy.disable_fusion = i != 0;
    MeshPlan *plan = NULL;
    MeshApiStatus compile_status = mesh_plan_compile(ctx, probability_graph, prob_args, 2, &fusion_policy, &plan);
    if (compile_status != MESH_OK)
      fprintf(stderr, "TT probability graph %zu: %s (%s)\n", i, mesh_status_string(compile_status),
              mesh_context_diagnostic(ctx).message);
    assert(compile_status == MESH_OK);
    MeshBlob explanation = {0};
    assert(mesh_plan_explain(ctx, plan, &explanation) == MESH_OK);
    assert((strstr(explanation.data, "fusion=F05") != NULL) == (i == 0));
    mesh_blob_release(ctx, &explanation);
    assert(mesh_plan_run(ctx, plan, prob_args, 2, &expect, 1) == MESH_OK);
    assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0, &expectation_text) == MESH_OK);
    assert(strcmp(expectation_text.data, "3/4") == 0);
    mesh_blob_release(ctx, &expectation_text);
    mesh_value_release(expect);
    mesh_plan_release(plan);
  }
  mesh_graph_release(probability_graph);

  assert(mesh_call(ctx, &normalize, prob_args, 1, NULL, &normal) == MESH_OK);
  const MeshValue *normal_args[] = {normal};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, normal_args, 1, NULL, &scalar) == MESH_OK);
  MeshBlob normal_text = {0};
  assert(mesh_value_export(ctx, scalar, "text/canonical", NULL, 0,
                           &normal_text) == MESH_OK);
  assert(strcmp(normal_text.data, "1") == 0 ||
         strcmp(normal_text.data, "1/1") == 0);
  mesh_blob_release(ctx, &normal_text);
  mesh_value_release(scalar);
  mesh_value_release(normal);
  const int64_t signed_cores[] = {-1, 3, 2, 1}, zero_cores[] = {0, 0, 2, 1};
  MeshTtI64Input signed_weights = {ids, dims, prob_ranks, 2, signed_cores, 4},
                 zero_weights = {ids, dims, prob_ranks, 2, zero_cores, 4};
  MeshValue *bad_weight = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &signed_weights,
                           sizeof signed_weights, &bad_weight) == MESH_OK);
  const MeshValue *bad_args[] = {bad_weight};
  MeshValue *untouched = bad_weight;
  assert(mesh_call(ctx, &normalize, bad_args, 1, NULL, &untouched) ==
             MESH_GUARANTEE &&
         untouched == bad_weight);
  mesh_value_release(bad_weight);
  assert(mesh_value_import(ctx, "function.tt@1", &zero_weights,
                           sizeof zero_weights, &bad_weight) == MESH_OK);
  bad_args[0] = bad_weight;
  untouched = bad_weight;
  assert(mesh_call(ctx, &normalize, bad_args, 1, NULL, &untouched) ==
             MESH_GUARANTEE &&
         untouched == bad_weight);
  mesh_value_release(bad_weight);
  const int64_t rational_obs_values[] = {0, 1};
  MeshTtI64Input rational_obs = {oneid, onedim, onerank, 1, rational_obs_values,
                                 2};
  MeshValue *rq = NULL, *ro = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &rational, sizeof rational,
                           &rq) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &rational_obs,
                           sizeof rational_obs, &ro) == MESH_OK);
  const MeshValue *rational_args[] = {rq, ro};
  expect = NULL;
  assert(mesh_call(ctx, &expectation, rational_args, 2, NULL, &expect) ==
         MESH_OK);
  MeshBlob rat_exp = {0};
  assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0, &rat_exp) ==
         MESH_OK);
  assert(strcmp(rat_exp.data, "2/5") == 0);
  mesh_blob_release(ctx, &rat_exp);
  mesh_value_release(expect);
  mesh_value_release(ro);
  mesh_value_release(rq);
  const int64_t one_weights[] = {1, 3};
  MeshTtI64Input zi = {oneid, onedim, onerank, 1, one_weights, 2};
  const MeshNumberInput q_observable[] = {
      {.numerator = {.sign = 0}},
      {.numerator = {1, 1, &one_limb}, .denominator = {1, 1, &two_limb}}};
  MeshTtInput qi = {MESH_DOMAIN_Q, oneid, onedim, onerank, 1, q_observable, 2};
  MeshValue *ziv = NULL, *qiv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &zi, sizeof zi, &ziv) ==
         MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &qi, sizeof qi, &qiv) ==
         MESH_OK);
  const MeshValue *mixed_args[] = {ziv, qiv};
  expect = NULL;
  assert(mesh_call(ctx, &expectation, mixed_args, 2, NULL, &expect) == MESH_OK);
  MeshBlob mixed_text = {0};
  assert(mesh_value_export(ctx, expect, "text/canonical", NULL, 0,
                           &mixed_text) == MESH_OK);
  assert(strcmp(mixed_text.data, "3/8") == 0);
  mesh_blob_release(ctx, &mixed_text);
  mesh_value_release(expect);
  mesh_value_release(qiv);
  mesh_value_release(ziv);
  const MeshNumberInput interval_weights[] = {{.interval = {1, 1}},
                                              {.interval = {3, 3}}};
  const MeshNumberInput interval_observable[] = {{.interval = {0, 0}},
                                                 {.interval = {1, 1}}};
  MeshTtInput wi = {MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1,
                    interval_weights,     2};
  MeshTtInput oi = {MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1,
                    interval_observable,  2};
  MeshValue *wiv = NULL, *oiv = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &wi, sizeof wi, &wiv) ==
         MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &oi, sizeof oi, &oiv) ==
         MESH_OK);
  const MeshValue *interval_args[] = {wiv, oiv};
  expect = NULL;
  assert(mesh_call(ctx, &expectation, interval_args, 2, &policy, &expect) ==
         MESH_OK);
  assert(mesh_value_get_interval(ctx, expect, &enclosure) == MESH_OK &&
         enclosure.lower <= 0.75 && enclosure.upper >= 0.75);
  mesh_value_release(expect);
  normal = NULL;
  assert(mesh_call(ctx, &normalize, interval_args, 1, &policy, &normal) ==
         MESH_OK);
  const MeshValue *interval_normal_args[] = {normal};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, interval_normal_args, 1, &policy, &scalar) ==
         MESH_OK);
  assert(mesh_value_get_interval(ctx, scalar, &enclosure) == MESH_OK &&
         enclosure.lower <= 1 && enclosure.upper >= 1);
  mesh_value_release(scalar);
  mesh_value_release(normal);
  mesh_value_release(oiv);
  mesh_value_release(wiv);
  const MeshNumberInput ambiguous_weights[] = {{.interval = {0, 1}},
                                               {.interval = {0, 1}}};
  MeshTtInput ambiguous = {MESH_DOMAIN_INTERVAL, oneid, onedim, onerank, 1,
                           ambiguous_weights,    2};
  MeshValue *ambiguous_value = NULL;
  assert(mesh_value_import(ctx, "function.tt@1", &ambiguous, sizeof ambiguous,
                           &ambiguous_value) == MESH_OK);
  const MeshValue *ambiguous_args[] = {ambiguous_value};
  untouched = ambiguous_value;
  assert(mesh_call(ctx, &normalize, ambiguous_args, 1, &policy, &untouched) ==
             MESH_GUARANTEE &&
         untouched == ambiguous_value);
  mesh_value_release(ambiguous_value);
  mesh_value_release(obs);
  mesh_value_release(weight);
  const int64_t matrices[] = {1, 0, 0, 2, 3, 0, 0, 4};
  MeshKroneckerI64Input ki = {ids, ids, dims, dims, 2, 1, matrices, 8};
  MeshValue *kv = NULL, *kt = NULL;
  assert(mesh_value_import(ctx, "linear.kronecker_sum@1", &ki, sizeof ki,
                           &kv) == MESH_OK);
  const MeshValue *ka[] = {kv};
  MeshRequest trace = {"linear.trace", NULL, 0},
              transpose = {"linear.transpose", NULL, 0};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ka, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  const int64_t ones[] = {1, 1, 1, 1};
  MeshCpI64Input onecp = {ids, dims, 2, 1, ones, 4};
  MeshValue *onesv = NULL, *applied = NULL;
  assert(mesh_value_import(ctx, "function.cp@1", &onecp, sizeof onecp,
                           &onesv) == MESH_OK);
  const int64_t diagonal_action[] = {3, 4, 6, 8};
  check_f02(ctx, onesv, kv, onesv, 21, dims, 2, diagonal_action, 4);
  const MeshValue *direct_args[] = {onesv, kv, onesv};
  MeshRequest direct = {"linear.contract_applied", NULL, 0};
  scalar = NULL;
  assert(mesh_call(ctx, &direct, direct_args, 3, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  const MeshValue *apply_args[] = {kv, onesv};
  MeshRequest apply = {"linear.apply", NULL, 0};
  assert(mesh_call(ctx, &apply, apply_args, 2, NULL, &applied) == MESH_OK);
  const MeshValue *applied_arg[] = {applied};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, applied_arg, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  const MeshValue *contract_args[] = {onesv, applied};
  scalar = NULL;
  assert(mesh_call(ctx, &contract, contract_args, 2, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  mesh_value_release(applied);
  mesh_value_release(onesv);
  const MeshValue *compose_args[] = {kv, kv};
  MeshRequest compose = {"linear.compose", NULL, 0};
  MeshValue *composed = NULL;
  assert(mesh_call(ctx, &compose, compose_args, 2, NULL, &composed) == MESH_OK);
  const MeshValue *ca[] = {composed};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ca, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 125);
  mesh_value_release(scalar);
  mesh_value_release(composed);
  MeshRequest tompo = {"convert.mpo", NULL, 0};
  MeshValue *bridge = NULL;
  assert(mesh_call(ctx, &tompo, ka, 1, NULL, &bridge) == MESH_OK);
  const MeshValue *ba[] = {bridge};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ba, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  mesh_value_release(bridge);
  assert(mesh_call(ctx, &transpose, ka, 1, NULL, &kt) == MESH_OK);
  const MeshValue *kta[] = {kt};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, kta, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 21);
  mesh_value_release(scalar);
  mesh_value_release(kt);
  mesh_value_release(kv);
  const uint64_t mranks[] = {1, 1, 1};
  const int64_t identity[] = {1, 0, 0, 1, 1, 0, 0, 1};
  MeshMpoI64Input mpo = {ids, ids, dims, dims, mranks, 2, identity, 8};
  MeshValue *mv = NULL, *mt = NULL, *mc = NULL, *tv = NULL, *av = NULL;
  assert(mesh_value_import(ctx, "linear.mpo@1", &mpo, sizeof mpo, &mv) ==
         MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &tv) ==
         MESH_OK);
  const MeshValue *ma[] = {mv};
  scalar = NULL;
  assert(mesh_call(ctx, &trace, ma, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 4);
  mesh_value_release(scalar);
  assert(mesh_call(ctx, &transpose, ma, 1, NULL, &mt) == MESH_OK);
  mesh_value_release(mt);
  const MeshValue *mmargs[] = {mv, mv};
  assert(mesh_call(ctx, &compose, mmargs, 2, NULL, &mc) == MESH_OK);
  mesh_value_release(mc);
  const int64_t identity_action[] = {2, 3, 5, 7};
  check_f02(ctx, tv, mv, tv, 87, dims, 2, identity_action, 4);
  const MeshValue *mdirect[] = {tv, mv, tv};
  scalar = NULL;
  assert(mesh_call(ctx, &direct, mdirect, 3, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 87);
  mesh_value_release(scalar);
  const MeshValue *margs[] = {mv, tv};
  assert(mesh_call(ctx, &apply, margs, 2, NULL, &av) == MESH_OK);
  const MeshValue *aa[] = {av};
  scalar = NULL;
  assert(mesh_call(ctx, &sum, aa, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 17);
  mesh_value_release(scalar);
  mesh_value_release(av);
  mesh_value_release(tv);
  mesh_value_release(mv);
  const int64_t matrix_one[] = {1, 2, 3, 4}, vec_one[] = {5, 7};
  MeshMpoI64Input one_mpo = {oneid,   oneid, onedim,     onedim,
                             onerank, 1,     matrix_one, 4};
  MeshTtI64Input one_tt = {oneid, onedim, onerank, 1, vec_one, 2};
  assert(mesh_value_import(ctx, "linear.mpo@1", &one_mpo, sizeof one_mpo,
                           &mv) == MESH_OK);
  assert(mesh_value_import(ctx, "function.tt@1", &one_tt, sizeof one_tt, &tv) ==
         MESH_OK);
  const MeshValue *one_ma[] = {mv};
  mt = NULL;
  assert(mesh_call(ctx, &transpose, one_ma, 1, NULL, &mt) == MESH_OK);
  const MeshValue *one_apply[] = {mt, tv};
  av = NULL;
  assert(mesh_call(ctx, &apply, one_apply, 2, NULL, &av) == MESH_OK);
  const MeshValue *one_out[] = {av};
  uint64_t x0[] = {0};
  MeshAttr index0 = {
      .key = "indices", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {x0, 1}};
  MeshRequest evaluate = {"function.evaluate", &index0, 1};
  scalar = NULL;
  assert(mesh_call(ctx, &evaluate, one_out, 1, NULL, &scalar) == MESH_OK);
  assert(mesh_value_get_i64(ctx, scalar, &got) == MESH_OK && got == 26);
  mesh_value_release(scalar);
  mesh_value_release(av);
  mesh_value_release(mt);
  mesh_value_release(tv);
  mesh_value_release(mv);
  assert(mesh_context_destroy(ctx) == MESH_OK);
  /* The lifted integer sum fits the former refusal budget. A smaller
   * allowance must still reject it without publishing a result. */
  for (size_t cap = 10000; cap <= 20000; cap += 10000) {
    config = mesh_config_default();
    config.budget.work_units = cap;
    ctx = NULL;
    v = NULL;
    assert(mesh_context_create(&config, &ctx) == MESH_OK);
    assert(mesh_value_import(ctx, "function.tt@1", &tt, sizeof tt, &v) == MESH_OK);
    const MeshValue *limited_args[] = {v};
    MeshValue *result = v;
    MeshApiStatus status = mesh_call(ctx, &sum, limited_args, 1, NULL, &result);
    if (cap == 10000)
      assert(status == MESH_BUDGET && result == v);
    else {
      assert(status == MESH_OK);
      mesh_value_release(result);
    }
    mesh_value_release(v);
    assert(mesh_context_destroy(ctx) == MESH_OK);
  }
  return 0;
}
