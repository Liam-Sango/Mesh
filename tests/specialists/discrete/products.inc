static const uint64_t product_ids[] = {7, 3, UINT64_MAX, 44};
static const uint64_t product_arities[] = {5, 3, 4, 2};
static const size_t product_offsets[] = {0, 4, 6, 9, 11};
static const uint64_t product_values[] = {0, 1, 3, 4, 0, 2, 0, 2, 3, 0, 1};
static const MeshProductSetInput mixed_product = {PRODUCT_AXES, product_ids, product_arities,
                                                   product_offsets, product_values};

static void product_point(size_t flat, uint64_t point[PRODUCT_AXES])
{
    for (size_t i = PRODUCT_AXES; i > 0; --i) {
        point[i - 1] = flat % product_arities[i - 1];
        flat /= product_arities[i - 1];
    }
}

static size_t product_flat(const uint64_t point[PRODUCT_AXES])
{
    size_t flat = 0;
    for (size_t i = 0; i < PRODUCT_AXES; ++i)
        flat = flat * (size_t)product_arities[i] + (size_t)point[i];
    return flat;
}

static bool product_has(const MeshProductSetInput *set, const uint64_t point[PRODUCT_AXES])
{
    for (size_t i = 0; i < PRODUCT_AXES; ++i) {
        bool exists = false;
        for (size_t j = set->offsets[i]; j < set->offsets[i + 1]; ++j)
            exists |= set->values[j] == point[i];
        if (!exists) return false;
    }
    return true;
}

static void check_product_truth_table(MeshContext *ctx, bool routed, MeshValue *value,
                                      const bool expected[PRODUCT_POINTS])
{
    for (size_t i = 0; i < PRODUCT_AXES; ++i) {
        MeshAxisGroup axis;
        assert(mesh_value_axis_group(value, "domain", i, &axis) == MESH_OK);
        assert(axis.id_base == product_ids[i] && axis.arity == product_arities[i] && axis.count == 1);
    }
    int64_t total = 0;
    for (size_t i = 0; i < PRODUCT_POINTS; ++i) {
        uint64_t point[PRODUCT_AXES];
        product_point(i, point);
        const MeshAttr attr = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PRODUCT_AXES}};
        count_i64(ctx, test_discrete_call(ctx, routed, "S13.product.contains.v1", "set.contains", &value, 1, &attr),
                  expected[i]);
        total += expected[i];
    }
    count_i64(ctx, test_discrete_call(ctx, routed, "S13.product.count.v1", "set.count", &value, 1, NULL), total);
}

