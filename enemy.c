#include "enemy.h"
#include "rng.h"

#include <math.h>

#define ENEMY_WIDTH          28.0f
#define ENEMY_HEIGHT         40.0f
#define ENEMY_GRAVITY        1500.0f
#define ENEMY_MAX_FALL       900.0f
#define WANDER_SPEED         70.0f
#define MELEE_SPEED          165.0f
#define MELEE_REACH          46.0f
#define MELEE_WINDUP         0.38f
#define MELEE_HIT_TIME       0.18f
#define MELEE_COOLDOWN       0.65f
#define MELEE_JUMP_VELOCITY  560.0f
#define MELEE_JUMP_COOLDOWN  0.35f

#define SIGHT_RANGE          420.0f   /* distance at which it first notices you  */
#define ENGAGED_RANGE        520.0f   /* distance it keeps shooting from         */
#define SENSE_RADIUS         90.0f    /* notices you even from behind this close */
#define SIGHT_VERTICAL       260.0f   /* max height difference for first sight   */

#define ALERT_TIME           0.45f    /* reaction delay before the first shot    */
#define SHOOT_COOLDOWN       1.20f
#define SHOOT_JITTER         0.40f
#define LOSE_SIGHT_TIME      1.50f    /* give up after this long without LOS     */
#define PROJECTILE_SPEED     375.0f

static Vector2 EyePosition(const Enemy *e)
{
    return (Vector2){ e->pos.x + e->size.x * 0.5f, e->pos.y + 12.0f };
}

static Vector2 MuzzlePosition(const Enemy *e)
{
    return (Vector2){ e->pos.x + e->size.x * 0.5f + (float)e->dir * (e->size.x * 0.5f + 4.0f),
                      e->pos.y + 18.0f };
}

static bool HasLineOfSight(const Enemy *e, const Tilemap *map,
                           const Player *player, float range)
{
    const Vector2 eye = EyePosition(e);
    const Vector2 target = Player_GetCenter(player);
    const float dx = target.x - eye.x;
    const float dy = target.y - eye.y;

    if (dx * dx + dy * dy > range * range)
    {
        return false;
    }

    return !Tilemap_RayBlocked(map, eye, target);
}

static void FacePlayer(Enemy *e, const Player *player)
{
    const float dx = Player_GetCenter(player).x - (e->pos.x + e->size.x * 0.5f);
    if (dx > 1.0f)
    {
        e->dir = 1;
    }
    else if (dx < -1.0f)
    {
        e->dir = -1;
    }
}

void Enemy_InitAsType(Enemy *enemy, Vector2 feet, uint32_t seed, EnemyType type)
{
    enemy->active = true;
    enemy->type = type;
    SpriteAnimation_Init(&enemy->animation);
    enemy->size = (Vector2){ ENEMY_WIDTH, ENEMY_HEIGHT };
    enemy->pos = (Vector2){ feet.x - ENEMY_WIDTH * 0.5f, feet.y - ENEMY_HEIGHT };
    enemy->vel = (Vector2){ 0.0f, 0.0f };
    enemy->onGround = false;

    enemy->rng = Rng_Seed(seed);
    enemy->dir = (Rng_Next(&enemy->rng) & 1u) ? 1 : -1;

    enemy->state = ENEMY_WANDER;
    enemy->wanderTimer = Rng_Float(&enemy->rng, 1.0f, 3.0f);
    enemy->pauseTimer = 0.0f;
    enemy->alertTimer = 0.0f;
    enemy->shootTimer = 0.0f;
    enemy->loseSightTimer = 0.0f;
    enemy->meleeAttackTimer = 0.0f;
    enemy->meleeCooldown = 0.0f;
    enemy->meleeJumpCooldown = 0.0f;
    enemy->meleeAttackHit = false;
}

void Enemy_Init(Enemy *enemy, Vector2 feet, uint32_t seed)
{
    Enemy_InitAsType(enemy, feet, seed, ENEMY_RANGED);
}

