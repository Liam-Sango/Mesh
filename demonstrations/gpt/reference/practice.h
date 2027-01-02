/* Bounded Shakespeare witnesses. No public API or portable file reader. */
#ifndef GPT_PRACTICE_H
#define GPT_PRACTICE_H

#include "tiles.h"
#include "refine.h"

#include "session.h"

void open_phase(void);
void close_phase(void);
Training *training(Family, unsigned, unsigned, unsigned, unsigned);
int advance(Training *, Engine *, const Byte *, size_t, double *, double *, double *);
void print_work(Engine *);
void check_refinement(void);

void exercise(Family, const Byte *);
int advance_checked(Training *, Engine *, const Byte *, size_t, double *, double *, double *,
                    Engine *oracle, double *other);
void context_case(Family, const Byte *, size_t, unsigned, FILE *);
void restart_case(Family, FILE *);
void controls(Family, const Byte *);
#endif
