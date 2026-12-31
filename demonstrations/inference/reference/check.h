#ifndef INFERENCE_CHECK_H
#define INFERENCE_CHECK_H

#include <mesh/formats/inference.h>
#include <stdio.h>
#include <stdlib.h>

/* Bounds of these fixed witnesses only. All inputs live through import. */
enum { AXES = 1024, FACTORS = 1100, ENTRIES = 4608 };
typedef struct {
    MeshInferenceInput input;
    MeshInferenceBag bags[AXES];
    MeshInferenceFactor factors[FACTORS];
    uint64_t labels[AXES];
    size_t arity[AXES], pos[AXES], scope[FACTORS][10];
    MeshNumberInput values[ENTRIES];
    int64_t scores[ENTRIES];
    uint32_t num[ENTRIES], den[ENTRIES];
    size_t used;
} Fixture;

extern Fixture job;
extern MeshContext *ctx;

#define REQUIRE(test) do { if (!(test)) { \
    fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #test); \
    exit(EXIT_FAILURE); \
} } while (0)

void start(size_t n, bool statistics);
size_t factor(size_t owner, size_t rank, const size_t *axes, const uint32_t *num, uint32_t den);
void observe(size_t axis, size_t owner, size_t state);
MeshValue *prepare(size_t max_product);
void cutset(const char *expected);
void graph_sum(const char *expected);
void total(const MeshValue *messages, const char *expected);
void statistic(const MeshValue *messages, const char *mass, const char *weighted,
               const char *posterior);
void score_vector(const MeshValue *messages, const char *const *weighted,
                  const char *const *means);
void marginal(const MeshValue *messages, size_t bag, size_t length, char (*out)[64]);
void fraction(char *out, uint64_t a, uint64_t b);
void feeder_cases(void);
void other_cases(void);
void investigations(void);
void migration_cases(void);
unsigned units(const char *text, unsigned scale);
unsigned mass_units(const MeshValue *messages, unsigned scale);
void recover(unsigned scale, unsigned mass, unsigned weight, size_t winner);

#endif
