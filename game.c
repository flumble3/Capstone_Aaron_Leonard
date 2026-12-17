#include "game.h"
#include "player.h"
#include "tilemap.h"
#include "levelgen.h"
#include "enemy.h"
#include "projectile.h"
#include "followcam.h"
#include "combat.h"
#include "effects.h"
#include "raylib.h"

#include <math.h>
#include <stdio.h>
#include <time.h>

#define SCREEN_WIDTH  1280
#define SCREEN_HEIGHT 720
#define TARGET_FPS    60

#define PLAYER_WIDTH  26.0f
#define PLAYER_HEIGHT 44.0f

#define LEVEL_PIXEL_WIDTH   ((float)(TILEMAP_WIDTH * TILE_SIZE))
#define LEVEL_PIXEL_HEIGHT  ((float)(TILEMAP_HEIGHT * TILE_SIZE))

/* Falling this far below the map counts as dropping into a pit. */
#define KILL_Y              (LEVEL_PIXEL_HEIGHT + 120.0f)

static Player player;
static Tilemap level;
static LevelInfo levelInfo;
static Enemy enemies[LEVEL_MAX_ENEMIES];
static ProjectilePool projectiles;
static EffectPool effects;
static FollowCamera camera;

#define PLAYER_FRAME_COLUMNS 10
#define PLAYER_FRAME_ROWS 6
#define PLAYER_FRAME_COUNT (PLAYER_FRAME_COLUMNS * PLAYER_FRAME_ROWS)
#define ENEMY_FRAME_COLUMNS 8
#define ENEMY_FRAME_ROWS 5
#define ENEMY_FRAME_COUNT (ENEMY_FRAME_COLUMNS * ENEMY_FRAME_ROWS)

typedef struct GameAssets
{
    Texture2D iceBackground;
    Texture2D windBackground;
    Texture2D acidBackground;
    Texture2D playerFrames[PLAYER_FRAME_COUNT];
    Texture2D meleeEnemyFrames[ENEMY_FRAME_COUNT];
    Texture2D rangedEnemyFrames[ENEMY_FRAME_COUNT];
    Texture2D rangedActionFrames[ENEMY_FRAME_COUNT];
} GameAssets;

static GameAssets gameAssets;
static Vector2 checkpoint;      /* where the player respawns after a fall */
static unsigned int currentSeed;
static int levelNumber = 1;

static char bannerText[64];
static float bannerTimer;

static void ShowBanner(const char *text)
{
    snprintf(bannerText, sizeof(bannerText), "%s", text);
    bannerTimer = 2.5f;
}

static Texture2D LoadGameTexture(const char *path)
{
    const Texture2D texture = LoadTexture(path);
    if (texture.id == 0)
    {
        TraceLog(LOG_WARNING, "Could not load game texture: %s", path);
    }
    return texture;
}

static bool LoadSpriteFrames(Texture2D *frames, int frameCount, const char *setName)
{
    bool loadedAll = true;
    for (int i = 0; i < frameCount; ++i)
    {
        char path[128];
        snprintf(path, sizeof(path), "assets/sprite_frames/%s/frame_%03d.png",
                 setName, i);
        frames[i] = LoadGameTexture(path);
        if (frames[i].id == 0)
        {
            loadedAll = false;
        }
        else
        {
            SetTextureFilter(frames[i], TEXTURE_FILTER_POINT);
        }
    }
    return loadedAll;
}

static void UnloadSpriteFrames(Texture2D *frames, int frameCount)
{
    for (int i = 0; i < frameCount; ++i)
    {
        if (frames[i].id != 0)
        {
            UnloadTexture(frames[i]);
        }
    }
}

static void LoadGameAssets(void)
{
    gameAssets.iceBackground = LoadGameTexture("assets/background_ice.png");
    gameAssets.windBackground = LoadGameTexture("assets/background_wind.png");
    gameAssets.acidBackground = LoadGameTexture("assets/background_acid.png");
    LoadSpriteFrames(gameAssets.playerFrames, PLAYER_FRAME_COUNT, "player");
    LoadSpriteFrames(gameAssets.meleeEnemyFrames, ENEMY_FRAME_COUNT, "enemy_melee");
    LoadSpriteFrames(gameAssets.rangedEnemyFrames, ENEMY_FRAME_COUNT, "enemy_ranged");
    LoadSpriteFrames(gameAssets.rangedActionFrames, ENEMY_FRAME_COUNT, "enemy_ranged_actions");
}

