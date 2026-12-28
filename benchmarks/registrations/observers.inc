// source: src/specialists/algebra/expression_module.c

// before: *status = mesh_api_charge(ctx, bytes);
// before: if (*status == MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected(count * width);

// source: src/specialists/algebra/s15_separated_functions.c

// before: s = mesh_api_charge(ctx, n + 1);
// before: if (s != MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected(a->meta.layout[MESH_PRODUCT_AXES] + 1);

// before: s = mesh_api_charge(ctx, count + n + 1);
// before: if (s != MESH_OK)
    if (metered) {
        size_t expected = 1 + n;
        for (size_t row = 0; row < rank; ++row)
            expected += sum;
        mesh_recount_expected(expected);
    }

// before: s = mesh_api_charge(ctx, count + mesh_api_byte_work(n * (2 * sizeof(uint64_t))));
// before: if (s != MESH_OK)
        size_t expected = 0;
        for (size_t row = 0; row < rank; ++row)
            expected += sum;
        mesh_recount_expected(expected + n * (sizeof(uint64_t) / 2));

// source: src/specialists/algebra/s25_univariate.c

// before: if (status == MESH_OK)
// before: status = mesh_api_charge(ctx, input->term_count);
    if (status == MESH_OK && mesh_api_v2(ctx))
        mesh_recount_expected(meta.info.stored_bytes / sizeof(PolyTerm));

// source: src/specialists/algebra/s34_tropical.c

// before: if (v2 && (s = mesh_api_charge(ctx, mesh_api_byte_work(bytes / 2))) != MESH_OK)
// before: goto done;
                if (v2)
                    mesh_recount_expected(n * (sizeof *coords / 4));

// source: src/specialists/algebra/s76_multipoint.c

// before: POLY_TRY(poly_visit(p->ctx, meta->info.terms_upper)); /* release visits */
// before: POLY_TRY(mesh_native_new(p->ctx, meta, meta->info.stored_bytes, value));
        if (mesh_api_v2(p->ctx))
            mesh_recount_expected(meta->info.stored_bytes / sizeof(MeshNum));

// source: src/specialists/algebra/s79_jet.c

// before: s = poly_pass(ctx, bytes, n, 1);
// before: if (s != MESH_OK) {
    if (mesh_api_v2(ctx))
        mesh_recount_expected((sizeof(MeshNum) * n + 3) / 4 + n);

// before: if (s == MESH_OK)
// before: s = poly_pass(ctx, bytes, n, 2);
            if (s == MESH_OK && mesh_api_v2(ctx))
                mesh_recount_expected(n + 2 * ((sizeof(MeshNum) * n + 3) / 4));

// before: s = poly_pass(ctx, bytes, 0, 1);
// before: if (s == MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected(d * (sizeof *alpha / 4));

// before: s = poly_pass(ctx, row_bytes, 0, 1);
// before: if (s == MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected(d * (sizeof *basis / 4));

// before: s = poly_pass(ctx, row_bytes, 1, 1);
// before: if (s == MESH_OK) {
        if (mesh_api_v2(ctx))
            mesh_recount_expected(1 + d * (sizeof *basis / 4));

// before: s = poly_visit(ctx, result.layout[2]); /* destruction visits */
// before: if (s == MESH_OK)
        if (mesh_api_v2(ctx))
            mesh_recount_expected(result.info.stored_bytes / sizeof(MeshNum));

// source: src/specialists/algebra/s84_chebyshev.c

// before: if (s == MESH_OK)
// before: s = mesh_api_charge(ctx, len + 1);
    if (s == MESH_OK && mesh_api_v2(ctx))
        mesh_recount_expected((in[0]->info.stored_bytes + in[1]->info.stored_bytes) /
                              (sizeof(MeshNum) + sizeof(uint64_t)));

// source: src/specialists/algebra/s86_hvp.c

// before: if (status == MESH_OK)
// before: status = mesh_api_charge(ctx, bytes);
    if (status == MESH_OK && mesh_api_v2(ctx))
        mesh_recount_expected(sizeof(MeshNum[4]) * in[0]->meta.info.terms_upper);

// source: src/specialists/algebra/s96_quadrature.c

// before: if (s == MESH_OK)
// before: s = mesh_api_charge(ctx, len + length);
    if (s == MESH_OK && mesh_api_v2(ctx)) {
        const size_t bytes = in[0]->info.stored_bytes + in[1]->info.stored_bytes;
        mesh_recount_expected(bytes / (sizeof(MeshNum) + sizeof(uint64_t)));
    }

