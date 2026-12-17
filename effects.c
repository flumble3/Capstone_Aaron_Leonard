#include "effects.h"
#include "rng.h"

#include <string.h>

#define PARTICLE_GRAVITY 700.0f

void Effects_Clear(EffectPool *pool)
{
    memset(pool, 0, sizeof(*pool));
    pool->rng = Rng_Seed(12345u);
}

void Effects_Burst(EffectPool *pool, Vector2 pos, int count, Color color,
                   float speed)
{
    int spawned = 0;

    for (int i = 0; i < MAX_PARTICLES && spawned < count; ++i)
    {
        Particle *p = &pool->items[i];
        if (p->active)
        {
            continue;
        }

        const float vx = Rng_Float(&pool->rng, -1.0f, 1.0f);
        const float vy = Rng_Float(&pool->rng, -1.0f, 0.2f);   /* bias upward */

        p->active = true;
        p->pos = pos;
        p->vel = (Vector2){ vx * speed, vy * speed };
        p->maxLife = Rng_Float(&pool->rng, 0.30f, 0.60f);
        p->life = p->maxLife;
        p->size = Rng_Float(&pool->rng, 3.0f, 7.0f);
        p->color = color;
        spawned++;
    }
}

void Effects_Update(EffectPool *pool, float dt)
{
    for (int i = 0; i < MAX_PARTICLES; ++i)
    {
        Particle *p = &pool->items[i];
        if (!p->active)
        {
            continue;
        }

        p->life -= dt;
        if (p->life <= 0.0f)
        {
            p->active = false;
            continue;
        }

        p->vel.y += PARTICLE_GRAVITY * dt;
        p->pos.x += p->vel.x * dt;
        p->pos.y += p->vel.y * dt;
    }
}

void Effects_Draw(const EffectPool *pool)
{
    for (int i = 0; i < MAX_PARTICLES; ++i)
    {
        const Particle *p = &pool->items[i];
        if (!p->active)
        {
            continue;
        }

        const float t = p->life / p->maxLife;           /* 1 -> 0 */
        const float s = p->size * (0.4f + 0.6f * t);
        Color c = p->color;
        c.a = (unsigned char)(255.0f * t);

        DrawRectangleV((Vector2){ p->pos.x - s * 0.5f, p->pos.y - s * 0.5f },
                       (Vector2){ s, s }, c);
    }
}