static void ConfigureAnimationClip(SpriteAnimation *animation, AnimationState state,
                                  int sheetIndex, int row, int firstColumn,
                                  int columns, int frameCount, float framesPerSecond,
                                  bool loop)
{
    const int firstFrame = row * columns + firstColumn;
    if (!SpriteAnimation_SetClipOnSheet(animation, state, sheetIndex, firstFrame,
                                        frameCount, framesPerSecond, loop))
    {
        TraceLog(LOG_WARNING, "Could not configure animation clip %d", (int)state);
    }
}

static void ConfigurePlayerAnimation(void)
{
    if (!SpriteAnimation_SetFramesAt(&player.animation, 0, gameAssets.playerFrames,
                                     PLAYER_FRAME_COLUMNS, PLAYER_FRAME_ROWS))
    {
        return;
    }

    ConfigureAnimationClip(&player.animation, ANIMATION_IDLE, 0, 0, 0, PLAYER_FRAME_COLUMNS, 4, 6.0f, true);
    ConfigureAnimationClip(&player.animation, ANIMATION_WALK, 0, 1, 0, PLAYER_FRAME_COLUMNS, 8, 10.0f, true);
    ConfigureAnimationClip(&player.animation, ANIMATION_RUN, 0, 2, 0, PLAYER_FRAME_COLUMNS, 5, 12.0f, true);
    ConfigureAnimationClip(&player.animation, ANIMATION_JUMP, 0, 2, 0, PLAYER_FRAME_COLUMNS, 7, 12.0f, true);
    ConfigureAnimationClip(&player.animation, ANIMATION_RUN_ATTACK, 0, 3, 0, PLAYER_FRAME_COLUMNS, 6, 14.0f, false);
    ConfigureAnimationClip(&player.animation, ANIMATION_ATTACK, 0, 4, 0, PLAYER_FRAME_COLUMNS, 5, 14.0f, false);
    ConfigureAnimationClip(&player.animation, ANIMATION_ATTACK_ALT, 0, 5, 0, PLAYER_FRAME_COLUMNS, 6, 14.0f, false);
}

static void ConfigureEnemyAnimation(Enemy *enemy)
{
    if (enemy->type == ENEMY_MELEE)
    {
        if (!SpriteAnimation_SetFramesAt(&enemy->animation, 0,
                                          gameAssets.meleeEnemyFrames,
                                          ENEMY_FRAME_COLUMNS, ENEMY_FRAME_ROWS))
        {
            return;
        }
        ConfigureAnimationClip(&enemy->animation, ANIMATION_IDLE, 0, 0, 0, ENEMY_FRAME_COLUMNS, 6, 6.0f, true);
        ConfigureAnimationClip(&enemy->animation, ANIMATION_WALK, 0, 1, 0, ENEMY_FRAME_COLUMNS, 8, 9.0f, true);
        ConfigureAnimationClip(&enemy->animation, ANIMATION_RUN, 0, 2, 0, ENEMY_FRAME_COLUMNS, 8, 12.0f, true);
        ConfigureAnimationClip(&enemy->animation, ANIMATION_JUMP, 0, 3, 0, ENEMY_FRAME_COLUMNS, 8, 9.0f, true);
        ConfigureAnimationClip(&enemy->animation, ANIMATION_ATTACK, 0, 4, 0, ENEMY_FRAME_COLUMNS, 5, 12.0f, false);
        return;
    }

    if (!SpriteAnimation_SetFramesAt(&enemy->animation, 0,
                                     gameAssets.rangedEnemyFrames,
                                     ENEMY_FRAME_COLUMNS, ENEMY_FRAME_ROWS) ||
        !SpriteAnimation_SetFramesAt(&enemy->animation, 2,
                                     gameAssets.rangedActionFrames,
                                     ENEMY_FRAME_COLUMNS, ENEMY_FRAME_ROWS))
    {
        return;
    }
    ConfigureAnimationClip(&enemy->animation, ANIMATION_IDLE, 0, 0, 0, ENEMY_FRAME_COLUMNS, 6, 6.0f, true);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_WALK, 0, 1, 0, ENEMY_FRAME_COLUMNS, 8, 9.0f, true);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_RUN, 0, 2, 0, ENEMY_FRAME_COLUMNS, 8, 12.0f, true);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_JUMP, 0, 3, 0, ENEMY_FRAME_COLUMNS, 8, 9.0f, true);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_ATTACK, 0, 4, 0, ENEMY_FRAME_COLUMNS, 8, 12.0f, false);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_ATTACK_ALT, 2, 0, 0, ENEMY_FRAME_COLUMNS, 6, 12.0f, false);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_SHOOT, 2, 1, 0, ENEMY_FRAME_COLUMNS, 5, 12.0f, true);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_RECHARGE, 2, 2, 0, ENEMY_FRAME_COLUMNS, 8, 8.0f, true);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_HURT, 2, 3, 0, ENEMY_FRAME_COLUMNS, 4, 12.0f, false);
    ConfigureAnimationClip(&enemy->animation, ANIMATION_DEAD, 2, 4, 0, ENEMY_FRAME_COLUMNS, 3, 8.0f, false);
}

