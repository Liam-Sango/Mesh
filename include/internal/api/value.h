#ifndef MESH_INTERNAL_API_VALUE_H
#define MESH_INTERNAL_API_VALUE_H

/* The kind chooses the active storage member. Only the final reference releases owned children or
 * payload storage and drops the context handle count. Never copy a value by assignment. */

#include "api/context.h"
#include "api/metadata.h"

typedef struct {
    int64_t coefficient;
    uint64_t exponent;
} MeshCountTerm;

struct MeshValue {
    MeshContext *context;
    size_t references;
    MeshMetadata meta;
    union {
        MeshCode *code;
        int64_t integer;
        struct { void *payload; size_t bytes; } native;
        MeshInterval interval;
        struct { size_t count; MeshCountTerm terms[2]; } count;
        struct { size_t count; MeshValue *items[3]; } tuple;
    } data;
};

MeshApiStatus mesh_api_new_value(MeshContext *ctx, const MeshMetadata *meta, MeshValue **out);

#endif
