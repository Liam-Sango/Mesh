#define _POSIX_C_SOURCE 200809L
#include "images.h"
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <openssl/sha.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>

enum { CPU_HEADER = 8, MESH_HEADER = 24, WEIGHT_BYTES = 4 * ROUNDTRIP_WEIGHTS };
static const char cpu_tag[] = "GPTCMB01";
static const char mesh_tag[] = "MGPTIN02";
static const char expected[] =
    "86c4e6aa9db7c042ec79f339dcb96d42b0075e16b8fc2e86bf0ca57e2dc565ed";

typedef struct {
    struct stat info;
    const char *missing_name;
} Path;

static Path identify(const char *path)
{
    Path result = {0};
    if (stat(path, &result.info) == 0) {
        CHECK(S_ISREG(result.info.st_mode));
        return result;
    }
    CHECK(errno == ENOENT);
    /* A dangling link is not a candidate for creation. */
    CHECK(lstat(path, &result.info) == -1 && errno == ENOENT);
    const char *slash = strrchr(path, '/');
    result.missing_name = slash ? slash + 1 : path;
    CHECK(*result.missing_name);
    char *parent = slash && slash != path ? strndup(path, slash - path) :
                                          strdup(slash ? "/" : ".");
    CHECK(parent);
    CHECK(stat(parent, &result.info) == 0 && S_ISDIR(result.info.st_mode));
    free(parent);
    return result;
}

/* Detect shared inodes as well as two names for a destination to be created. */
void separate_files(char **paths, int n)
{
    Path *files = calloc((size_t)n, sizeof *files);
    CHECK(files || n == 0);
    for (int i = 0; i < n; ++i) {
        files[i] = identify(paths[i]);
        for (int j = 0; j < i; ++j) {
            if (files[i].info.st_dev != files[j].info.st_dev ||
                files[i].info.st_ino != files[j].info.st_ino)
                continue;
            const char *a = files[i].missing_name, *b = files[j].missing_name;
            CHECK(a && b && strcmp(a, b));
        }
    }
    free(files);
}

static Byte *read_exact(const char *path, size_t n)
{
    FILE *fp = fopen(path, "rb");
    Byte *data = malloc(n);
    CHECK(data && fp && fread(data, 1, n, fp) == n && fgetc(fp) == EOF && !ferror(fp));
    CHECK(fclose(fp) == 0);
    return data;
}

Byte *corpus(const char *path)
{
    Byte *data = read_exact(path, ROUNDTRIP_CORPUS_SIZE), id[SHA256_DIGEST_LENGTH];
    CHECK(SHA256(data, ROUNDTRIP_CORPUS_SIZE, id) == id);
    char hex[2 * SHA256_DIGEST_LENGTH + 1];
    for (size_t j = 0; j < sizeof id; ++j)
        snprintf(hex + 2 * j, 3, "%02x", (unsigned)id[j]);
    CHECK(!strcmp(hex, expected));
    return data;
}

static void put_word(Byte *p, uint32_t word)
{
    for (int k = 0; k < 4; ++k)
        p[k] = (Byte)(word >> (8 * k));
}

static uint32_t get_word(const Byte *p)
{
    uint32_t word = 0;
    for (int k = 3; k >= 0; --k)
        word = word * 256 + p[k];
    return word;
}

static Layout combined_layout(void)
{
    Layout shape = layout_for(NULL, COMBINED, 16, 2, 0);
    CHECK(shape.count == ROUNDTRIP_WEIGHTS);
    return shape;
}

void write_model(const char *path, const Model *m, int mesh)
{
    CHECK(mesh == 0 || mesh == 1);
    CHECK(m->shape.family == COMBINED && m->shape.n == 16 &&
          m->shape.rank == 2 && m->shape.count == ROUNDTRIP_WEIGHTS);
    size_t header = mesh ? MESH_HEADER : CPU_HEADER;
    size_t body = header + WEIGHT_BYTES;
    size_t length = body + SHA256_DIGEST_LENGTH;
    Byte *bytes = malloc(length);
    CHECK(bytes);
    memcpy(bytes, mesh ? mesh_tag : cpu_tag, CPU_HEADER);
    /* The contents of the short inference header match snapshots.c. */
    if (mesh) {
        put_word(bytes + 8, COMBINED);
        put_word(bytes + 12, ROUNDTRIP_WEIGHTS);
        put_word(bytes + 16, 0);
        put_word(bytes + 20, ROUNDTRIP_SEED);
    }
    for (int i = 0; i < ROUNDTRIP_WEIGHTS; ++i) {
        CHECK(isfinite(m->w[i]) && fabs(m->w[i]) <= FLT_MAX);
        float x = (float)m->w[i];
        CHECK(x == m->w[i]);
        uint32_t bits;
        memcpy(&bits, &x, sizeof bits);
        put_word(bytes + header + 4 * i, bits);
    }
    CHECK(SHA256(bytes, body, bytes + body) == bytes + body);
    FILE *fp = fopen(path, "wb");
    CHECK(fp && fwrite(bytes, 1, length, fp) == length);
    CHECK(fclose(fp) == 0);
    free(bytes);
}

Layout read_weights(const char *path, int mesh, double *weights)
{
    CHECK(mesh == 0 || mesh == 1);
    size_t header = mesh ? MESH_HEADER : CPU_HEADER;
    size_t body = header + WEIGHT_BYTES;
    Byte *bytes = read_exact(path, body + SHA256_DIGEST_LENGTH);
    Byte id[SHA256_DIGEST_LENGTH];
    CHECK(!memcmp(bytes, mesh ? mesh_tag : cpu_tag, CPU_HEADER));
    if (mesh)
        CHECK(get_word(bytes + 8) == COMBINED &&
              get_word(bytes + 12) == ROUNDTRIP_WEIGHTS &&
              get_word(bytes + 16) == 0 && get_word(bytes + 20) == ROUNDTRIP_SEED);
    CHECK(SHA256(bytes, body, id) == id && !memcmp(bytes + body, id, sizeof id));
    for (int i = 0; i < ROUNDTRIP_WEIGHTS; ++i) {
        uint32_t bits = get_word(bytes + header + 4 * i);
        float x;
        memcpy(&x, &bits, sizeof x);
        CHECK(isfinite(x));
        weights[i] = x;
    }
    free(bytes);
    return combined_layout();
}

Model *read_model(const char *path, int mesh)
{
    Model *m = calloc(1, sizeof *m);
    CHECK(m);
    m->shape = read_weights(path, mesh, m->w);
    m->stream = ROUNDTRIP_SEED;
    return m;
}

static struct timespec start;

void report_usage(void)
{
    struct rusage u;
    CHECK(getrusage(RUSAGE_SELF, &u) == 0);
    struct timespec end;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &end) == 0);
    double seconds = end.tv_sec-start.tv_sec + 1e-9*(end.tv_nsec-start.tv_nsec);
    printf("cpu_s=%.4f wall_s=%.4f peak_kib=%ld\n",
           (double)clock()/CLOCKS_PER_SEC, seconds, u.ru_maxrss);
}

void profile(void)
{
    _Static_assert(sizeof(float) == 4 && sizeof(double) == 8 && FLT_RADIX == 2 &&
                   FLT_MANT_DIG == 24 && DBL_MANT_DIG == 53, "binary32/64 required");
    CHECK(clock_gettime(CLOCK_MONOTONIC, &start) == 0);
    CHECK(fegetround() == FE_TONEAREST);
    setvbuf(stdout, NULL, _IOLBF, 0);
}
