#ifndef MESH_TEST_ASSERTIONS_H
#define MESH_TEST_ASSERTIONS_H

/* MSVC Release builds define NDEBUG. Clear it before any test header can
 * include assert.h, without conflicting /D and /U command-line options. */
#ifdef NDEBUG
#undef NDEBUG
#endif

#endif
