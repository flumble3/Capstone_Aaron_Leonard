#ifndef PLAYER_H
#define PLAYER_H

#include <stdbool.h>
#include "raylib.h"
#include "tilemap.h"
#include "animation.h"

/*
 * Sword swing timeline (seconds since the swing started):
 *
 *   0 ........ 0.06 ................ 0.20 ...... 0.30 ............ 0.48
 *   [ wind-up ][      ACTIVE: can hit      ][ recovery ][ cooldown over ]
 */
#define ATTACK_STARTUP_TIME   0.06f
#define ATTACK_ACTIVE_TIME    0.14f
#define ATTACK_DURATION       0.30f   /* swing animation length            */
#define ATTACK_COOLDOWN       0.48f   /* min time between swing starts     */
#define ATTACK_BUFFER_TIME    0.12f   /* early presses are remembered      */
#define ATTACK_REACH          52.0f   /* px in front of the body           */
#define ATTACK_PAD            6.0f    /* px above and below the body       */

typedef struct Player
{
    Vector2 pos;
    Vector2 vel;
    Vector2 size;

    float moveSpeed;
    float jumpVelocity;
    float gravity;
    float maxFallSpeed;

    float coyoteTimer;
    float jumpBufferTimer;

    bool onGround;
    bool facingRight;

    int health;
    int maxHealth;
    float invincibleTimer;   /* seconds of damage immunity left */
    float acidDamageTimer;
    bool lastDamageWasMelee;
    bool lastDamageWasAcid;

    bool attacking;          /* a swing is in progress                  */
    bool attackFacingRight;  /* direction locked in when the swing began */
    float attackTimer;       /* seconds since the swing started         */
    float attackCooldown;    /* seconds until a new swing may start     */
    float attackBuffer;      /* remembers an attack pressed a bit early */
    SpriteAnimation animation;
} Player;

void Player_Init(Player *player, Vector2 startPos, Vector2 size);
void Player_HandleInput(Player *player);
void Player_Jump(Player *player);
void ApplyGravity(Vector2 *vel, float gravity, float maxFallSpeed, float dt);
void Player_Update(Player *player, float dt, const Tilemap *map);
void Player_UpdateWithEnvironment(Player *player, float dt, const Tilemap *map,
                                  bool onIce, int windDirection);
void Player_Draw(const Player *player);

Rectangle Player_GetRect(const Player *player);
Vector2 Player_GetCenter(const Player *player);

/*
 * Starts a sword swing if one is allowed (not mid-swing, cooldown over).
 * Returns true if a swing started. Input (J or left mouse button) feeds this
 * through a short buffer inside Player_Update; call it directly for tests,
 * gamepad support, etc.
 */
bool Player_TryAttack(Player *player);

/* True only during the swing's ACTIVE window (the frames that can hit). */
bool Player_IsAttackActive(const Player *player);

/* World-space hit area of the current swing. Meaningful while active. */
Rectangle Player_GetAttackRect(const Player *player);

/*
 * Applies damage unless the player is invincible or already dead.
 * Returns true if damage was actually taken (so a projectile knows whether
 * to be consumed). Grants invincibility frames and a small hop.
 */
bool Player_TakeDamage(Player *player, int amount);
void Player_UpdateAcidDamage(Player *player, float dt, bool inAcid);

/* Moves the player to `pos`, clears motion, and grants brief invincibility. */
void Player_Respawn(Player *player, Vector2 pos);

#endif