static unsigned int NextSeed(unsigned int seed)
{
    return seed * 1664525u + 1013904223u;
}

static Vector2 LevelSize(void)
{
    return (Vector2){ LEVEL_PIXEL_WIDTH, LEVEL_PIXEL_HEIGHT };
}

static void LoadLevel(unsigned int seed)
{
    currentSeed = seed;
    Level_Generate(&level, &levelInfo, seed);

    Player_Init(&player,
                (Vector2){ levelInfo.playerStart.x - PLAYER_WIDTH * 0.5f,
                           levelInfo.playerStart.y - PLAYER_HEIGHT },
                (Vector2){ PLAYER_WIDTH, PLAYER_HEIGHT });
    ConfigurePlayerAnimation();

    for (int i = 0; i < LEVEL_MAX_ENEMIES; ++i)
    {
        enemies[i].active = false;
    }
    for (int i = 0; i < levelInfo.enemyCount; ++i)
    {
        Enemy_InitAsType(&enemies[i], levelInfo.enemySpawns[i],
                         seed + (unsigned int)i * 7919u, levelInfo.enemyTypes[i]);
        ConfigureEnemyAnimation(&enemies[i]);
    }

    Projectiles_Clear(&projectiles);
    Effects_Clear(&effects);

    checkpoint = player.pos;
    FollowCamera_Snap(&camera, Player_GetCenter(&player), LevelSize());
}

/* Safe = solid ground under the player AND one tile either side of them. */
static bool IsSafeSpot(const Player *p)
{
    const float cx = p->pos.x + p->size.x * 0.5f;
    const float footY = p->pos.y + p->size.y + 2.0f;

    return Tilemap_IsSolidAt(&level, cx - TILE_SIZE, footY) &&
           Tilemap_IsSolidAt(&level, cx, footY) &&
           Tilemap_IsSolidAt(&level, cx + TILE_SIZE, footY);
}

static void RestartAfterDeath(const char *reason)
{
    LoadLevel(currentSeed);   /* same level, full health, fresh enemies */
    ShowBanner(reason);
}

static int EnemiesAlive(void)
{
    int alive = 0;
    for (int i = 0; i < LEVEL_MAX_ENEMIES; ++i)
    {
        if (enemies[i].active)
        {
            alive++;
        }
    }
    return alive;
}

static void GetPlayerEnvironment(bool *onIce, int *windDirection, bool *inAcid)
{
    *onIce = false;
    *windDirection = 0;
    *inAcid = false;

    for (int i = 0; i < levelInfo.effectZoneCount; ++i)
    {
        const LevelEffectZone *zone = &levelInfo.effectZones[i];
        if (levelInfo.effect == LEVEL_EFFECT_ACID)
        {
            if (CheckCollisionRecs(Player_GetRect(&player), zone->bounds))
            {
                *inAcid = true;
                return;
            }
            continue;
        }

        const float centerX = player.pos.x + player.size.x * 0.5f;
        if (centerX < zone->bounds.x || centerX >= zone->bounds.x + zone->bounds.width)
        {
            continue;
        }

        if (levelInfo.effect == LEVEL_EFFECT_ICE)
        {
            const float feetY = player.pos.y + player.size.y;
            if (player.onGround && fabsf(feetY - zone->bounds.y) <= 2.0f)
            {
                *onIce = true;
                return;
            }
        }
        else if (levelInfo.effect == LEVEL_EFFECT_WIND)
        {
            const float centerY = player.pos.y + player.size.y * 0.5f;
            if (centerY >= zone->bounds.y && centerY < zone->bounds.y + zone->bounds.height)
            {
                *windDirection = zone->windDirection;
                return;
            }
        }
    }
}

