// Only what keys.h needs
#pragma once
#include <stdint.h>
typedef uint32_t Uint32; typedef struct { int v; } SDL_atomic_t; typedef struct SDL_Thread SDL_Thread;
#define SDLCALL
#define SDL_THREAD_PRIORITY_HIGH 1
static inline int SDL_AtomicGet(SDL_atomic_t *a) { return a->v; }
static inline Uint32 SDL_GetTicks(void) { return 0; }
static inline int SDL_SetThreadPriority(int p) { return p; }
