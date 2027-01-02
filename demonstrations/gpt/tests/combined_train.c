/* Compare batched training with the original token-wise Combined engine. */
#include "../reference/practice.h"
#include "../reference/roundtrip/train.h"

static double max_difference(const double *a, const double *b, size_t count)
{
    double worst = 0;
    for (size_t i = 0; i < count; ++i) {
        CHECK(isfinite(a[i]) && isfinite(b[i]));
        worst = fmax(worst, fabs(a[i] - b[i]));
    }
    return worst;
}

static void compare(const char *source, const Model *initial, const Byte *text, int n)
{
    Model *batched = malloc(sizeof *batched), *scalar = malloc(sizeof *scalar);
    Tape *tape = calloc(1, sizeof *tape);
    double *g = calloc(ROUNDTRIP_WEIGHTS, sizeof *g);
    double *reference = calloc(ROUNDTRIP_WEIGHTS, sizeof *reference);
    CHECK(batched && scalar && tape && g && reference);
    *batched = *initial;
    *scalar = *initial;
    double batch_loss = combined_forward(batched, tape, text, n);

    double logits = 0, probabilities = 0, attention = 0;
    Engine *engine = engine_new((View){scalar->shape, scalar->w, 0, NULL}, n, 0, 0);
    Reading read;
    for (int t = 0; t < n; ++t) {
        append_byte(engine, text[t], text[t + 1], -1, &read);
        logits = fmax(logits, max_difference(tape->scores + t * V, read.logits, V));
        probabilities = fmax(probabilities,
                             max_difference(tape->probs + t * V, read.probabilities, V));
        for (int b = 0; b < L; ++b)
            for (int h = 0; h < special(COMBINED, b); ++h)
                attention = fmax(attention, max_difference(tape->block[b].p[h] + t * n,
                                     read.attention[ordinal(b, h)], (size_t)t + 1));
    }
    double scalar_loss = window(engine, text, n, reference, 1.0 / n, &read);
    engine_free(engine);

    combined_reverse(batched, tape, text, n, g);
    double gradient = max_difference(g, reference, ROUNDTRIP_WEIGHTS);
    double batch_norm = step(batched, g), scalar_norm = step(scalar, reference);
    double weight = max_difference(batched->w, scalar->w, ROUNDTRIP_WEIGHTS);
    double first = max_difference(batched->m, scalar->m, ROUNDTRIP_WEIGHTS);
    double second = max_difference(batched->v, scalar->v, ROUNDTRIP_WEIGHTS);
    double loss = fabs(batch_loss - scalar_loss), norm_error = fabs(batch_norm - scalar_norm);
    printf("%s window=%d coordinates=%d loss=%.3g logits=%.3g probabilities=%.3g "
           "attention=%.3g gradient=%.3g gradient_norm=%.3g weights=%.3g "
           "first_moment=%.3g second_moment=%.3g\n",
           source, n, ROUNDTRIP_WEIGHTS, loss, logits, probabilities, attention,
           gradient, norm_error, weight, first, second);
    /* Allow for BLAS summation order and any adjacent binary32 stores.
     * The first Adam update can amplify differences near a zero gradient. */
    CHECK(loss <= 1e-7 && logits <= 1e-6 && probabilities <= 1e-7 && attention <= 1e-7);
    CHECK(gradient <= 1e-7 && norm_error <= 1e-7);
    CHECK(weight <= 2e-6 && first <= 1e-8 && second <= 1e-9);
    CHECK(batched->step == scalar->step && scalar->step == initial->step + 1);
    free(reference);
    free(g);
    release_tape(tape);
    free(scalar);
    free(batched);
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    profile();
    Byte *text = corpus(argv[2]);
    Model *model = malloc(sizeof *model);
    CHECK(model);
    initialize(model, COMBINED, 16, 2, ROUNDTRIP_SEED);
    start_meter();
    tiles_register();
    meter.registration = mesh_context_usage(meter.ctx).live_bytes - meter.baseline;
    memset(refine_counts, 0, sizeof refine_counts);
    compare("seed17", model, text, 4);
    compare("seed17", model, text, T);
    free(model);
    model = read_model(argv[1], 0);
    compare("checkpoint", model, text, 4);
    compare("checkpoint", model, text, T);
    for (size_t i = 0; i < sizeof refine_counts / sizeof refine_counts[0]; ++i)
        CHECK(!refine_counts[i].refused);
    stop_meter();
    free(model);
    free(text);
    return 0;
}