static void DrawLevelEffects(void)
{
    for (int i = 0; i < levelInfo.effectZoneCount; ++i)
    {
        const LevelEffectZone *zone = &levelInfo.effectZones[i];
        if (levelInfo.effect == LEVEL_EFFECT_ICE)
        {
            DrawRectangle((int)zone->bounds.x, (int)zone->bounds.y + 1,
                          (int)zone->bounds.width, 6, (Color){ 125, 225, 255, 230 });
            DrawLine((int)zone->bounds.x, (int)zone->bounds.y + 8,
                     (int)(zone->bounds.x + zone->bounds.width), (int)zone->bounds.y + 8,
                     (Color){ 225, 250, 255, 220 });
        }
        else if (levelInfo.effect == LEVEL_EFFECT_WIND)
        {
            DrawRectangleRec(zone->bounds, (Color){ 115, 205, 235, 22 });
            for (float y = zone->bounds.y + 26.0f;
                 y < zone->bounds.y + zone->bounds.height - 16.0f; y += 58.0f)
            {
                for (float x = zone->bounds.x + 22.0f;
                     x < zone->bounds.x + zone->bounds.width - 22.0f; x += 74.0f)
                {
                    const float direction = (float)zone->windDirection;
                    const Vector2 start = { x - direction * 14.0f, y };
                    const Vector2 end = { x + direction * 14.0f, y };
                    DrawLineEx(start, end, 2.0f, (Color){ 170, 230, 250, 170 });
                    DrawTriangle(end,
                                 (Vector2){ end.x - direction * 7.0f, end.y - 5.0f },
                                 (Vector2){ end.x - direction * 7.0f, end.y + 5.0f },
                                 (Color){ 170, 230, 250, 190 });
                }
            }
        }
        else if (levelInfo.effect == LEVEL_EFFECT_ACID)
        {
            const float surfaceY = zone->bounds.y + 10.0f;
            DrawRectangleRec(zone->bounds, (Color){ 70, 155, 25, 255 });
            DrawRectangle((int)zone->bounds.x, (int)surfaceY - 9,
                          (int)zone->bounds.width, 9, (Color){ 120, 220, 35, 255 });
            DrawLine((int)zone->bounds.x, (int)surfaceY - 9,
                     (int)(zone->bounds.x + zone->bounds.width), (int)surfaceY - 9,
                     (Color){ 210, 255, 70, 255 });
            for (float x = zone->bounds.x + 12.0f;
                 x < zone->bounds.x + zone->bounds.width - 6.0f; x += 34.0f)
            {
                DrawCircle((int)x, (int)surfaceY - 5, 2, (Color){ 220, 255, 90, 230 });
            }
        }
    }
}

static void DrawBackgroundGrid(Rectangle view)
{
    const Color gridColor = (Color){ 55, 61, 76, 135 };

    /* Fine 10-by-10 pixel reference grid, drawn behind the level geometry.
     * It lives in world space, so it scrolls with the camera. */
    const int left = (int)floorf(view.x / 10.0f) * 10;
    const int top = (int)floorf(view.y / 10.0f) * 10;
    const int right = (int)(view.x + view.width) + 10;
    const int bottom = (int)(view.y + view.height) + 10;

    for (int x = left; x <= right; x += 10)
    {
        DrawLine(x, top, x, bottom, gridColor);
    }

    for (int y = top; y <= bottom; y += 10)
    {
        DrawLine(left, y, right, y, gridColor);
    }
}

static void DrawGoal(void)
{
    const Rectangle g = levelInfo.goal;
    const float poleX = g.x + 14.0f;

    DrawRectangle((int)poleX, (int)g.y, 4, (int)g.height, (Color){ 210, 215, 225, 255 });
    DrawTriangle((Vector2){ poleX + 4.0f, g.y },
                 (Vector2){ poleX + 4.0f, g.y + 22.0f },
                 (Vector2){ poleX + 30.0f, g.y + 11.0f },
                 (Color){ 90, 220, 120, 255 });
}

