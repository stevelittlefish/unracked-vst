// Memory arena: one block from the system, handed out by bumping a pointer.
// Everything a plugin needs is allocated from it when the plugin is created
// or activated, never on the audio thread.

#pragma once

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct mb_arena {
    unsigned char* base;
    size_t size;
    size_t used;
};

// Returns false if the system allocation fails.
inline bool mb_arena_init(mb_arena* a, size_t size)
{
    a->base = (unsigned char*)malloc(size);
    a->size = a->base ? size : 0;
    a->used = 0;
    return a->base != NULL;
}

inline void mb_arena_free(mb_arena* a)
{
    free(a->base);
    a->base = NULL;
    a->size = a->used = 0;
}

// Zeroed, 64-byte aligned. Returns NULL when the arena is full.
inline void* mb_arena_alloc(mb_arena* a, size_t size)
{
    size_t start = (a->used + 63) & ~(size_t)63;
    if (start + size > a->size)
        return NULL;
    a->used = start + size;
    memset(a->base + start, 0, size);
    return a->base + start;
}

#define MB_ARENA_NEW(a, type, count) \
    ((type*)mb_arena_alloc((a), sizeof(type) * (size_t)(count)))
