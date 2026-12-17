#include "player.h"
#include "raylib.h"

#include <math.h>

#define GRAVITY             1500.0f
#define MAX_FALL_SPEED       900.0f
#define MOVE_SPEED           300.0f
#define JUMP_VELOCITY        560.0f
#define COYOTE_TIME          0.10f
#define JUMP_BUFFER_TIME     0.12f
#define JUMP_CUT_MULTIPLIER  0.50f
#define ICE_CONTROL_ACCEL    670.0f
#define ICE_FRICTION         140.0f
#define WIND_CONTROL_ACCEL   1500.0f
#define WIND_ACCEL           550.0f
#define WIND_MAX_SPEED       600.0f

#define PLAYER_MAX_HEALTH    5
#define HIT_INVINCIBLE_TIME  1.2f
#define RESPAWN_INVINCIBLE   1.5f
#define HURT_HOP_VELOCITY    240.0f

void Player_Init(Player *player, Vector2 startPos, Vector2 size)
{
    player->pos = startPos;
    player->vel = (Vector2){ 0.0f, 0.0f };
    player->size = size;

    player->moveSpeed = MOVE_SPEED;
    player->jumpVelocity = JUMP_VELOCITY;
    player->gravity = GRAVITY;
    player->maxFallSpeed = MAX_FALL_SPEED;

    player->coyoteTimer = 0.0f;
    player->jumpBufferTimer = 0.0f;

    player->onGround = false;
    player->facingRight = true;

    player->maxHealth = PLAYER_MAX_HEALTH;
    player->health = PLAYER_MAX_HEALTH;
    player->invincibleTimer = 0.0f;
    player->acidDamageTimer = 0.0f;
    player->lastDamageWasMelee = false;
    player->lastDamageWasAcid = false;

    player->attacking = false;
    player->attackFacingRight = true;
    player->attackTimer = 0.0f;
    player->attackCooldown = 0.0f;
    player->attackBuffer = 0.0f;
    SpriteAnimation_Init(&player->animation);
}

void Player_HandleInput(Player *player)
{
    player->vel.x = 0.0f;

    if (IsKeyDown(KEY_A))
    {
        player->vel.x -= player->moveSpeed;
        player->facingRight = false;
    }

    if (IsKeyDown(KEY_D))
    {
        player->vel.x += player->moveSpeed;
        player->facingRight = true;
    }

    if (IsKeyPressed(KEY_SPACE))
    {
        player->jumpBufferTimer = JUMP_BUFFER_TIME;
    }

    if (IsKeyReleased(KEY_SPACE) && player->vel.y < 0.0f)
    {
        player->vel.y *= JUMP_CUT_MULTIPLIER;
    }

    if (IsKeyPressed(KEY_J) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        player->attackBuffer = ATTACK_BUFFER_TIME;
    }
}

bool Player_TryAttack(Player *player)
{
    if (player->attacking || player->attackCooldown > 0.0f)
    {
        return false;
    }

    player->attacking = true;
    player->attackTimer = 0.0f;
    player->attackCooldown = ATTACK_COOLDOWN;
    player->attackFacingRight = player->facingRight;   /* locked for the swing */
    return true;
}

bool Player_IsAttackActive(const Player *player)
{
    return player->attacking &&
           player->attackTimer >= ATTACK_STARTUP_TIME &&
           player->attackTimer < ATTACK_STARTUP_TIME + ATTACK_ACTIVE_TIME;
}

Rectangle Player_GetAttackRect(const Player *player)
{
    const float x = player->attackFacingRight
        ? player->pos.x + player->size.x
        : player->pos.x - ATTACK_REACH;

    return (Rectangle){ x, player->pos.y - ATTACK_PAD,
                        ATTACK_REACH, player->size.y + ATTACK_PAD * 2.0f };
}

static void UpdateAttack(Player *player, float dt)
{
    if (player->attacking)
    {
        player->attackTimer += dt;
        if (player->attackTimer >= ATTACK_DURATION)
        {
            player->attacking = false;
        }
    }

    if (player->attackCooldown > 0.0f)
    {
        player->attackCooldown -= dt;
        if (player->attackCooldown < 0.0f)
        {
            player->attackCooldown = 0.0f;
        }
    }

    if (player->attackBuffer > 0.0f)
    {
        player->attackBuffer -= dt;
        if (Player_TryAttack(player))
        {
            player->attackBuffer = 0.0f;
        }
        else if (player->attackBuffer < 0.0f)
        {
            player->attackBuffer = 0.0f;
        }
    }
}

