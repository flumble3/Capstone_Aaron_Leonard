#ifndef ENEMY_H
#define ENEMY_H

#include <stdbool.h>
#include <stdint.h>
#include "raylib.h"
#include "tilemap.h"
#include "player.h"
#include "projectile.h"
#include "levelgen.h"
#include "animation.h"

typedef enum EnemyState
{
    ENEMY_WANDER,       /* patrolling, has not noticed the player        */
    ENEMY_ALERT,        /* ranged enemy reaction delay                    */
    ENEMY_SHOOT,        /* ranged enemy firing                            */
    ENEMY_CHASE,        /* melee enemy pursuing the player                */
    ENEMY_MELEE_ATTACK  /* melee enemy winding up an attack                */
} EnemyState;

typedef struct Enemy
{
    bool active;
    EnemyType type;
    Vector2 pos;            /* top-left, like the player */
    Vector2 vel;
    Vector2 size;
    bool onGround;
    int dir;                /* -1 = facing left, +1 = facing right */

    EnemyState state;
    float wanderTimer;      /* time until the next random direction change */
    float pauseTimer;       /* time left standing still while wandering    */
    float alertTimer;       /* reaction time left in ENEMY_ALERT           */
    float shootTimer;       /* time until the next shot                    */
    float loseSightTimer;   /* how long the player has been out of sight   */
    float meleeAttackTimer;
    float meleeCooldown;
    float meleeJumpCooldown;
    bool meleeAttackHit;
    SpriteAnimation animation;
    uint32_t rng;
} Enemy;

/* `feet` is the bottom-centre of the enemy; `seed` varies its behaviour. */
void Enemy_Init(Enemy *enemy, Vector2 feet, uint32_t seed);
void Enemy_InitAsType(Enemy *enemy, Vector2 feet, uint32_t seed, EnemyType type);

/*
 * True if the enemy would NOTICE the player: within sight range, in front of
 * it (or very close), and with no solid tile in the way.
 */
bool Enemy_CanSeePlayer(const Enemy *enemy, const Tilemap *map,
                        const Player *player);

void Enemy_Update(Enemy *e, float dt, const Tilemap *map,
                  Player *player, ProjectilePool *pool);

void Enemy_Draw(const Enemy *e);

/* Removes the enemy from play (one-hit kill). Safe to call on a dead enemy. */
void Enemy_Kill(Enemy *e);

#endif
