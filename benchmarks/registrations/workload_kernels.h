/* Deterministic kernels shared by the native registration experiments. */
#ifndef MESH_BENCHMARK_WORKLOAD_KERNELS_H
#define MESH_BENCHMARK_WORKLOAD_KERNELS_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef WORKLOAD_MEMORY_BYTES
#define WORKLOAD_MEMORY_BYTES (8 * 1024 * 1024)
#endif

enum {
    MEMORY_BYTES = WORKLOAD_MEMORY_BYTES,
    COPY_BYTES = 256 * 1024,
    TERMS = 24,
    DIM = 32
};

enum workload { ARITHMETIC, MEMORY, ALLOCATION, SYMBOLIC, NUMERICAL, WORKLOADS };

struct state {
    uint64_t checksum;
    unsigned char *source, *target;
    size_t offset;
    int32_t left[TERMS], right[TERMS];
    double matrix[DIM][DIM], vector[DIM];
};

_Static_assert(MEMORY_BYTES >= COPY_BYTES && MEMORY_BYTES % COPY_BYTES == 0,
               "memory workload needs whole copy blocks");

static void *(*volatile allocate_block)(size_t) = malloc;
static void (*volatile release_block)(void *) = free;

/* Reset mutable inputs between arms. Each copy overwrites its scratch block
   before reading it, so the memory workload only needs to reset its offset. */
static void reset_inputs(struct state *state)
{
    state->checksum = 1;
    state->offset = 0;
    for (size_t i = 0; i < TERMS; ++i)
        state->left[i] = (int32_t)(i * 3 % 17) - 8;
    for (size_t i = 0; i < DIM; ++i)
        state->vector[i] = (double)(i + 1) / DIM;
}

static void initialize(struct state *state)
{
    reset_inputs(state);
    state->source = malloc(MEMORY_BYTES);
    state->target = malloc(MEMORY_BYTES);
    if (!state->source || !state->target) fail("cannot allocate memory workload");
    for (size_t i = 0; i < MEMORY_BYTES; ++i)
        state->source[i] = (unsigned char)(i ^ (i >> 5) ^ (i >> 18));
    memset(state->target, 0, MEMORY_BYTES);
    for (size_t i = 0; i < TERMS; ++i)
        state->right[i] = (int32_t)(i * 5 % 19) - 9;
    for (size_t i = 0; i < DIM; ++i) {
        for (size_t j = 0; j < DIM; ++j)
            state->matrix[i][j] = (double)((i + 11 * j) % 29 + 1) / (16 * DIM);
    }
}

static void run_work(struct state *state, unsigned workload, unsigned units)
{
    uint64_t result = state->checksum;
    for (unsigned unit = 0; unit < units; ++unit) {
        switch (workload) {
        case ARITHMETIC:
            for (size_t i = 0; i < 4096; ++i)
                result = (result ^ (result >> 17)) * UINT64_C(6364136223846793005) + 1;
            break;
        case MEMORY: {
            unsigned char *target = state->target + state->offset;
            memcpy(target, state->source + state->offset, COPY_BYTES);
            result += target[result % COPY_BYTES];
            state->offset = (state->offset + COPY_BYTES) % MEMORY_BYTES;
            break;
        }
        case ALLOCATION: {
            unsigned char *blocks[64];
            for (size_t i = 0; i < sizeof blocks / sizeof *blocks; ++i) {
                const size_t size = 32 * (1 + (size_t)((i + result) % 64));
                blocks[i] = allocate_block(size);
                if (!blocks[i]) fail("allocation workload ran out of memory");
                volatile unsigned char *block = blocks[i];
                block[0] = (unsigned char)result;
                block[size - 1] = (unsigned char)i;
                result += block[0] ^ block[size - 1];
            }
            for (size_t i = 0; i < sizeof blocks / sizeof *blocks; ++i)
                release_block(blocks[i]);
            break;
        }
        case SYMBOLIC: {
            int32_t product[5 * TERMS] = {0};
            for (size_t i = 0; i < TERMS; ++i)
                for (size_t j = 0; j < TERMS; ++j)
                    product[2 * i + 3 * j] += state->left[i] * state->right[j];
            const size_t term = result % TERMS;
            result += (uint64_t)product[2 * term + 3];
            state->left[term] = (state->left[term] + 16) % 17 - 8;
            break;
        }
        case NUMERICAL: {
            double next[DIM];
            for (size_t iter = 0; iter < 4; ++iter) {
                for (size_t i = 0; i < DIM; ++i) {
                    double sum = 0;
                    for (size_t j = 0; j < DIM; ++j)
                        sum += state->matrix[i][j] * state->vector[j];
                    next[i] = (double)(i + 1) / (2 * DIM) + sum / 2;
                }
                memcpy(state->vector, next, sizeof next);
            }
            result += (uint64_t)(next[result % DIM] * 1000000);
            break;
        }
        }
    }
    state->checksum = result;
}

#endif