// source: src/specialists/algebra/s97_contraction.c

// before: s = mesh_api_charge(ctx, (p.rows + n) * (n + 2) + p.rows * n * n + n * n * n);
// before: if (s == MESH_OK)
    if (mesh_api_v2(ctx)) {
        const size_t entries = in[0]->layout[MESH_VECTOR_LENGTH] + in[1]->layout[MESH_VECTOR_LENGTH];
        mesh_recount_expected(entries + (p.rows + n) * (n * n));
    }

// source: src/specialists/algebra/s98_taylor.c

// before: f.status = mesh_api_charge(ctx, visits);
// before: if (f.status == MESH_OK)
    if (mesh_api_v2(ctx)) {
        const MeshAttr *steps = mesh_native_attr(req, "steps", MESH_ATTR_U64);
        const size_t cells = f.n + 3 + f.m;
        const size_t pass_work = cells * (f.m > 3 ? 128u : 32u);
        mesh_recount_expected(pass_work + pass_work * (size_t)steps->as.u64);
    }

// source: src/specialists/algebra/separated_module.c

// before: s = mesh_api_charge(ctx, n);
// before: if (s != MESH_OK)
        if (mesh_api_v2(ctx))
            mesh_recount_expected(ind->as.u64_list.length);

// source: src/specialists/fields/field_tt.c

// before: *s = visit(ctx, mesh_api_byte_work(bytes));
// before: }
        if (mesh_api_v2(ctx))
            mesh_recount_expected((count * width - 1) / 4 + 1);

// before: *s = visit(ctx, count);
// before: }
        if (mesh_api_v2(ctx))
            mesh_recount_expected(columns * rows);

// before: s = visit(ctx, left);
// before: }
            if (mesh_api_v2(ctx))
                mesh_recount_expected((size_t)tt->ranks[i]);

// before: MeshApiStatus s = visit(ctx, square);
// before: if (s == MESH_OK) {
    if (mesh_api_v2(ctx))
        mesh_recount_expected(rank * rank);

// before: s = visit(ctx, square);
// before: }
// before: if (s != MESH_OK)
// before: return s;
        if (mesh_api_v2(ctx))
            mesh_recount_expected(rank * rank);

// before: s = visit(ctx, square);
// before: }
// before: if (s != MESH_OK)
// before: break;
            if (mesh_api_v2(ctx))
                mesh_recount_expected(rank * rank);

// before: MeshApiStatus s = visit(ctx, meta->layout[MESH_TRAIN_CELLS]);
// before: if (s == MESH_OK) {
    const size_t axes = meta->layout[MESH_TRAIN_AXES];
    size_t entries = 0;
    if (mesh_api_v2(ctx)) {
        for (size_t i = 0; i < axes; ++i)
            entries += (size_t)(ranks[i] * dims[i] * ranks[i + 1]);
        mesh_recount_expected(axes ? entries : 1);
    }

// before: s = visit(ctx, 2 * (3 * meta->layout[MESH_TRAIN_AXES] + 1));
// before: }
        if (mesh_api_v2(ctx))
            mesh_recount_expected(6 * axes + 2);

// source: src/specialists/fields/field_wrapper.c

// before: s = visit(c, x->component_count);
// before: }
        if (mesh_api_v2(c))
            mesh_recount_expected((m.info.stored_bytes - sizeof(Field)) / sizeof(Component));

// source: src/specialists/fields/grid_module.c

// before: *status = mesh_api_charge(ctx, bytes);
// before: if (*status == MESH_OK)
    mesh_recount_expected(count * width);

// before: MeshApiStatus status = mesh_api_charge(ctx, work);
// before: MeshMetadata meta = mesh_api_metadata(kind, sizeof(Kernel), n, n);
    /* A visit for each axis and two visits for each unordered pair. */
    mesh_recount_expected(n + n * (n - 1));

// source: src/specialists/fields/s42_piecewise.c

// before: s = mesh_api_charge(c, x->cell_count + 1);
// before: MeshValue *v = NULL;
    mesh_recount_expected(1 + m.layout[PW_CELLS]);

// source: src/specialists/fields/s49_field_extraction.c

// before: s = visit(c, count);
// before: }
// before: if (s == MESH_OK && factorbytes) {
        if (mesh_api_v2(c))
            mesh_recount_expected(rank * sum);