void Player_Jump(Player *player)
{
    if (player->onGround || player->coyoteTimer > 0.0f)
    {
        player->vel.y = -player->jumpVelocity;
        player->onGround = false;
        player->coyoteTimer = 0.0f;
        player->jumpBufferTimer = 0.0f;
    }
}

void ApplyGravity(Vector2 *vel, float gravity, float maxFallSpeed, float dt)
{
    vel->y += gravity * dt;

    if (vel->y > maxFallSpeed)
    {
        vel->y = maxFallSpeed;
    }
}

static float MoveTowards(float current, float target, float maxDelta)
{
    if (current < target)
    {
        return current + (target - current < maxDelta ? target - current : maxDelta);
    }
    return current - (current - target < maxDelta ? current - target : maxDelta);
}

void Player_UpdateWithEnvironment(Player *player, float dt, const Tilemap *map,
                                  bool onIce, int windDirection)
{
    const float previousVelocityX = player->vel.x;
    Player_HandleInput(player);
    const float requestedVelocityX = player->vel.x;

    if (onIce)
    {
        const float acceleration = requestedVelocityX == 0.0f
            ? ICE_FRICTION : ICE_CONTROL_ACCEL;
        player->vel.x = MoveTowards(previousVelocityX, requestedVelocityX,
                                    acceleration * dt);
    }
    else if (windDirection != 0)
    {
        player->vel.x = MoveTowards(previousVelocityX, requestedVelocityX,
                                    WIND_CONTROL_ACCEL * dt);
        player->vel.x += (windDirection < 0 ? -WIND_ACCEL : WIND_ACCEL) * dt;
        if (player->vel.x > WIND_MAX_SPEED) player->vel.x = WIND_MAX_SPEED;
        if (player->vel.x < -WIND_MAX_SPEED) player->vel.x = -WIND_MAX_SPEED;
    }

    if (player->invincibleTimer > 0.0f)
    {
        player->invincibleTimer -= dt;
        if (player->invincibleTimer < 0.0f)
        {
            player->invincibleTimer = 0.0f;
        }
    }

    UpdateAttack(player, dt);

    if (player->jumpBufferTimer > 0.0f)
    {
        player->jumpBufferTimer -= dt;
        if (player->jumpBufferTimer < 0.0f)
        {
            player->jumpBufferTimer = 0.0f;
        }
    }

    if (player->onGround)
    {
        player->coyoteTimer = COYOTE_TIME;
    }
    else if (player->coyoteTimer > 0.0f)
    {
        player->coyoteTimer -= dt;
        if (player->coyoteTimer < 0.0f)
        {
            player->coyoteTimer = 0.0f;
        }
    }

    if (player->jumpBufferTimer > 0.0f &&
        (player->onGround || player->coyoteTimer > 0.0f))
    {
        Player_Jump(player);
    }

    ApplyGravity(&player->vel, player->gravity, player->maxFallSpeed, dt);

    MoveAndCollide(&player->pos, &player->vel, player->size,
                   map, dt, &player->onGround);

    if (player->onGround)
    {
        player->coyoteTimer = COYOTE_TIME;
    }

    const bool moving = fabsf(player->vel.x) > 1.0f;
    const AnimationState animationState = player->attacking
        ? (moving ? ANIMATION_RUN_ATTACK : ANIMATION_ATTACK)
        : !player->onGround ? ANIMATION_JUMP
        : moving ? ANIMATION_RUN : ANIMATION_IDLE;
    SpriteAnimation_SetState(&player->animation, animationState);
    SpriteAnimation_Update(&player->animation, dt);
}

void Player_Update(Player *player, float dt, const Tilemap *map)
{
    Player_UpdateWithEnvironment(player, dt, map, false, 0);
}

Rectangle Player_GetRect(const Player *player)
{
    return (Rectangle){ player->pos.x, player->pos.y,
                        player->size.x, player->size.y };
}

Vector2 Player_GetCenter(const Player *player)
{
    return (Vector2){ player->pos.x + player->size.x * 0.5f,
                      player->pos.y + player->size.y * 0.5f };
}

bool Player_TakeDamage(Player *player, int amount)
{
    if (player->invincibleTimer > 0.0f || player->health <= 0)
    {
        return false;
    }

    player->health -= amount;
    if (player->health < 0)
    {
        player->health = 0;
    }

    player->invincibleTimer = HIT_INVINCIBLE_TIME;
    player->lastDamageWasMelee = false;
    player->lastDamageWasAcid = false;
    player->vel.y = -HURT_HOP_VELOCITY;
    player->onGround = false;
    return true;
}

