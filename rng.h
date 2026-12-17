#ifndef RNG_H
#define RNG_H

#include <stdint.h>

/*
 * Tiny self-contained xorshift32 generator. Level generation and enemy
 * behaviour use this instead of raylib's GetRandomValue() so a given seed
 * always produces the same level, on any platform, with or without a window.
 */

static inline uint32_t Rng_Seed(uint32_t seed)
{
    uint32_t z = seed + 0x9E3779B9u;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    z ^= z >> 16;
    return z != 0u ? z : 1u;   /* xorshift state must never be zero */
}

static inline uint32_t Rng_Next(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

/* Inclusive integer range [lo, hi]. */
static inline int Rng_Range(uint32_t *state, int lo, int hi)
{
    return lo + (int)(Rng_Next(state) % (uint32_t)(hi - lo + 1));
}

/* Float in [lo, hi). */
static inline float Rng_Float(uint32_t *state, float lo, float hi)
{
    const float t = (float)(Rng_Next(state) >> 8) * (1.0f / 16777216.0f);
    return lo + t * (hi - lo);
}

#endif