static void mixed_product_oracles(void)
{
    const size_t right_offsets[] = {0, 3, 5, 7, 8};
    const uint64_t right_values[] = {1, 2, 4, 1, 2, 1, 3, 1}, different_arities[] = {6, 3, 4, 2},
                   reordered_ids[] = {3, 7, UINT64_MAX, 44}, duplicates[] = {7, 7, UINT64_MAX, 44};
    const MeshProductSetInput right = {PRODUCT_AXES, product_ids, product_arities, right_offsets, right_values},
                              wrong_domain = {PRODUCT_AXES, product_ids, different_arities, right_offsets, right_values},
                              wrong_order = {PRODUCT_AXES, reordered_ids, product_arities, right_offsets, right_values},
                              duplicate_labels = {PRODUCT_AXES, duplicates, product_arities, right_offsets, right_values};
    const uint64_t images[] = {4, 1, 4, 2, 1, 1, 3, 2, 3, 1, 0};
    const uint64_t reduced_images[] = {4, 0, 1, 2, 0, UINT64_MAX, UINT64_MAX, UINT64_MAX,
                                      UINT64_MAX, UINT64_MAX, UINT64_MAX};
    /* Images indexed by ambient coordinates for the dense oracle. */
    const uint64_t image_by_coordinate[PRODUCT_AXES][5] = {{4, 1, 0, 4, 2}, {1, 0, 1}, {3, 0, 2, 3}, {1, 0}},
                   reduced_image_by_coordinate[PRODUCT_AXES][5] = {{0, 4, 0, 0, 0}, {0, 0, 1}, {0, 0, 0, 2}, {0, 0}};
    bool intersection[PRODUCT_POINTS] = {0}, mapped[PRODUCT_POINTS] = {0}, reduced[PRODUCT_POINTS] = {0};
    for (size_t i = 0; i < PRODUCT_POINTS; ++i) {
        uint64_t x[PRODUCT_AXES], y[PRODUCT_AXES], z[PRODUCT_AXES];
        product_point(i, x);
        if (!product_has(&mixed_product, x)) continue;
        intersection[i] = product_has(&right, x);
        for (size_t j = 0; j < PRODUCT_AXES; ++j) {
            y[j] = image_by_coordinate[j][x[j]];
            z[j] = reduced_image_by_coordinate[j][x[j]];
        }
        mapped[product_flat(y)] = true;
        if (intersection[i]) reduced[product_flat(z)] = true;
    }
    MeshContext *ctx = NULL;
    assert(mesh_context_create(NULL, &ctx) == MESH_OK);
    MeshValue *left = discrete_import(ctx, "set.product@1", &mixed_product, sizeof mixed_product);
    MeshValue *rhs = discrete_import(ctx, "set.product@1", &right, sizeof right);
    MeshValue *reversed = discrete_import(ctx, "set.product@1", &wrong_order, sizeof wrong_order);
    MeshValue *different = discrete_import(ctx, "set.product@1", &wrong_domain, sizeof wrong_domain);
    discrete_bad_input(ctx, "set.product@1", &duplicate_labels, sizeof duplicate_labels, left, MESH_INVALID);
    uint64_t invalid_values[sizeof product_values / sizeof *product_values];
    memcpy(invalid_values, product_values, sizeof product_values);
    invalid_values[3] = invalid_values[2];
    MeshProductSetInput invalid = mixed_product;
    invalid.values = invalid_values;
    discrete_bad_input(ctx, "set.product@1", &invalid, sizeof invalid, left, MESH_INVALID);
    invalid_values[3] = product_arities[0];
    discrete_bad_input(ctx, "set.product@1", &invalid, sizeof invalid, left, MESH_INVALID);
    const size_t invalid_offsets[] = {0, 4, 3, 9, 11};
    invalid.values = product_values;
    invalid.offsets = invalid_offsets;
    discrete_bad_input(ctx, "set.product@1", &invalid, sizeof invalid, left, MESH_INVALID);

    const MeshAttr mapping = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {images, 11}},
                   padded = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {reduced_images, 11}};
    const MeshRequest intersect_req = {.operation_id = "set.intersect"};
    for (unsigned routed = 0; routed < 2; ++routed) {
        MeshValue *pair[] = {left, rhs};
        MeshValue *common = test_discrete_call(ctx, routed, "S13.product.intersect.v1", "set.intersect", pair, 2, NULL);
        MeshValue *image = test_discrete_call(ctx, routed, "S13.product.map.v1", "set.map_coordinatewise", &left, 1, &mapping);
        MeshValue *small_image = test_discrete_call(ctx, routed, "S13.product.map.v1", "set.map_coordinatewise", &common, 1, &padded);
        check_product_truth_table(ctx, routed, common, intersection);
        check_product_truth_table(ctx, routed, image, mapped);
        check_product_truth_table(ctx, routed, small_image, reduced);
        const MeshValue *domain_args[] = {left, different}, *order_args[] = {left, reversed}, *unary_args[] = {left};
        discrete_reject(ctx, routed ? NULL : "S13.product.intersect.v1", &intersect_req, domain_args, 2, left, MESH_INVALID);
        discrete_reject(ctx, routed ? NULL : "S13.product.intersect.v1", &intersect_req, order_args, 2, left, MESH_INVALID);
        uint64_t illegal_map[sizeof images / sizeof *images];
        memcpy(illegal_map, images, sizeof images);
        illegal_map[10] = product_arities[3];
        const MeshAttr bad_mapping = {.key = "images", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {illegal_map, 11}};
        const MeshRequest map_req = {"set.map_coordinatewise", &bad_mapping, 1};
        discrete_reject(ctx, routed ? NULL : "S13.product.map.v1", &map_req, unary_args, 1, left, MESH_INVALID);
        const uint64_t point[] = {0, 0, 0, 2};
        const MeshAttr point_attr = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PRODUCT_AXES}};
        const MeshRequest contains_req = {"set.contains", &point_attr, 1};
        discrete_reject(ctx, routed ? NULL : "S13.product.contains.v1", &contains_req, unary_args, 1, left, MESH_INVALID);
        mesh_value_release(small_image);
        mesh_value_release(image);
        mesh_value_release(common);
    }
    mesh_value_release(different);
    mesh_value_release(reversed);
    mesh_value_release(rhs);
    mesh_value_release(left);
    assert(mesh_context_destroy(ctx) == MESH_OK);
    puts("registration_oracle S13.product.contains.v1 inputs=0 domain=0 case=mixed-product-membership checks=720");
    puts("registration_oracle S13.product.count.v1 inputs=0 domain=1 case=mixed-product-cardinality checks=6");
    puts("registration_oracle S13.product.intersect.v1 inputs=0,0 domain=0 case=mixed-product-intersection checks=240");
    puts("registration_oracle S13.product.map.v1 inputs=0 domain=0 case=mixed-product-images checks=480");
}

