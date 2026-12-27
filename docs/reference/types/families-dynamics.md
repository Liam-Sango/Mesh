# mesh/families/dynamics.h

[Types and constants](index.md) · [Public API](../api/index.md)

## MeshDynamicsInput

Bits 0..2 are parity pivots. Each of the free_bits remaining coordinates
joins parity group (index - 3) % 3. A step XORs the pivots so that the
three parity bits move from context s to next[s].

```c
typedef struct {
    uint64_t free_bits;
    uint8_t next[MESH_DYNAMICS_CONTEXTS];
    uint8_t events;
} MeshDynamicsInput;
```

## MeshDynamicsEventCount

The exact count is matching_contexts * 2^free_bits. The lookup count
reports the work performed when constructing the event summary.

```c
typedef struct {
    uint64_t matching_contexts;
    uint64_t free_bits;
    uint64_t transition_lookups;
} MeshDynamicsEventCount;
```
