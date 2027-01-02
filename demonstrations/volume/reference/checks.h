#ifndef VOLUME_CHECKS_H
#define VOLUME_CHECKS_H

#include "cases.h"
#include <mesh/adapters/fields.h>

/* Shared public-API checks. A successful call transfers one handle to
 * the caller. Release it even on a subsequent metadata mismatch. */
typedef struct {
    MeshContext *ctx;
    MeshPolicy policy;
    MeshDomain domain;
    size_t checks;
    size_t energy_checks;
} Trial;

extern const uint64_t ids[3];
MeshNumberInput number(int v, unsigned d);
bool ok(Trial *t, MeshApiStatus s, const char *name);
bool metadata(Trial *t, const MeshValue *v, const char *format);
bool call(Trial *t, const char *pin, MeshRequest req, const MeshValue *a,
          const MeshValue *b, const char *format, MeshValue **out);
bool apply_kernel(Trial *t, const Case *c, const MeshGridKernelAxis axes[3],
                  const MeshValue *input, bool initial, MeshValue **out);
bool filter(Trial *t, const Case *c, Filter op, const MeshValue *input,
            bool initial, MeshValue **out);
bool exact_energy(const Case *c);
bool physical_case(bool periodic);

#endif
