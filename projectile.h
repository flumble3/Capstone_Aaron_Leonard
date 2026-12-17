#ifndef PROJECTILE_H
#define PROJECTILE_H

#include <stdbool.h>
#include "raylib.h"
#include "tilemap.h"
#include "player.h"

#define MAX_PROJECTILES 64

typedef struct Projectile
{
    bool active;
    Vector2 pos;
    Vector2 vel;
    float radius;
    float life;     /* seconds until it disappears on its own */
} Projectile;

/* Fixed-size pool: no allocation during gameplay. */
typedef struct ProjectilePool
{
    Projectile items[MAX_PROJECTILES];
} ProjectilePool;

void Projectiles_Clear(ProjectilePool *pool);

/* Returns false if the pool is full (the shot is simply dropped). */
bool Projectile_Spawn(ProjectilePool *pool, Vector2 pos, Vector2 vel);

/* Moves shots, removes them on walls/timeout, and damages the player. */
void Projectiles_Update(ProjectilePool *pool, float dt,
                        const Tilemap *map, Player *player);

void Projectiles_Draw(const ProjectilePool *pool);

#endif
