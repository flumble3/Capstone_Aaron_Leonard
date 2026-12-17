#include "combat.h"

#include <stddef.h>

CombatResult Combat_ResolvePlayerAttack(const Player *player,
                                        const Tilemap *map,
                                        Enemy *enemies, int enemyCount,
                                        ProjectilePool *shots,
                                        EffectPool *fx)
{
    CombatResult result = { 0, 0 };

    if (!Player_IsAttackActive(player))
    {
        return result;
    }

    const Rectangle area = Player_GetAttackRect(player);
    const Vector2 origin = Player_GetCenter(player);

    for (int i = 0; i < enemyCount; ++i)
    {
        Enemy *e = &enemies[i];
        if (!e->active)
        {
            continue;
        }

        const Rectangle body = { e->pos.x, e->pos.y, e->size.x, e->size.y };
        if (!CheckCollisionRecs(area, body))
        {
            continue;
        }

        const Vector2 centre = { body.x + body.width * 0.5f,
                                 body.y + body.height * 0.5f };
        if (Tilemap_RayBlocked(map, origin, centre))
        {
            continue;   /* the wall is in the way */
        }

        Enemy_Kill(e);
        result.enemiesKilled++;

        if (fx != NULL)
        {
            Effects_Burst(fx, centre, 16, (Color){ 235, 80, 70, 255 }, 260.0f);
        }
    }

    for (int i = 0; i < MAX_PROJECTILES; ++i)
    {
        Projectile *p = &shots->items[i];
        if (!p->active)
        {
            continue;
        }

        if (!CheckCollisionCircleRec(p->pos, p->radius, area) ||
            Tilemap_RayBlocked(map, origin, p->pos))
        {
            continue;
        }

        p->active = false;
        result.projectilesDestroyed++;

        if (fx != NULL)
        {
            Effects_Burst(fx, p->pos, 6, (Color){ 255, 180, 90, 255 }, 180.0f);
        }
    }

    return result;
}
