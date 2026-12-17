#include "projectile.h"

#include <math.h>
#include <string.h>

#define PROJECTILE_RADIUS    3.0f
#define PROJECTILE_LIFETIME  3.0f

void Projectiles_Clear(ProjectilePool *pool)
{
    memset(pool, 0, sizeof(*pool));
}

bool Projectile_Spawn(ProjectilePool *pool, Vector2 pos, Vector2 vel)
{
    for (int i = 0; i < MAX_PROJECTILES; ++i)
    {
        Projectile *p = &pool->items[i];
        if (!p->active)
        {
            p->active = true;
            p->pos = pos;
            p->vel = vel;
            p->radius = PROJECTILE_RADIUS;
            p->life = PROJECTILE_LIFETIME;
            return true;
        }
    }

    return false;
}

void Projectiles_Update(ProjectilePool *pool, float dt,
                        const Tilemap *map, Player *player)
{
    const Rectangle playerBody = Player_GetRect(player);
    const Rectangle playerRect = {
        playerBody.x + 4.0f,
        playerBody.y + 5.0f,
        playerBody.width - 8.0f,
        playerBody.height - 7.0f
    };

    for (int i = 0; i < MAX_PROJECTILES; ++i)
    {
        Projectile *p = &pool->items[i];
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

        /*
         * Advance in sub-steps of at most ~8 px so a fast shot can never
         * tunnel through a thin wall or the player between two frames.
         */
        const float speed = sqrtf(p->vel.x * p->vel.x + p->vel.y * p->vel.y);
        const int steps = (int)(speed * dt / 8.0f) + 1;
        const Vector2 step = { p->vel.x * dt / (float)steps,
                               p->vel.y * dt / (float)steps };

        for (int s = 0; s < steps && p->active; ++s)
        {
            p->pos.x += step.x;
            p->pos.y += step.y;

            if (Tilemap_IsSolidAt(map, p->pos.x, p->pos.y))
            {
                p->active = false;
            }
            else if (CheckCollisionCircleRec(p->pos, p->radius, playerRect))
            {
                /*
                 * A shot is lethal: it removes ALL remaining health.
                 * While the player is invincible (right after a respawn)
                 * the shot passes through instead.
                 */
                if (Player_TakeDamage(player, player->health))
                {
                    player->lastDamageWasMelee = false;
                    p->active = false;
                }
            }
        }
    }
}

void Projectiles_Draw(const ProjectilePool *pool)
{
    for (int i = 0; i < MAX_PROJECTILES; ++i)
    {
        const Projectile *p = &pool->items[i];
        if (!p->active)
        {
            continue;
        }

        /* Short trail opposite the direction of travel. */
        const Vector2 tail = { p->pos.x - p->vel.x * 0.025f,
                               p->pos.y - p->vel.y * 0.025f };
        const float visualRadius = p->radius * 1.5f;
        DrawLineEx(tail, p->pos, visualRadius * 1.2f, (Color){ 150, 0, 20, 190 });
        DrawCircleV(p->pos, visualRadius, (Color){ 145, 0, 20, 255 });
        DrawCircleV(p->pos, visualRadius * 0.5f, (Color){ 220, 75, 85, 255 });
    }
}
