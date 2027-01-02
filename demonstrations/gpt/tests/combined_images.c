/* Exercise the actual Combined snapshot exporter and loader against file I/O. */
#include "../reference/practice.h"
#include "../reference/roundtrip/images.h"

static void generate(const char *path)
{
    Model *model = calloc(1, sizeof *model);
    CHECK(model);
    initialize(model, COMBINED, 16, 2, ROUNDTRIP_SEED);
    write_model(path, model, 0);
    free(model);
}

static void compare(const char *cpu, const char *mesh)
{
    Model *model = read_model(cpu, 0);
    Prompt prompt = {.stream = ROUNDTRIP_SEED};
    Image expected = export_model((View){model->shape, model->w, 0, NULL}, &prompt);
    Image actual = {malloc(expected.length), expected.length};
    FILE *file = fopen(mesh, "rb");
    CHECK(actual.data && file && fread(actual.data, 1, actual.length, file) == actual.length);
    CHECK(fgetc(file) == EOF && !ferror(file));
    CHECK(fclose(file) == 0);
    CHECK(!memcmp(actual.data, expected.data, expected.length));

    View loaded;
    double *weights = malloc(ROUNDTRIP_WEIGHTS * sizeof *weights);
    CHECK(weights && load_model(actual, &loaded, weights, &prompt));
    CHECK(prompt.count == 0 && prompt.stream == ROUNDTRIP_SEED);
    CHECK(loaded.layout.family == COMBINED && loaded.layout.n == 16 &&
          loaded.layout.rank == 2 && loaded.layout.count == ROUNDTRIP_WEIGHTS);
    CHECK(!memcmp(model->w, weights, ROUNDTRIP_WEIGHTS * sizeof *weights));

    free(weights);
    free(actual.data);
    free(expected.data);
    free(model);
}

int main(int argc, char **argv)
{
    profile();
    if (argc == 3 && !strcmp(argv[1], "generate"))
        generate(argv[2]);
    else {
        CHECK(argc == 4 && !strcmp(argv[1], "compare"));
        compare(argv[2], argv[3]);
    }
    return 0;
}
