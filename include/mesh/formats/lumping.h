#ifndef MESH_FORMATS_LUMPING_H
#define MESH_FORMATS_LUMPING_H
#include <mesh/formats/process.h>

/** markov.partition@1. Provide an explicit exact S37 chain and one block
 * index per state. Each index in [0, blocks) must occur. Import copies the
 * arrays and validates stochasticity and the partition. Both operations
 * check exact lumpability, including rows of initially unreachable states.
 *
 * distribution.quotient takes no attributes and returns distribution.markov@1
 * with states in block index order. distribution.lump_rewards accepts S37
 * U64_LIST numerators, denominators and optional negative signs (without
 * steps), one entry per original state. It requires equal signed rational
 * rewards within each block and returns a Q vector indexed by block. */
typedef struct {
    MeshMarkovRationalInput chain;
    size_t blocks;
    const size_t *block;
} MeshLumpingInput;
#endif
