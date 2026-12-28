#include "capacity.h"
#include <stdio.h>

/* The development driver runs serially. Only the extra fixed-budget pass
   redirects the work probe. The ordinary calibration remains unchanged. */
static size_t work_cap, byte_cap;
static bool probing;

void bench_capacity_configure(size_t work, size_t bytes)
{
    work_cap = work;
    byte_cap = bytes;
}

bool bench_fixed_limits(size_t *work, size_t *bytes)
{
    if (!work_cap) return false;
    *work = work_cap;
    *bytes = byte_cap;
    probing = true;
    return true;
}

/* Preserve raw context observations without attributing a failed setup
   to either path by its ordinal. A refusal can precede context creation. */
MeshApiStatus bench_destroy(MeshContext *ctx)
{
    if (probing && ctx) {
        MeshAccounting usage = mesh_context_usage(ctx);
        printf("context work=%zu peak=%zu emitted=%zu\n", usage.charged_work,
               usage.peak_bytes, usage.emitted_bytes);
    }
    return mesh_context_destroy(ctx);
}

void bench_finish_probe(void)
{
    probing = false;
}