// before: s = visit(c, mesh_api_byte_work(factorbytes));
// before: if (s != MESH_OK) {
            if (mesh_api_v2(c))
                mesh_recount_expected((rank * sum * sizeof(MeshNum) - 1) / 4 + 1);

// before: s = visit(c, mesh_api_byte_work(axisbytes));
// before: }
        if (mesh_api_v2(c))
            mesh_recount_expected((n - k) * (2 * sizeof(uint64_t) / 4));

// before: s = visit(c, count);
// before: }
// before: if (s == MESH_OK)
        if (mesh_api_v2(c))
            mesh_recount_expected(rank * sum);

// before: s = visit(c, rank);
// before: if (s == MESH_OK)
        if (mesh_api_v2(c))
            mesh_recount_expected(im[0]->layout[MESH_PRODUCT_TERMS]);

// before: s = visit(c, mesh_api_byte_work(sb));
// before: if (s != MESH_OK) {
            if (mesh_api_v2(c))
                mesh_recount_expected((rank * sizeof(MeshNum) - 1) / 4 + 1);

// source: src/specialists/fields/s80_haar.c

// before: s = dense_visit(ctx, m->info.terms_upper);
// before: if (s == MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected((m->info.stored_bytes - sizeof(Haar)) / sizeof(Coefficient));

// before: const MeshApiStatus s = dense_visit(ctx, lo < count);
// before: if (s == MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected(lo == count ? 0 : 1);

// before: s = dense_visit(ctx, n);
// before: if (s != MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected((*out)->meta.info.stored_bytes / (sizeof(uint64_t) + sizeof(MeshNum)));

// before: s = dense_visit(ctx, retained);
// before: }
        if (mesh_api_v2(ctx))
            mesh_recount_expected((meta.info.stored_bytes - sizeof(Haar)) / sizeof(Coefficient));

// before: s = dense_visit(ctx, 2 * result->meta.info.terms_upper);
// before: if (s != MESH_OK) {
        if (mesh_api_v2(ctx))
            mesh_recount_expected(2 * ((result->meta.info.stored_bytes - sizeof(Haar)) / sizeof(Coefficient)));

// source: src/specialists/fields/s99_support.c

// before: s = mesh_api_charge(ctx, n + d);
// before: if (s == MESH_OK && right)
    mesh_recount_expected(right ? 2 * (in[last]->info.terms_upper - 1) :
                         inputs[last - 1]->meta.info.terms_upper +
                         inputs[last]->meta.info.terms_upper);

// source: src/specialists/linear/s18_tensor_train.c

// before: MeshApiStatus status = mesh_api_charge(ctx, count);
// before: if (status != MESH_OK)
    const size_t header_bytes = (const unsigned char *)entries -
                                (const unsigned char *)value->data.native.payload;
    mesh_recount_expected((value->data.native.bytes - header_bytes) / sizeof *entries);

// before: s = tensor_step(ctx, used);
// before: if (s != MESH_OK)
        if (metered) {
            size_t slots = 0;
            for (size_t i = 0; i < mesh_tensor_ranks(v)[k]; ++i)
                slots += (size_t)mesh_tensor_ranks(w)[k];
            mesh_recount_expected(slots);
        }

// before: s = tensor_step(ctx, count + mesh_api_byte_work((n * 3 + 1) * sizeof(uint64_t)));
// before: if (s != MESH_OK)
    if (metered) {
        size_t slots = 0;
        for (size_t k = 0; k < n; ++k)
            slots += mesh_tensor_dims(v)[k] * mesh_tensor_ranks(v)[k] * mesh_tensor_ranks(v)[k + 1];
        const size_t words = 1 + n + n + n;
        mesh_recount_expected((n ? slots : 1) + words * (sizeof(uint64_t) / 4));
    }

// source: src/specialists/linear/s19_matrix_product.c

// before: s = tensor_step(ctx, used);
// before: if (s != MESH_OK)
        if (metered) {
            size_t slots = 0;
            for (size_t i = 0; i < mesh_tensor_ranks(u)[k]; ++i)
                for (size_t j = 0; j < mesh_tensor_mpo_ranks(op)[k]; ++j)
                    slots += (size_t)mesh_tensor_ranks(v)[k];
            mesh_recount_expected(slots);
        }

// source: src/specialists/linear/s22_banded.c

// before: s = mesh_api_charge(ctx, mesh_api_byte_work(bytes) + n);
// before: if (s != MESH_OK) {
            mesh_recount_expected(meta.layout[MESH_VECTOR_LENGTH] + bytes / 4 + (bytes % 4 != 0));