bool Enemy_CanSeePlayer(const Enemy *enemy, const Tilemap *map,
                        const Player *player)
{
    const Vector2 eye = EyePosition(enemy);
    const Vector2 target = Player_GetCenter(player);
    const float dx = target.x - eye.x;
    const float dy = target.y - eye.y;
    const float dist2 = dx * dx + dy * dy;

    const bool inFront = dx * (float)enemy->dir >= 0.0f;
    const bool veryClose = dist2 <= SENSE_RADIUS * SENSE_RADIUS;

    if (!inFront && !veryClose)
    {
        return false;
    }

    if (fabsf(dy) > SIGHT_VERTICAL)
    {
        return false;
    }

    return HasLineOfSight(enemy, map, player, SIGHT_RANGE);
}

/* Wall or missing floor one step ahead? Used so patrols never walk off ledges. */
static bool BlockedAhead(const Enemy *e, const Tilemap *map)
{
    const float probeX = e->dir > 0 ? e->pos.x + e->size.x + 3.0f
                                    : e->pos.x - 3.0f;

    const bool wall =
        Tilemap_IsSolidAt(map, probeX, e->pos.y + e->size.y * 0.5f) ||
        Tilemap_IsSolidAt(map, probeX, e->pos.y + e->size.y - 4.0f);

    const bool ledge = !Tilemap_IsSolidAt(map, probeX, e->pos.y + e->size.y + 4.0f);

    return wall || ledge;
}

static void UpdateWander(Enemy *e, float dt, const Tilemap *map)
{
    if (e->pauseTimer > 0.0f)
    {
        e->pauseTimer -= dt;
        e->vel.x = 0.0f;
        return;
    }

    e->wanderTimer -= dt;
    if (e->wanderTimer <= 0.0f)
    {
        e->wanderTimer = Rng_Float(&e->rng, 1.5f, 3.5f);

        const int roll = Rng_Range(&e->rng, 0, 99);
        if (roll < 35)
        {
            e->pauseTimer = Rng_Float(&e->rng, 0.4f, 1.2f);   /* stop and look around */
            e->vel.x = 0.0f;
            return;
        }
        if (roll < 65)
        {
            e->dir = -e->dir;                                 /* turn around */
        }
    }

    if (e->onGround && BlockedAhead(e, map))
    {
        e->dir = -e->dir;
    }

    e->vel.x = (float)e->dir * WANDER_SPEED;
}

static bool WallAhead(const Enemy *e, const Tilemap *map)
{
    const float probeX = e->dir > 0 ? e->pos.x + e->size.x + 3.0f
                                    : e->pos.x - 3.0f;

    return Tilemap_IsSolidAt(map, probeX, e->pos.y + e->size.y * 0.5f) ||
           Tilemap_IsSolidAt(map, probeX, e->pos.y + e->size.y - 4.0f);
}

static Rectangle MeleeAttackRect(const Enemy *e)
{
    const float x = e->dir > 0 ? e->pos.x + e->size.x
                               : e->pos.x - MELEE_REACH;
    return (Rectangle){ x, e->pos.y + 5.0f, MELEE_REACH, e->size.y - 10.0f };
}

static bool CanMeleeHit(const Enemy *e, const Player *player)
{
    return CheckCollisionRecs(MeleeAttackRect(e), Player_GetRect(player));
}

static void Fire(const Enemy *e, const Player *player, ProjectilePool *pool)
{
    const Vector2 muzzle = MuzzlePosition(e);
    const Vector2 target = Player_GetCenter(player);

    float dx = target.x - muzzle.x;
    float dy = target.y - muzzle.y;
    const float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f)
    {
        return;
    }

    dx /= len;
    dy /= len;

    Projectile_Spawn(pool, muzzle,
                     (Vector2){ dx * PROJECTILE_SPEED, dy * PROJECTILE_SPEED });
}