void Player_UpdateAcidDamage(Player *player, float dt, bool inAcid)
{
    if (!inAcid || player->health <= 0)
    {
        player->acidDamageTimer = 0.0f;
        return;
    }

    if (player->acidDamageTimer <= 0.0f)
    {
        player->health--;
        player->acidDamageTimer = 1.0f;
        player->lastDamageWasMelee = false;
        player->lastDamageWasAcid = true;
    }

    player->acidDamageTimer -= dt;
    while (player->acidDamageTimer <= 0.0f && player->health > 0)
    {
        player->health--;
        player->acidDamageTimer += 1.0f;
        player->lastDamageWasMelee = false;
        player->lastDamageWasAcid = true;
    }
}

void Player_Respawn(Player *player, Vector2 pos)
{
    player->pos = pos;
    player->vel = (Vector2){ 0.0f, 0.0f };
    player->coyoteTimer = 0.0f;
    player->jumpBufferTimer = 0.0f;
    player->onGround = false;
    player->invincibleTimer = RESPAWN_INVINCIBLE;
    player->acidDamageTimer = 0.0f;
    player->lastDamageWasMelee = false;
    player->lastDamageWasAcid = false;
    player->attacking = false;
    player->attackCooldown = 0.0f;
    player->attackBuffer = 0.0f;
}

static void DrawSwing(const Player *player)
{
    if (!player->attacking)
    {
        return;
    }

    float t = player->attackTimer / ATTACK_DURATION;
    if (t > 1.0f)
    {
        t = 1.0f;
    }

    const float dirX = player->attackFacingRight ? 1.0f : -1.0f;
    const Vector2 pivot = { player->pos.x + player->size.x * 0.5f,
                            player->pos.y + player->size.y * 0.45f };
    const float length = player->size.x * 0.5f + ATTACK_REACH - 4.0f;

    /* While the swing can hit, show the exact hit area so it is never a guess. */
    if (Player_IsAttackActive(player))
    {
        DrawRectangleRec(Player_GetAttackRect(player), (Color){ 255, 255, 255, 38 });
    }

    /* Blade sweeps from above to below the facing direction, with a fading trail. */
    for (int i = 3; i >= 0; --i)
    {
        float tt = t - (float)i * 0.07f;
        if (tt < 0.0f)
        {
            continue;
        }

        const float angle = (-35.0f + 70.0f * tt) * (3.14159265f / 180.0f);
        const Vector2 tip = { pivot.x + dirX * cosf(angle) * length,
                              pivot.y + sinf(angle) * length };
        const unsigned char alpha = (unsigned char)(i == 0 ? 255 : 150 - i * 40);
        DrawLineEx(pivot, tip, i == 0 ? 5.0f : 3.0f, (Color){ 235, 245, 255, alpha });
    }
}

void Player_Draw(const Player *player)
{
    DrawSwing(player);

    /* Blink while invincible so the player can see they were hit. */
    if (player->invincibleTimer > 0.0f &&
        ((int)(player->invincibleTimer * 12.0f) % 2) == 0)
    {
        return;
    }

    const Rectangle body = {
        player->pos.x,
        player->pos.y,
        player->size.x,
        player->size.y
    };
    const float spriteWidth = 86.0f * 180.0f / 135.0f;
    const bool meleeAttackState = player->animation.state == ANIMATION_ATTACK ||
                                 player->animation.state == ANIMATION_RUN_ATTACK;
    const float animationOffsetY = player->animation.state == ANIMATION_RUN
        ? 36.0f
        : (meleeAttackState ? 24.0f : 0.0f);
    const Rectangle sprite = {
        player->pos.x + player->size.x * 0.5f - spriteWidth * 0.5f,
        player->pos.y + player->size.y - 86.0f + animationOffsetY,
        spriteWidth,
        86.0f
    };
    if (SpriteAnimation_Draw(&player->animation, sprite, !player->facingRight, WHITE))
    {
        return;
    }

    DrawRectangleRec(body, (Color){ 80, 170, 245, 255 });
    DrawRectangleLinesEx(body, 2.0f, RAYWHITE);

    /* Small face marker makes the player's facing direction visible. */
    const float eyeX = player->facingRight
        ? player->pos.x + player->size.x - 8.0f
        : player->pos.x + 4.0f;

    DrawCircle((int)eyeX, (int)(player->pos.y + 13.0f), 3.0f, RAYWHITE);
}