static void control_output_caps(void)
{
    uint64_t ids[CONTROL_AXES], point[CONTROL_AXES] = {0};
    for (size_t i = 0; i < CONTROL_AXES; ++i) ids[i] = 11 + i * 2;
    const uint64_t flip[] = {0, 4}, zero[] = {0, 0};
    const MeshControlXorInput action = {CONTROL_AXES, 0, ids, NULL, flip},
                              identity = {CONTROL_AXES, 0, ids, NULL, zero};
    const MeshAttr query = {.key = "input", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, CONTROL_AXES}};
    for (unsigned mode = 0; mode < 4; ++mode)
        for (size_t limit = sizeof point - 1; limit <= sizeof point; ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = limit;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *map = discrete_import(ctx, "bool.control_xor@1", &action, sizeof action);
            MeshValue *ref = discrete_import(ctx, "bool.control_xor@1", &identity, sizeof identity);
            MeshValue *args[] = {map, ref};
            const bool routed = (mode & 1) != 0, witness = mode >= 2;
            MeshValue *value = NULL;
            if (witness) {
                MeshValue *comparison = test_discrete_call(ctx, routed, "S12.control.compare.v1", "map.compare", args, 2, NULL);
                assert(mesh_tuple_get(ctx, comparison, 2, &value) == MESH_OK);
                mesh_value_release(comparison);
            } else {
                value = test_discrete_call(ctx, routed, "S12.control.evaluate.v1", "map.evaluate", args, 1, &query);
            }
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(before.emitted_bytes == 0);
            MeshBlob blob = {0};
            const MeshApiStatus status = mesh_value_export(ctx, value, "array/row-major-u64", NULL, 0, &blob);
            if (limit == sizeof point) {
                assert(status == MESH_OK && blob.size == sizeof point);
                const uint64_t *bits = blob.data;
                for (size_t j = 0; j < CONTROL_AXES; ++j) {
                    assert(bits[j] <= 1);
                    if (!witness) assert(bits[j] == (j == CONTROL_AXES - 1));
                }
                mesh_blob_release(ctx, &blob);
            } else {
                assert(status == MESH_BUDGET && !blob.data && !blob.size && !blob._owned);
            }
            assert(mesh_context_usage(ctx).emitted_bytes == (limit == sizeof point ? limit : 0));
            assert(mesh_context_usage(ctx).live_bytes == before.live_bytes);
            mesh_value_release(value);
            mesh_value_release(ref);
            mesh_value_release(map);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
}

static void product_output_caps(void)
{
    const uint64_t point[] = {1, 2, 3, 1};
    const MeshAttr query = {.key = "point", .kind = MESH_ATTR_U64_LIST, .as.u64_list = {point, PRODUCT_AXES}};
    for (unsigned routed = 0; routed < 2; ++routed)
        for (size_t limit = 2 * sizeof(int64_t) - 1; limit <= 2 * sizeof(int64_t); ++limit) {
            MeshConfig config = mesh_config_default();
            config.budget.output_bytes = limit;
            MeshContext *ctx = NULL;
            assert(mesh_context_create(&config, &ctx) == MESH_OK);
            MeshValue *set = discrete_import(ctx, "set.product@1", &mixed_product, sizeof mixed_product);
            MeshValue *cardinality = test_discrete_call(ctx, routed, "S13.product.count.v1", "set.count", &set, 1, NULL);
            MeshValue *contains = test_discrete_call(ctx, routed, "S13.product.contains.v1", "set.contains", &set, 1, &query);
            assert(mesh_context_usage(ctx).emitted_bytes == 0);
            count_i64(ctx, cardinality, 4 * 2 * 3 * 2);
            const MeshAccounting before = mesh_context_usage(ctx);
            assert(before.emitted_bytes == sizeof(int64_t));
            int64_t output = -17;
            const MeshApiStatus status = mesh_value_get_i64(ctx, contains, &output);
            if (limit == 2 * sizeof output) {
                assert(status == MESH_OK && output == 1 && mesh_context_usage(ctx).emitted_bytes == limit);
            } else {
                assert(status == MESH_BUDGET && output == -17);
                const MeshAccounting after = mesh_context_usage(ctx);
                assert(after.live_bytes == before.live_bytes && after.emitted_bytes == before.emitted_bytes);
            }
            mesh_value_release(contains);
            mesh_value_release(set);
            assert(mesh_context_destroy(ctx) == MESH_OK);
        }
}