// source: src/specialists/linear/s73_sylvester.c

// before: if (s == MESH_OK)
// before: s = mesh_api_charge(ctx, meta.info.terms_upper);
    if (s == MESH_OK) {
        const size_t a = meta.kind == MESH_KIND_SYLVESTER ? meta.layout[0] : in[0]->layout[0];
        mesh_recount_expected(meta.kind == MESH_KIND_SYLVESTER
                                  ? a * (a + a + a + 1) : a * in[1]->layout[0]);
    }

// source: src/specialists/linear/s75_laplacian.c

// before: s = mesh_api_charge(ctx, (n + 1) * 64);
// before: if (s == MESH_OK)
    mesh_recount_expected(net->factor->meta.layout[PATTERN_N] * 64 + 64);

// source: src/specialists/linear/s81_rounding.c

// before: if (s == MESH_OK)
// before: s = mesh_api_charge(ctx, ws.charge);
        if (s == MESH_OK) {
            /* The proposal reserves one maximum-rank workspace for every core. */
            const size_t ceiling = in->meta.info.rank_upper;
            size_t envelopes = 0;
            for (size_t k = 0; k < a.axis_count; ++k) {
                const size_t core = (size_t)a.ranks[k] * a.arities[k] * a.ranks[k + 1];
                envelopes += ceiling * (core + ceiling * ceiling);
            }
            mesh_recount_expected(envelopes * 4096);
        }

// source: src/specialists/linear/s82_hmatrix.c

// before: s = mesh_api_charge(ctx, 16 * (apply ? a->meta.info.terms_upper : meta.info.terms_upper));
// before: if (s != MESH_OK)
    size_t coefficient_bytes;
    if (apply)
        coefficient_bytes = a->data.native.bytes - a->meta.layout[STEPS] * sizeof(Step);
    else
        coefficient_bytes = meta.info.stored_bytes - meta.layout[STEPS] * sizeof(Step);
    mesh_recount_expected((coefficient_bytes / sizeof(MeshNum)) * 16);

// source: src/specialists/linear/s83_projection.c

// before: if (s == MESH_OK)
// before: s = dense_visit(ctx, length);
        if (s == MESH_OK && mesh_api_v2(ctx))
            mesh_recount_expected(result->meta.layout[MESH_VECTOR_LENGTH]);

// before: s = dense_visit(ctx, mesh_api_byte_work(r * sizeof *column));
// before: if (s == MESH_OK)
        if (mesh_api_v2(ctx)) {
            const size_t bytes = sizeof *column * (in[0]->layout[MESH_VECTOR_LENGTH] / n);
            mesh_recount_expected(bytes / 4 + (bytes % 4 != 0));
        }

// before: s = dense_visit(ctx, 1 + r);
// before: if (s != MESH_OK)
        if (mesh_api_v2(ctx))
            mesh_recount_expected(in[0]->layout[MESH_VECTOR_LENGTH] / n + 1);

// before: if (s == MESH_OK && projected)
// before: s = dense_visit(ctx, 2 * length);
    if (s == MESH_OK && projected && mesh_api_v2(ctx))
        mesh_recount_expected(n * m + n * m);

// source: src/specialists/linear/s85_reduced.c

// before: if (s == MESH_OK)
// before: s = mesh_api_charge(ctx, traversal);
    if (s == MESH_OK) {
        size_t expected;
        if (meta.kind == MESH_KIND_REDUCED) {
            const size_t r = in[1]->meta.layout[MESH_MATRIX_COLUMNS];
            const size_t stored = meta.info.stored_bytes / sizeof(MeshNum);
            const size_t a = in[0]->meta.layout[MESH_CSR_NNZ];
            const size_t v = in[1]->meta.layout[MESH_CSR_NNZ];
            const size_t w = in[2]->meta.layout[MESH_CSR_NNZ];
            expected = 32 * (stored + r * (a + v + w + w));
        } else {
            const size_t n = in[1]->meta.layout[MESH_VECTOR_LENGTH];
            const size_t r = in[2]->meta.layout[MESH_VECTOR_LENGTH];
            const size_t steps = (size_t)mesh_native_attr(req, "steps", MESH_ATTR_U64)->as.u64;
            const size_t lifts = meta.kind == MESH_KIND_NUM_Q ? steps + 1
                                : !strcmp(route->operation_id, "reduced.lift");
            const size_t passes = n + r * (1 + steps * r + lifts * n);
            expected = 32 * passes + r * sizeof(MeshNum) + r * sizeof(MeshNum);
        }
        mesh_recount_expected(expected);
    }