static void DrawHud(void)
{
    DrawRectangle(8, 8, 230, 206, (Color){ 15, 18, 27, 210 });
    DrawText("A / D: Move", 18, 16, 18, RAYWHITE);
    DrawText("SPACE: Jump", 18, 40, 18, RAYWHITE);
    DrawText("J / Click: Attack", 18, 64, 18, RAYWHITE);
    DrawText("R: New level", 18, 88, 18, RAYWHITE);
    DrawText("ESC: Exit", 18, 112, 18, RAYWHITE);
    DrawText(TextFormat("Level %d   Seed %u", levelNumber, currentSeed),
             18, 140, 16, (Color){ 150, 160, 185, 255 });
    DrawText(TextFormat("Enemies left: %d", EnemiesAlive()),
             18, 162, 16, (Color){ 255, 170, 150, 255 });
    const char *effectName = levelInfo.effect == LEVEL_EFFECT_ICE ? "Ice"
                           : levelInfo.effect == LEVEL_EFFECT_WIND ? "Wind"
                           : levelInfo.effect == LEVEL_EFFECT_ACID ? "Acid"
                           : "None";
    DrawText(TextFormat("Terrain: %s", effectName), 18, 184, 16,
             levelInfo.effect == LEVEL_EFFECT_ICE ? (Color){ 125, 225, 255, 255 }
           : levelInfo.effect == LEVEL_EFFECT_WIND ? (Color){ 170, 230, 250, 255 }
           : levelInfo.effect == LEVEL_EFFECT_ACID ? (Color){ 180, 240, 55, 255 }
                                                    : (Color){ 150, 160, 185, 255 });

    /* Health pips. */
    for (int i = 0; i < player.maxHealth; ++i)
    {
        const Rectangle pip = { 250.0f + (float)i * 26.0f, 14.0f, 20.0f, 20.0f };
        if (i < player.health)
        {
            DrawRectangleRec(pip, (Color){ 230, 70, 80, 255 });
        }
        else
        {
            DrawRectangleRec(pip, (Color){ 40, 25, 32, 200 });
        }
        DrawRectangleLinesEx(pip, 2.0f, RAYWHITE);
    }

    /* Goal progress bar along the bottom. */
    const float progress = (player.pos.x - levelInfo.playerStart.x) /
                           (levelInfo.goal.x - levelInfo.playerStart.x);
    const float clamped = progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
    DrawRectangle(SCREEN_WIDTH / 2 - 150, SCREEN_HEIGHT - 20, 300, 8, (Color){ 15, 18, 27, 210 });
    DrawRectangle(SCREEN_WIDTH / 2 - 150, SCREEN_HEIGHT - 20, (int)(300.0f * clamped), 8,
                  (Color){ 90, 220, 120, 255 });

    if (bannerTimer > 0.0f)
    {
        const int w = MeasureText(bannerText, 28);
        DrawText(bannerText, (SCREEN_WIDTH - w) / 2, 60, 28, RAYWHITE);
    }
}

void Game_Init(unsigned int seed)
{
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "My Game");
    SetTargetFPS(TARGET_FPS);

    FollowCamera_Init(&camera, SCREEN_WIDTH, SCREEN_HEIGHT, 1.0f);
    LoadGameAssets();

    if (seed == 0)
    {
        seed = (unsigned int)time(NULL);
    }

    levelNumber = 1;
    LoadLevel(seed);
}

