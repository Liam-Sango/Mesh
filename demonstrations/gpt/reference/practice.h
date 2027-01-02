/* Bounded Shakespeare witnesses. No public API or portable file reader. */
#ifndef GPT_PRACTICE_H
#define GPT_PRACTICE_H

#include "tiles.h"
#include "refine.h"

enum { SPECIAL = 9, MAX_MIXED = 3, MIX_WIDTH = 3*K+H, SCENE = 2132, SPLIT = 1068 };
typedef unsigned char Byte;

/* An inference view has no training cursor, gradients or moment arrays. */
typedef struct {
    Layout layout;
    const double *w;
    uint64_t revision;
    const uint64_t *owner;
} View;

typedef struct {
    unsigned epoch, seed, length, batch, split, frozen;
    uint64_t revision;
    Model model;
} Training;

typedef struct {
    unsigned count;
    uint32_t stream;
    Byte bytes[T];
} Prompt;

typedef struct {
    size_t windows, tokens, scores, projections, calls, imports, compiles;
    size_t reserved, oracle_edges, lifts, rebuilds;
} Work;

typedef struct Engine Engine;
typedef struct {
    double loss, logits[V], probabilities[V], attention[SPECIAL][T];
} Reading;

int heads(Family f);
int special(Family f, int b);
int ordinal(int b, int h);
View view(const Training *s);
Engine *engine_new(View v, int length, int replay, int oracle);
void engine_bind(Engine *, View);
void engine_free(Engine *);
Work usage(const Engine *);
void reset_prefix(Engine *);
void append_byte(Engine *, Byte, Byte, int mute, Reading *);
double window(Engine *, const Byte *, int, double *, double, Reading *);
void same_stores(const Engine *, const Engine *, int);
void same_output(const Reading *, const Reading *);
int current(const Engine *, View);
void open_phase(void);
void close_phase(void);
Training *training(Family, unsigned, unsigned, unsigned, unsigned);
int advance(Training *, Engine *, const Byte *, size_t, double *, double *, double *);
void print_work(Engine *);
void feedback(Engine *, Prompt *, Byte, Reading *);
void check_refinement(void);

typedef struct { Byte *data; size_t length; } Image;
Image save_training(const Training *, const Prompt *, const Byte *, size_t);
int load_training(Image, Training *, Prompt *, const Byte *, size_t);
Image export_model(View, const Prompt *);
int load_model(Image, View *, double *, Prompt *);
void read_input(const char *, Byte *, size_t);

void exercise(Family, const Byte *);
int advance_checked(Training *, Engine *, const Byte *, size_t, double *, double *, double *,
                    Engine *oracle, double *other);
void context_case(Family, const Byte *, size_t, unsigned, FILE *);
void restart_case(Family, FILE *);
void controls(Family, const Byte *);
#endif