void Enemy_Update(Enemy *e, float dt, const Tilemap *map,
                  Player *player, ProjectilePool *pool)
{
    if (!e->active)
    {
        return;
    }

    if (e->meleeCooldown > 0.0f)
    {
        e->meleeCooldown -= dt;
        if (e->meleeCooldown < 0.0f) e->meleeCooldown = 0.0f;
    }
    if (e->meleeJumpCooldown > 0.0f)
    {
        e->meleeJumpCooldown -= dt;
        if (e->meleeJumpCooldown < 0.0f) e->meleeJumpCooldown = 0.0f;
    }

    switch (e->state)
    {
        case ENEMY_WANDER:
            UpdateWander(e, dt, map);

            if (Enemy_CanSeePlayer(e, map, player))
            {
                e->state = e->type == ENEMY_MELEE ? ENEMY_CHASE : ENEMY_ALERT;
                e->alertTimer = ALERT_TIME;
                e->loseSightTimer = 0.0f;
                e->vel.x = 0.0f;
                FacePlayer(e, player);
            }
            break;

        case ENEMY_ALERT:
            e->vel.x = 0.0f;
            FacePlayer(e, player);

            e->alertTimer -= dt;
            if (e->alertTimer <= 0.0f)
            {
                e->state = ENEMY_SHOOT;
                e->shootTimer = 0.0f;       /* first shot is immediate */
            }
            break;

        case ENEMY_SHOOT:
        {
            e->vel.x = 0.0f;
            FacePlayer(e, player);

            if (HasLineOfSight(e, map, player, ENGAGED_RANGE))
            {
                e->loseSightTimer = 0.0f;
                e->shootTimer -= dt;
                if (e->shootTimer <= 0.0f)
                {
                    Fire(e, player, pool);
                    e->shootTimer = SHOOT_COOLDOWN +
                                    Rng_Float(&e->rng, 0.0f, SHOOT_JITTER);
                }
            }
            else
            {
                e->loseSightTimer += dt;
                if (e->loseSightTimer >= LOSE_SIGHT_TIME)
                {
                    e->state = ENEMY_WANDER;
                    e->pauseTimer = 0.5f;   /* look around before moving on */
                    e->wanderTimer = Rng_Float(&e->rng, 1.5f, 3.5f);
                }
            }
            break;
        }

        case ENEMY_CHASE:
        {
            FacePlayer(e, player);
            e->loseSightTimer = 0.0f;

            if (CanMeleeHit(e, player) && e->meleeCooldown <= 0.0f)
            {
                e->state = ENEMY_MELEE_ATTACK;
                e->meleeAttackTimer = MELEE_WINDUP;
                e->meleeAttackHit = false;
                e->vel.x = 0.0f;
            }
            else
            {
                e->vel.x = (float)e->dir * MELEE_SPEED;

                if (e->onGround && e->meleeJumpCooldown <= 0.0f)
                {
                    const float playerBottom = player->pos.y + player->size.y;
                    const float enemyBottom = e->pos.y + e->size.y;
                    const float verticalDifference = playerBottom - enemyBottom;
                    const bool playerAbove = verticalDifference < -TILE_SIZE;
                    const bool obstacleAhead = WallAhead(e, map) || BlockedAhead(e, map);

                    if (obstacleAhead || playerAbove)
                    {
                        e->vel.y = -MELEE_JUMP_VELOCITY;
                        e->onGround = false;
                        e->meleeJumpCooldown = MELEE_JUMP_COOLDOWN;
                    }
                }
            }
            break;
        }

        case ENEMY_MELEE_ATTACK:
            e->vel.x = 0.0f;
            FacePlayer(e, player);
            e->meleeAttackTimer -= dt;
            if (!e->meleeAttackHit && e->meleeAttackTimer <= MELEE_HIT_TIME)
            {
                e->meleeAttackHit = true;
                if (CanMeleeHit(e, player))
                {
                    if (Player_TakeDamage(player, 1))
                    {
                        player->lastDamageWasMelee = true;
                    }
                }
            }
            if (e->meleeAttackTimer <= 0.0f)
            {
                e->state = ENEMY_CHASE;
                e->meleeCooldown = MELEE_COOLDOWN;
            }
            break;
    }

    ApplyGravity(&e->vel, ENEMY_GRAVITY, ENEMY_MAX_FALL, dt);
    MoveAndCollide(&e->pos, &e->vel, e->size, map, dt, &e->onGround);

    /* Safety net: an enemy that somehow leaves the map is removed. */
    if (e->pos.y > (float)(TILEMAP_HEIGHT * TILE_SIZE + 200))
    {
        e->active = false;
    }

    AnimationState animationState = ANIMATION_IDLE;
    if (e->state == ENEMY_MELEE_ATTACK)
    {
        animationState = ANIMATION_ATTACK;
    }
    else if (e->type == ENEMY_RANGED && e->state == ENEMY_SHOOT)
    {
        animationState = ANIMATION_SHOOT;
    }
    else if (!e->onGround)
    {
        animationState = ANIMATION_JUMP;
    }
    else if (fabsf(e->vel.x) > 1.0f)
    {
        animationState = e->state == ENEMY_CHASE ? ANIMATION_RUN : ANIMATION_WALK;
    }
    SpriteAnimation_SetState(&e->animation, animationState);
    SpriteAnimation_Update(&e->animation, dt);
}