void Game_Update(float dt)
{
    /* Avoid physics instability if a frame takes unusually long. */
    if (dt > 0.05f)
    {
        dt = 0.05f;
    }

    if (bannerTimer > 0.0f)
    {
        bannerTimer -= dt;
    }

    if (IsKeyPressed(KEY_R))
    {
        LoadLevel(NextSeed(currentSeed));
        return;
    }

    bool onIce;
    bool inAcid;
    int windDirection;
    GetPlayerEnvironment(&onIce, &windDirection, &inAcid);
    Player_UpdateWithEnvironment(&player, dt, &level, onIce, windDirection);
    GetPlayerEnvironment(&onIce, &windDirection, &inAcid);
    Player_UpdateAcidDamage(&player, dt, inAcid);

    if (player.onGround && IsSafeSpot(&player))
    {
        checkpoint = player.pos;
    }

    /*
     * The swing is resolved BEFORE enemies act and bullets move, so an enemy
     * killed this frame cannot fire, and a bullet inside the swing is removed
     * before it can reach the player.
     */
    Combat_ResolvePlayerAttack(&player, &level, enemies, LEVEL_MAX_ENEMIES,
                               &projectiles, &effects);

    for (int i = 0; i < LEVEL_MAX_ENEMIES; ++i)
    {
        Enemy_Update(&enemies[i], dt, &level, &player, &projectiles);
    }
    Projectiles_Update(&projectiles, dt, &level, &player);
    Effects_Update(&effects, dt);

    /* Reached the flag: build the next level. */
    if (CheckCollisionRecs(Player_GetRect(&player), levelInfo.goal))
    {
        levelNumber++;
        LoadLevel(NextSeed(currentSeed));
        ShowBanner("Level complete!");
        return;
    }

    /* Fell into a pit: lose a heart and return to the last safe ground. */
    if (player.pos.y > KILL_Y)
    {
        player.health--;
        if (player.health <= 0)
        {
            RestartAfterDeath("You fell - level restarted");
            return;
        }
        Player_Respawn(&player, checkpoint);
        Projectiles_Clear(&projectiles);
    }
    else if (player.health <= 0)
    {
        const char *reason = player.lastDamageWasAcid
            ? "You dissolved - level restarted"
            : (player.lastDamageWasMelee
                ? "You were slain - level restarted"
                : "You were shot - level restarted");
        RestartAfterDeath(reason);
        return;
    }

    FollowCamera_Update(&camera, Player_GetCenter(&player), player.facingRight,
                        LevelSize(), dt);
}

static void DrawScrollingBackground(void)
{
    Texture2D texture = { 0 };
    if (levelInfo.effect == LEVEL_EFFECT_ICE)
    {
        texture = gameAssets.iceBackground;
    }
    else if (levelInfo.effect == LEVEL_EFFECT_WIND)
    {
        texture = gameAssets.windBackground;
    }
    else if (levelInfo.effect == LEVEL_EFFECT_ACID)
    {
        texture = gameAssets.acidBackground;
    }

    if (texture.id == 0)
    {
        return;
    }

    const float scroll = camera.cam.target.x * 0.22f;
    const int baseTile = (int)floorf(scroll / (float)SCREEN_WIDTH);
    const float offset = scroll - (float)baseTile * (float)SCREEN_WIDTH;
    for (int i = -1; i <= 2; ++i)
    {
        const int tileIndex = baseTile + i;
        Rectangle source = { 0.0f, 0.0f, (float)texture.width, (float)texture.height };
        if (tileIndex % 2 != 0)
        {
            source.x = (float)texture.width;
            source.width = -(float)texture.width;
        }
        const Rectangle destination = {
            (float)i * (float)SCREEN_WIDTH - offset,
            0.0f,
            (float)SCREEN_WIDTH,
            (float)SCREEN_HEIGHT
        };
        DrawTexturePro(texture, source, destination, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
}

void Game_Draw(void)
{
    const Rectangle view = FollowCamera_GetView(&camera);

    BeginDrawing();
    ClearBackground((Color){ 24, 27, 38, 255 });
    DrawScrollingBackground();

    BeginMode2D(camera.cam);
        DrawBackgroundGrid(view);
        Tilemap_Draw(&level, view);
        DrawLevelEffects();
        DrawGoal();

        for (int i = 0; i < LEVEL_MAX_ENEMIES; ++i)
        {
            Enemy_Draw(&enemies[i]);
        }
        Projectiles_Draw(&projectiles);
        Player_Draw(&player);
        Effects_Draw(&effects);
    EndMode2D();

    DrawHud();

    EndDrawing();
}

void Game_Shutdown(void)
{
    if (gameAssets.iceBackground.id != 0) UnloadTexture(gameAssets.iceBackground);
    if (gameAssets.windBackground.id != 0) UnloadTexture(gameAssets.windBackground);
    if (gameAssets.acidBackground.id != 0) UnloadTexture(gameAssets.acidBackground);
    UnloadSpriteFrames(gameAssets.playerFrames, PLAYER_FRAME_COUNT);
    UnloadSpriteFrames(gameAssets.meleeEnemyFrames, ENEMY_FRAME_COUNT);
    UnloadSpriteFrames(gameAssets.rangedEnemyFrames, ENEMY_FRAME_COUNT);
    UnloadSpriteFrames(gameAssets.rangedActionFrames, ENEMY_FRAME_COUNT);
    CloseWindow();
}
