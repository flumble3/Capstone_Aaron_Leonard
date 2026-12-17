#ifndef EFFECTS_H
#define EFFECTS_H

#include <stdbool.h>
#include <stdint.h>
#include "raylib.h"

#define MAX_PARTICLES 160

typedef struct Particle
{
    bool active;
    Vector2 pos;
    Vector2 vel;
    float life;       /* seconds left */
    float maxLife;
    float size;       /* starting edge length in px */
    Color color;
} Particle;

/* Fixed-size pool: no allocation during gameplay. */
typedef struct EffectPool
{
    Particle items[MAX_PARTICLES];
    uint32_t rng;     /* cosmetic randomness, independent of gameplay RNG */
} EffectPool;

void Effects_Clear(EffectPool *pool);

/* Sprays `count` square particles outward from `pos` (extras are dropped if full). */
void Effects_Burst(EffectPool *pool, Vector2 pos, int count, Color color,
                   float speed);

void Effects_Update(EffectPool *pool, float dt);
void Effects_Draw(const EffectPool *pool);

#endif
