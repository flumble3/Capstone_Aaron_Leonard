#ifndef COMBAT_H
#define COMBAT_H

#include "raylib.h"
#include "tilemap.h"
#include "player.h"
#include "enemy.h"
#include "projectile.h"
#include "effects.h"

typedef struct CombatResult
{
    int enemiesKilled;
    int projectilesDestroyed;
} CombatResult;

/*
 * Resolves the player's sword swing for this frame. Does nothing unless the
 * swing is in its ACTIVE window. While active:
 *   - every enemy touching the hit area dies instantly (one-shot), and
 *   - every enemy projectile touching the hit area is destroyed.
 * A swing cannot reach through walls: a target is only hit if there is no
 * solid tile between the player and it. `fx` may be NULL.
 */
CombatResult Combat_ResolvePlayerAttack(const Player *player,
                                        const Tilemap *map,
                                        Enemy *enemies, int enemyCount,
                                        ProjectilePool *shots,
                                        EffectPool *fx);

#endif