// source: src/specialists/linear/s88_quadratic.c

// before: s = mesh_api_charge(ctx, in[0]->layout[MESH_VECTOR_LENGTH] + n + m);
// before: if (s == MESH_OK)
    mesh_recount_expected(n * (n + 1) + (m ? m * (n + 2) : 0) + n);

// source: src/specialists/linear/s89_lp.c

// before: MeshApiStatus status = dense_visit(ctx, d * BASIS_COUNT_STEP_WORK);
// before: if (status != MESH_OK)
    if (mesh_api_v2(ctx)) {
        const size_t binomial_update = 12;
        const size_t euclid_iteration = 3;
        mesh_recount_expected(d * (binomial_update + euclid_iteration * 2 * sizeof(size_t) * CHAR_BIT));
    }

// before: MeshApiStatus s = mesh_api_charge(ctx, plan->steps);
// before: if (s == MESH_OK)
    const size_t data_cells = problem->meta.layout[MESH_VECTOR_LENGTH];
    size_t expected;
    if (data_cells == 2 * d) {
        expected = 6 * data_cells;
    } else {
        const size_t general = (data_cells - 2 * d) / (d + 1);
        const size_t rows = general + d + d;
        size_t combinations = 1;
        for (size_t i = 1; i <= d; ++i) {
            const size_t divisor = (size_t)mesh_num_gcd_u64(combinations, i);
            combinations = (combinations / divisor) * ((rows - d + i) / (i / divisor));
        }
        const size_t augmented = d * (d + 1);
        const size_t per_basis = 2 * (rows * (d + 1) + augmented * (d + 1) + d + d + 2);
        expected = data_cells + combinations * per_basis;
    }
    mesh_recount_expected(expected);

// source: src/specialists/linear/s90_proximal.c

// before: s = mesh_api_charge(ctx, length + cells);
// before: if (s == MESH_OK)
    mesh_recount_expected(2 * (length / 2) + STRIDE * (cells / STRIDE));

// source: src/specialists/linear/structured_numeric_module.c

// before: s = mesh_api_v2(ctx) ? mesh_api_charge(ctx, n) : MESH_OK;
// before: if (s != MESH_OK)
            if (mesh_api_v2(ctx)) {
                size_t swaps = 0;
                for (size_t j = 0; j < n; ++j)
                    ++swaps;
                mesh_recount_expected(swaps);
            }

// source: src/specialists/linear/tensor_module.c

// before: s = tensor_step(ctx, n);
// before: if (s != MESH_OK)
    if (mesh_api_v2(ctx))
        mesh_recount_expected(*selection_bytes / sizeof **selection);

// before: s = tensor_step(ctx, left);
// before: if (s != MESH_OK)
        if (mesh_api_v2(ctx))
            mesh_recount_expected(mesh_tensor_ranks(v)[k]);

// source: include/internal/specialists/algebra/dense_poly.h

// before: const MeshApiStatus status = poly_pass(p->ctx, bytes, count, 1);
// before: if (status != MESH_OK) {
        if (mesh_api_v2(p->ctx))
            mesh_recount_expected((bytes + 3) / 4 + bytes / sizeof(MeshNum));

// before: POLY_TRY(poly_visit(p->ctx, n));
// before: poly_clear(p, cells, n);
    if (mesh_api_v2(p->ctx)) {
        size_t visits = 0;
        for (size_t remaining = n; remaining != 0; --remaining)
            ++visits;
        mesh_recount_expected(visits);
    }

// before: POLY_TRY(poly_visit(p->ctx, meta->layout[MESH_VECTOR_LENGTH]));
// before: for (size_t i = 0; i < meta->layout[MESH_VECTOR_LENGTH]; ++i)
    if (mesh_api_v2(p->ctx))
        mesh_recount_expected(meta->info.stored_bytes / (sizeof(MeshNum) + sizeof(uint64_t)));

// source: include/internal/specialists/linear/tensor_work.h

// before: if (mesh_api_v2(ctx))
// before: status = count <= SIZE_MAX - clear_work
    if (mesh_api_v2(ctx) && count <= SIZE_MAX - clear_work)
        mesh_recount_expected(bytes / sizeof(MeshNum) + bytes / 4 + (bytes % 4 != 0));