void Enemy_Draw(const Enemy *e)
{
    if (!e->active)
    {
        return;
    }

    const Rectangle body = { e->pos.x, e->pos.y, e->size.x, e->size.y };
    const Rectangle sprite = {
        e->pos.x + e->size.x * 0.5f - 31.0f,
        e->pos.y + e->size.y - 76.0f,
        62.0f,
        76.0f
    };
    const bool hostile = e->state != ENEMY_WANDER;
    const Color tint = e->type == ENEMY_MELEE ? (Color){ 210, 115, 65, 255 }
                                               : (Color){ 225, 70, 60, 255 };
    const bool textured = SpriteAnimation_Draw(&e->animation, sprite, e->dir < 0, WHITE);

    if (!textured)
    {
        DrawRectangleRec(body, hostile ? tint : (Color){ 150, 60, 70, 255 });
        DrawRectangleLinesEx(body, 2.0f, (Color){ 40, 15, 20, 255 });

        const float eyeX = e->dir > 0 ? e->pos.x + e->size.x - 9.0f : e->pos.x + 9.0f;
        DrawCircle((int)eyeX, (int)(e->pos.y + 12.0f), 4.0f, RAYWHITE);
        DrawCircle((int)(eyeX + (float)e->dir * 1.5f), (int)(e->pos.y + 12.0f), 2.0f,
                   hostile ? RED : BLACK);
    }

    if (!textured)
    {
        if (e->type == ENEMY_MELEE)
        {
            const float handX = e->pos.x + (e->dir > 0 ? e->size.x - 3.0f : 3.0f);
            const float handY = e->pos.y + 21.0f;
            const float bladeX = handX + (float)e->dir *
                (e->state == ENEMY_MELEE_ATTACK ? 34.0f : 23.0f);
            const float bladeY = handY + (e->state == ENEMY_MELEE_ATTACK ? 3.0f : -10.0f);
            DrawLineEx((Vector2){ handX, handY }, (Vector2){ bladeX, bladeY }, 5.0f,
                       (Color){ 90, 55, 35, 255 });
            DrawLineEx((Vector2){ bladeX, bladeY },
                       (Vector2){ bladeX + (float)e->dir * 7.0f, bladeY - 5.0f }, 3.0f,
                       (Color){ 225, 230, 235, 255 });
        }
        else
        {
            const Vector2 muzzle = MuzzlePosition(e);
            const Vector2 base = { e->pos.x + e->size.x * 0.5f, muzzle.y };
            DrawLineEx(base, muzzle, 5.0f, (Color){ 60, 60, 70, 255 });
        }
    }

    if (e->state == ENEMY_ALERT ||
        (e->type == ENEMY_MELEE && e->state == ENEMY_CHASE))
    {
        /* Bold "!" built from shapes so it stays readable at any font. */
        const int cx = (int)(e->pos.x + e->size.x * 0.5f);
        const int top = (int)e->pos.y - 32;
        DrawRectangle(cx - 3, top, 6, 16, YELLOW);
        DrawRectangle(cx - 3, top + 20, 6, 6, YELLOW);
    }
}

void Enemy_Kill(Enemy *e)
{
    e->active = false;
    e->vel = (Vector2){ 0.0f, 0.0f };
}
