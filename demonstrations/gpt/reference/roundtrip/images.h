/* Fixed Combined Shakespeare model images and shared experiment utilities. */
#ifndef GPT_ROUNDTRIP_IMAGES_H
#define GPT_ROUNDTRIP_IMAGES_H

#include "../numeric.h"

enum {
    ROUNDTRIP_WEIGHTS = 499520,
    ROUNDTRIP_CORPUS_SIZE = 1115394,
    ROUNDTRIP_SEED = 17
};

typedef unsigned char Byte;

Layout read_weights(const char *path, int mesh, double *weights);
Model *read_model(const char *path, int mesh);
void write_model(const char *path, const Model *, int mesh);
Byte *corpus(const char *path);
void separate_files(char **paths, int n);
void profile(void);
void report_usage(void);

#endif
