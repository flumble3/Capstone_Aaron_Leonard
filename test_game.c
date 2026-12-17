/*
 * Headless tests: no window or GPU needed. Run with `make test`.
 * Built with AddressSanitizer + UBSan so out-of-bounds access in the tilemap,
 * generator or pools aborts the run instead of silently corrupting memory.
 */
#include "levelgen.h"
#include "enemy.h"
#include "projectile.h"
#include "followcam.h"
#include "combat.h"
#include "effects.h"
#include "animation.h"
#include "player.h"
#include "tilemap.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0;
static int failures = 0;

#define CHECK(cond, ...)                                              \
    do {                                                              \
        checks++;                                                     \
        if (!(cond)) {                                                \
            failures++;                                               \
            printf("  FAIL line %d: ", __LINE__);                     \
            printf(__VA_ARGS__);                                      \
            printf("\n");                                             \
        }                                                             \
    } while (0)

#define DT (1.0f / 60.0f)
#define PW 26.0f
#define PH 44.0f
#define FLOOR_ROW 22

static Tilemap g_map;   /* ~30 KB: keep off the stack */
static LevelInfo g_info;

/* ---------- helpers ---------- */

static bool RectHitsSolid(const Tilemap *m, float x, float y, float w, float h)
{
    const int x0 = (int)floorf(x / TILE_SIZE);
    const int x1 = (int)floorf((x + w - 0.01f) / TILE_SIZE);
    const int y0 = (int)floorf(y / TILE_SIZE);
    const int y1 = (int)floorf((y + h - 0.01f) / TILE_SIZE);
    for (int ty = y0; ty <= y1; ++ty)
        for (int tx = x0; tx <= x1; ++tx)
            if (Tilemap_IsSolid(m, tx, ty)) return true;
    return false;
}

static void MakeFlatMap(Tilemap *m)
{
    Tilemap_Clear(m);
    for (int y = 0; y < TILEMAP_HEIGHT; ++y)
    {
        Tilemap_SetSolid(m, 0, y);
        Tilemap_SetSolid(m, TILEMAP_WIDTH - 1, y);
    }
    for (int x = 0; x < TILEMAP_WIDTH; ++x)
        for (int y = FLOOR_ROW; y < TILEMAP_HEIGHT; ++y)
            Tilemap_SetSolid(m, x, y);
}

static void MakePlayerAt(Player *p, float feetX, float feetY)
{
    Player_Init(p, (Vector2){ feetX - PW * 0.5f, feetY - PH }, (Vector2){ PW, PH });
}

/*
 * A simple bot that plays like a sensible human: run right, jump at walls and
 * real gaps, and walk (not sprint) off ledges it intends to drop down from so
 * it does not fly past its landing spot.
 */
typedef struct { bool reached; bool fell; float time; } BotResult;

static BotResult RunBot(const Tilemap *m, Vector2 startFeet, float goalX)
{
    BotResult r = { false, false, 0.0f };
    Player p;
    MakePlayerAt(&p, startFeet.x, startFeet.y);
    bool dropping = false;      /* currently stepping down a ledge */

    for (int step = 0; step < 60 * 120; ++step)
    {
        const float front = p.pos.x + p.size.x;
        const float feet = p.pos.y + p.size.y;

        p.vel.x = dropping ? 60.0f : p.moveSpeed;

        if (p.onGround)
        {
            /* Distance (in tiles) down to the next floor ahead; -1 = none within 3. */
            int floorDepth = -1;
            for (int k = 0; k <= 3 && floorDepth < 0; ++k)
                if (Tilemap_IsSolidAt(m, front + 2.0f, feet + 2.0f + 32.0f * (float)k))
                    floorDepth = k;

            const bool wall = Tilemap_IsSolidAt(m, front + 2.0f, feet - 4.0f);

            dropping = (floorDepth > 0);                 /* a step down, not a gap */
            if (dropping) p.vel.x = 60.0f;

            if (wall || floorDepth < 0)                  /* wall, or a real gap     */
            {
                p.vel.x = p.moveSpeed;
                dropping = false;
                p.vel.y = -p.jumpVelocity;               /* full-height jump        */
                p.onGround = false;
            }
        }

        ApplyGravity(&p.vel, p.gravity, p.maxFallSpeed, DT);
        MoveAndCollide(&p.pos, &p.vel, p.size, m, DT, &p.onGround);

        r.time += DT;
        if (p.pos.y > TILEMAP_HEIGHT * TILE_SIZE + 100) { r.fell = true; return r; }
        if (p.pos.x >= goalX) { r.reached = true; return r; }
    }
    return r;
}

/* ---------- tests ---------- */

static void TestLevelInvariants(void)
{
    printf("[1] Level generation invariants (2000 seeds)\n");
    int minEnemies = 9999, maxEnemies = 0;
    long totalEnemies = 0;
    int levelsWithIce = 0, levelsWithWind = 0, levelsWithAcid = 0, levelsWithoutEffects = 0;
    int rangedEnemies = 0, meleeEnemies = 0;

    for (unsigned int seed = 1; seed <= 2000; ++seed)
    {
        Level_Generate(&g_map, &g_info, seed);
        const Tilemap *m = &g_map;
        const LevelInfo *in = &g_info;

        CHECK(in->effect >= LEVEL_EFFECT_NONE && in->effect <= LEVEL_EFFECT_ACID,
              "seed %u: invalid level effect %d", seed, (int)in->effect);
        CHECK(in->effectZoneCount >= 0 && in->effectZoneCount <= LEVEL_MAX_EFFECT_ZONES,
              "seed %u: invalid effect zone count %d", seed, in->effectZoneCount);
        if (in->effect == LEVEL_EFFECT_NONE)
        {
            levelsWithoutEffects++;
            CHECK(in->effectZoneCount == 0, "seed %u: effect-free level has zones", seed);
        }
        else if (in->effect == LEVEL_EFFECT_ICE)
        {
            levelsWithIce++;
            CHECK(in->effectZoneCount > 0, "seed %u: ice level has no ice zones", seed);
        }
        else if (in->effect == LEVEL_EFFECT_WIND)
        {
            levelsWithWind++;
            CHECK(in->effectZoneCount > 0, "seed %u: wind level has no wind zones", seed);
        }
        else if (in->effect == LEVEL_EFFECT_ACID)
        {
            levelsWithAcid++;
            CHECK(in->effectZoneCount > 0, "seed %u: acid level has no acid pools", seed);
        }
        for (int i = 0; i < in->effectZoneCount; ++i)
        {
            const LevelEffectZone *zone = &in->effectZones[i];
            CHECK(zone->bounds.x >= 0.0f && zone->bounds.x + zone->bounds.width <= TILEMAP_WIDTH * TILE_SIZE,
                  "seed %u zone %d extends outside the map", seed, i);
            if (in->effect == LEVEL_EFFECT_WIND)
            {
                CHECK(zone->windDirection == -1 || zone->windDirection == 1,
                      "seed %u wind zone %d has invalid direction", seed, i);
            }
            else
            {
                CHECK(zone->windDirection == 0,
                      "seed %u non-wind zone has a wind direction", seed);
                if (in->effect == LEVEL_EFFECT_ICE)
                {
                    CHECK(zone->bounds.height == TILE_SIZE &&
                          Tilemap_IsSolidAt(m, zone->bounds.x + zone->bounds.width * 0.5f,
                                            zone->bounds.y + 2.0f),
                          "seed %u ice zone is not placed on solid ground", seed);
                }
                else
                {
                    const int poolTileX = (int)(zone->bounds.x / TILE_SIZE +
                                                 zone->bounds.width / (2.0f * TILE_SIZE));
                    const int poolSurfaceRow = (int)((zone->bounds.y + zone->bounds.height -
                                                      (float)TILE_SIZE) / TILE_SIZE);
                    CHECK(zone->bounds.width >= 2.0f * TILE_SIZE &&
                          zone->bounds.width <= 4.0f * TILE_SIZE &&
                          zone->bounds.height == (float)TILE_SIZE + 10.0f &&
                          !Tilemap_IsSolid(m, poolTileX, poolSurfaceRow) &&
                          Tilemap_IsSolid(m, poolTileX, poolSurfaceRow + 1),
                          "seed %u acid pool is not a one-tile gap above solid ground", seed);
                }
            }
        }

        bool wallsOk = true;
        for (int y = 0; y < TILEMAP_HEIGHT; ++y)
            if (!Tilemap_IsSolid(m, 0, y) || !Tilemap_IsSolid(m, TILEMAP_WIDTH - 1, y)) wallsOk = false;
        CHECK(wallsOk, "seed %u: side walls incomplete", seed);

        CHECK(!RectHitsSolid(m, in->playerStart.x - PW / 2, in->playerStart.y - PH, PW, PH),
              "seed %u: player spawns inside a tile", seed);
        CHECK(Tilemap_IsSolidAt(m, in->playerStart.x, in->playerStart.y + 2.0f),
              "seed %u: player spawns with no ground below", seed);

        CHECK(in->enemyCount >= 0 && in->enemyCount <= LEVEL_MAX_ENEMIES,
              "seed %u: bad enemy count %d", seed, in->enemyCount);

        for (int i = 0; i < in->enemyCount; ++i)
        {
            CHECK(in->enemyTypes[i] == ENEMY_RANGED || in->enemyTypes[i] == ENEMY_MELEE,
                  "seed %u enemy %d has invalid type", seed, i);
            if (in->enemyTypes[i] == ENEMY_MELEE) meleeEnemies++;
            else rangedEnemies++;

            const Vector2 f = in->enemySpawns[i];
            CHECK(!RectHitsSolid(m, f.x - 14.0f, f.y - 40.0f, 28.0f, 40.0f),
                  "seed %u enemy %d spawns inside a tile", seed, i);
            if (in->effect == LEVEL_EFFECT_ACID)
            {
                const Rectangle enemyBounds = { f.x - 14.0f, f.y - 40.0f, 28.0f, 40.0f };
                for (int zoneIndex = 0; zoneIndex < in->effectZoneCount; ++zoneIndex)
                {
                    CHECK(!CheckCollisionRecs(enemyBounds, in->effectZones[zoneIndex].bounds),
                          "seed %u enemy %d spawns in an acid pool", seed, i);
                }
            }
            CHECK(Tilemap_IsSolidAt(m, f.x, f.y + 2.0f),
                  "seed %u enemy %d spawns over empty space", seed, i);
            CHECK(f.x - in->playerStart.x >= 16 * TILE_SIZE,
                  "seed %u enemy %d spawns too close to the player start", seed, i);
        }

        CHECK(!RectHitsSolid(m, in->goal.x, in->goal.y, in->goal.width, in->goal.height),
              "seed %u: goal is inside a tile", seed);
        CHECK(Tilemap_IsSolidAt(m, in->goal.x + 16.0f, in->goal.y + in->goal.height + 2.0f),
              "seed %u: goal floats above empty space", seed);

        if (in->enemyCount < minEnemies) minEnemies = in->enemyCount;
        if (in->enemyCount > maxEnemies) maxEnemies = in->enemyCount;
        totalEnemies += in->enemyCount;
    }

    printf("    enemies per level: min %d, max %d, avg %.1f\n",
           minEnemies, maxEnemies, (double)totalEnemies / 2000.0);
    printf("    effects across seeds: %d ice, %d wind, %d acid, %d none\n",
           levelsWithIce, levelsWithWind, levelsWithAcid, levelsWithoutEffects);
    CHECK(minEnemies >= 3, "some level has fewer than 3 enemies (%d)", minEnemies);
    CHECK(levelsWithIce > 0 && levelsWithWind > 0 && levelsWithAcid > 0 &&
          levelsWithoutEffects == 0,
          "seed range should produce ice, wind, and acid levels with no effect-free levels");
    CHECK(meleeEnemies > 0 && rangedEnemies > 0,
          "generated levels should include both melee and ranged enemies");
}

static void TestDeterminism(void)
{
    printf("[2] Determinism\n");
    static Tilemap a, b;
    static LevelInfo ia, ib;
    Level_Generate(&a, &ia, 424242);
    Level_Generate(&b, &ib, 424242);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0, "same seed produced different tiles");
    CHECK(ia.enemyCount == ib.enemyCount &&
          memcmp(ia.enemySpawns, ib.enemySpawns, sizeof(Vector2) * (size_t)ia.enemyCount) == 0 &&
          memcmp(ia.enemyTypes, ib.enemyTypes, sizeof(EnemyType) * (size_t)ia.enemyCount) == 0,
          "same seed produced different enemies");
    CHECK(ia.effect == ib.effect && ia.effectZoneCount == ib.effectZoneCount &&
          memcmp(ia.effectZones, ib.effectZones,
                 sizeof(LevelEffectZone) * (size_t)ia.effectZoneCount) == 0,
          "same seed produced different environmental effects");

    Level_Generate(&b, &ib, 424243);
    CHECK(memcmp(&a, &b, sizeof(a)) != 0, "different seeds produced identical levels");
}

static void TestBotCompletesLevels(void)
{
    printf("[3] Level completable by a simple bot (500 seeds)\n");
    int failed = 0;
    float worstTime = 0.0f;

    for (unsigned int seed = 1; seed <= 500; ++seed)
    {
        Level_Generate(&g_map, &g_info, seed);
        BotResult r = RunBot(&g_map, g_info.playerStart, g_info.goal.x);
        if (!r.reached)
        {
            failed++;
            if (failed <= 5)
                printf("    seed %u: bot %s\n", seed, r.fell ? "fell into a pit" : "timed out");
        }
        else if (r.time > worstTime) worstTime = r.time;
    }
    printf("    %d/500 failed; slowest successful run %.1fs\n", failed, (double)worstTime);
    CHECK(failed == 0, "%d levels were not completable by the bot", failed);
}

static void TestPlatformReach(void)
{
    printf("[4] Floating platform reachability (3 tiles up vs 4 tiles up)\n");
    const int platCol = 20;
    float feetY = FLOOR_ROW * TILE_SIZE;

    for (int rise = 3; rise <= 4; ++rise)
    {
        MakeFlatMap(&g_map);
        for (int x = platCol; x < platCol + 5; ++x)
            Tilemap_SetSolid(&g_map, x, FLOOR_ROW - rise);

        int ok = 0, total = 0, okInWindow = 0, totalInWindow = 0;
        int firstOk = -1, lastOk = -1;
        for (int d = 40; d <= 200; d += 10)
        {
            Player p;
            MakePlayerAt(&p, platCol * TILE_SIZE - d - PW * 0.5f, feetY);
            /* settle on the floor */
            for (int i = 0; i < 10; ++i)
            {
                ApplyGravity(&p.vel, p.gravity, p.maxFallSpeed, DT);
                MoveAndCollide(&p.pos, &p.vel, p.size, &g_map, DT, &p.onGround);
            }
            p.vel.y = -p.jumpVelocity;
            p.onGround = false;

            bool landedOnPlatform = false;
            for (int i = 0; i < 120 && !landedOnPlatform; ++i)
            {
                p.vel.x = p.moveSpeed;
                ApplyGravity(&p.vel, p.gravity, p.maxFallSpeed, DT);
                MoveAndCollide(&p.pos, &p.vel, p.size, &g_map, DT, &p.onGround);
                if (p.onGround && fabsf((p.pos.y + p.size.y) - (float)((FLOOR_ROW - rise) * TILE_SIZE)) < 0.5f)
                    landedOnPlatform = true;
            }
            total++;
            if (landedOnPlatform) { ok++; if (firstOk < 0) firstOk = d; lastOk = d; }
            if (d >= 60 && d <= 130) { totalInWindow++; if (landedOnPlatform) okInWindow++; }
        }
        if (ok > 0)
            printf("    rise %d: reachable from run-ups of %d-%d px (a %d px window)\n", rise, firstOk, lastOk, lastOk - firstOk + 10);
        else
            printf("    rise %d: not reachable from any run-up\n", rise);
        /* Jumping from further back than ~145px lands short: that is expected. */
        if (rise == 3) CHECK(okInWindow == totalInWindow, "3-tile platform missed from a sensible 60-130px run-up (%d/%d)", okInWindow, totalInWindow);
        else           CHECK(ok == 0, "4-tile platform unexpectedly reachable (%d/%d)", ok, total);
    }
}

static int ActiveShots(const ProjectilePool *pool)
{
    int n = 0;
    for (int i = 0; i < MAX_PROJECTILES; ++i) if (pool->items[i].active) n++;
    return n;
}

static void TestEnemySpotsAndShoots(void)
{
    printf("[5] Enemy: wanders, spots the player, shoots\n");
    static ProjectilePool pool;
    Enemy e; Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    MakeFlatMap(&g_map);
    Projectiles_Clear(&pool);
    Enemy_Init(&e, (Vector2){ 1000.0f, floorY }, 5);
    e.dir = 1;
    MakePlayerAt(&p, 1250.0f, floorY);

    CHECK(e.state == ENEMY_WANDER, "enemy should start wandering");
    CHECK(Enemy_CanSeePlayer(&e, &g_map, &p), "enemy facing a clear player at 250px should see them");

    /* Out of range: must keep wandering and never fire. */
    MakePlayerAt(&p, 1900.0f, floorY);
    e.dir = 1;
    CHECK(!Enemy_CanSeePlayer(&e, &g_map, &p), "player at 900px should be out of sight range");

    /* Wandering moves it. */
    float startX = e.pos.x, minX = e.pos.x, maxX = e.pos.x;
    for (int i = 0; i < 60 * 12; ++i)
    {
        Enemy_Update(&e, DT, &g_map, &p, &pool);
        if (e.pos.x < minX) minX = e.pos.x;
        if (e.pos.x > maxX) maxX = e.pos.x;
    }
    CHECK(e.state == ENEMY_WANDER, "enemy engaged a player that was out of range");
    CHECK(maxX - minX > 20.0f, "wandering enemy barely moved (%.1f px) from %.0f", (double)(maxX - minX), (double)startX);
    CHECK(ActiveShots(&pool) == 0, "enemy fired without seeing the player");

    /* Player appears in front within range. */
    MakePlayerAt(&p, e.pos.x + e.size.x * 0.5f + 280.0f, floorY);
    e.dir = 1;
    bool sawAlert = false, sawShoot = false;
    int firstShotFrame = -1;
    int shotsSeen = 0;
    p.health = p.maxHealth = 50;     /* so damage can't end the test early */
    for (int i = 0; i < 60 * 6; ++i)
    {
        Player_Update(&p, DT, &g_map);
        const int before = ActiveShots(&pool);
        Enemy_Update(&e, DT, &g_map, &p, &pool);
        if (ActiveShots(&pool) > before) { shotsSeen++; if (firstShotFrame < 0) firstShotFrame = i; }
        if (e.state == ENEMY_ALERT) sawAlert = true;
        if (e.state == ENEMY_SHOOT) sawShoot = true;
        Projectiles_Update(&pool, DT, &g_map, &p);
    }
    CHECK(sawAlert, "enemy never entered ALERT");
    CHECK(sawShoot, "enemy never entered SHOOT");
    CHECK(shotsSeen >= 3, "expected several shots in 6s, saw %d", shotsSeen);
    CHECK(firstShotFrame >= 20 && firstShotFrame <= 60,
          "first shot should come after the ~0.45s reaction delay (frame %d)", firstShotFrame);
    CHECK(p.health == 0, "a single enemy shot should kill an idle player (health %d)", p.health);
    printf("    first shot at frame %d, %d shots fired in 6s, player health %d (one shot is lethal)\n",
           firstShotFrame, shotsSeen, p.health);
}

static void TestMeleeEnemy(void)
{
    printf("[6a] Melee enemy chases, closes distance, and damages in range\n");
    MakeFlatMap(&g_map);
    ProjectilePool pool;
    Projectiles_Clear(&pool);
    Enemy e;
    Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    Enemy_InitAsType(&e, (Vector2){ 500.0f, floorY }, 17, ENEMY_MELEE);
    e.dir = 1;
    MakePlayerAt(&p, 740.0f, floorY);
    p.onGround = true;
    p.health = p.maxHealth = 5;

    Enemy_Update(&e, DT, &g_map, &p, &pool);
    CHECK(e.state == ENEMY_CHASE, "melee enemy should chase after spotting the player");
    const float initialDistance = p.pos.x - e.pos.x;
    for (int i = 0; i < 60 * 3 && p.health == p.maxHealth; ++i)
    {
        Player_Update(&p, DT, &g_map);
        Enemy_Update(&e, DT, &g_map, &p, &pool);
    }
    CHECK(p.health == p.maxHealth - 1,
          "melee attack should deal exactly one point of damage (health %d)", p.health);
    CHECK(e.type == ENEMY_MELEE, "melee enemy type changed while chasing");
    CHECK(e.pos.x > 500.0f && e.pos.x - 500.0f < initialDistance,
          "melee enemy did not close the gap (x=%.1f)", (double)e.pos.x);
    CHECK(ActiveShots(&pool) == 0, "melee enemy should not fire projectiles");
}

static void TestMeleeEnemyJumpsAndKeepsChasing(void)
{
    printf("[6b] Melee enemy jumps obstacles and continues pursuit\n");
    MakeFlatMap(&g_map);
    for (int y = FLOOR_ROW - 3; y < FLOOR_ROW; ++y)
    {
        Tilemap_SetSolid(&g_map, 18, y);
    }

    ProjectilePool pool;
    Projectiles_Clear(&pool);
    Enemy e;
    Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    Enemy_InitAsType(&e, (Vector2){ 500.0f, floorY }, 29, ENEMY_MELEE);
    e.state = ENEMY_CHASE;
    MakePlayerAt(&p, 900.0f, floorY);
    p.onGround = true;
    p.health = p.maxHealth = 5;

    bool sawJump = false;
    for (int i = 0; i < 60 * 4; ++i)
    {
        Enemy_Update(&e, DT, &g_map, &p, &pool);
        if (e.vel.y < 0.0f)
        {
            sawJump = true;
        }
    }

    CHECK(sawJump, "melee enemy did not jump the wall during chase");
    CHECK(e.state == ENEMY_CHASE, "melee enemy gave up chase behind a wall (state %d)", (int)e.state);
    CHECK(e.pos.x > 610.0f, "melee enemy did not cross the wall (x=%.1f)", (double)e.pos.x);
}

static void TestEnemyAvoidsGap(void)
{
    printf("[6c] Wandering enemies avoid acid-pool gaps\n");
    MakeFlatMap(&g_map);
    const int poolStartTile = 15;
    for (int x = poolStartTile; x < poolStartTile + 3; ++x)
    {
        g_map.tiles[FLOOR_ROW][x] = TILE_EMPTY;
    }

    ProjectilePool pool;
    Projectiles_Clear(&pool);
    Enemy e;
    Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;
    const float startCenterX = poolStartTile * TILE_SIZE - 14.0f;
    Enemy_InitAsType(&e, (Vector2){ startCenterX, floorY }, 31, ENEMY_MELEE);
    e.dir = 1;
    e.onGround = true;
    MakePlayerAt(&p, 1800.0f, floorY);

    Enemy_Update(&e, DT, &g_map, &p, &pool);
    CHECK(e.dir == -1, "enemy did not turn away from the acid gap");
    CHECK(e.pos.x < startCenterX - e.size.x * 0.5f,
          "enemy moved onto the acid gap instead of away from it");
}

static void TestEnemyLineOfSight(void)
{
    printf("[6] Enemy: walls block sight; gives up when sight is lost\n");
    static ProjectilePool pool;
    Enemy e; Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    MakeFlatMap(&g_map);
    for (int y = FLOOR_ROW - 6; y < FLOOR_ROW; ++y) Tilemap_SetSolid(&g_map, 34, y);  /* wall at x=1088 */

    Projectiles_Clear(&pool);
    Enemy_Init(&e, (Vector2){ 1000.0f, floorY }, 9);
    e.dir = 1;
    MakePlayerAt(&p, 1250.0f, floorY);
    CHECK(!Enemy_CanSeePlayer(&e, &g_map, &p), "enemy saw the player through a wall");

    p.health = p.maxHealth = 50;
    e.dir = 1;
    for (int i = 0; i < 60 * 3; ++i)
    {
        e.dir = (i < 5) ? 1 : e.dir;
        Enemy_Update(&e, DT, &g_map, &p, &pool);
        Projectiles_Update(&pool, DT, &g_map, &p);
        CHECK(e.state == ENEMY_WANDER, "enemy engaged through a wall (frame %d)", i);
        if (e.state != ENEMY_WANDER) break;
    }
    CHECK(p.health == p.maxHealth, "player was hurt through a wall");

    /* Engage, then hide behind the wall: it should give up and wander again. */
    MakeFlatMap(&g_map);
    for (int y = FLOOR_ROW - 6; y < FLOOR_ROW; ++y) Tilemap_SetSolid(&g_map, 34, y);
    Enemy_Init(&e, (Vector2){ 1000.0f, floorY }, 11);
    e.dir = 1;
    MakePlayerAt(&p, 1060.0f, floorY);               /* same side of the wall */
    p.health = p.maxHealth = 50;
    for (int i = 0; i < 60; ++i) { Enemy_Update(&e, DT, &g_map, &p, &pool); }
    CHECK(e.state == ENEMY_SHOOT, "enemy should be shooting a visible player (state %d)", (int)e.state);

    MakePlayerAt(&p, 1250.0f, floorY);               /* now behind the wall */
    for (int i = 0; i < 60 * 3; ++i) { Enemy_Update(&e, DT, &g_map, &p, &pool); }
    CHECK(e.state == ENEMY_WANDER, "enemy never gave up after losing sight (state %d)", (int)e.state);

    /* Cone of vision: behind is blind, unless very close. */
    MakeFlatMap(&g_map);
    Enemy_Init(&e, (Vector2){ 1000.0f, floorY }, 3);
    e.dir = 1;
    MakePlayerAt(&p, 800.0f, floorY);
    CHECK(!Enemy_CanSeePlayer(&e, &g_map, &p), "enemy saw the player directly behind it at 200px");
    MakePlayerAt(&p, 940.0f, floorY);
    CHECK(Enemy_CanSeePlayer(&e, &g_map, &p), "enemy should sense a player right behind it at 60px");
}

static void TestEnemyStaysOnLedge(void)
{
    printf("[7] Enemy: never walks off a ledge (4 islands, 5 minutes each)\n");
    static ProjectilePool pool;
    Projectiles_Clear(&pool);
    Player p;
    MakePlayerAt(&p, 7000.0f, 600.0f);   /* far away, irrelevant */

    for (int isl = 0; isl < 4; ++isl)
    {
        Tilemap_Clear(&g_map);
        const int len = 6 + isl;
        for (int x = 10; x < 10 + len; ++x)
            for (int y = FLOOR_ROW; y < TILEMAP_HEIGHT; ++y) Tilemap_SetSolid(&g_map, x, y);
        for (int y = 0; y < TILEMAP_HEIGHT; ++y) { Tilemap_SetSolid(&g_map, 0, y); Tilemap_SetSolid(&g_map, TILEMAP_WIDTH - 1, y); }

        Enemy e;
        Enemy_Init(&e, (Vector2){ (10 + len / 2.0f) * TILE_SIZE, FLOOR_ROW * TILE_SIZE }, 100u + (unsigned)isl);
        float minX = 1e9f, maxX = -1e9f;
        for (int i = 0; i < 60 * 300; ++i)
        {
            Enemy_Update(&e, DT, &g_map, &p, &pool);
            if (!e.active) break;
            if (e.pos.x < minX) minX = e.pos.x;
            if (e.pos.x + e.size.x > maxX) maxX = e.pos.x + e.size.x;
        }
        CHECK(e.active && fabsf(e.pos.y + e.size.y - FLOOR_ROW * TILE_SIZE) < 1.0f,
              "island %d: enemy fell off", isl);
        CHECK(minX >= 10 * TILE_SIZE - 0.5f && maxX <= (10 + len) * TILE_SIZE + 0.5f,
              "island %d: enemy left the island [%.0f..%.0f]", isl, (double)minX, (double)maxX);
        CHECK(maxX - minX > 2 * TILE_SIZE, "island %d: enemy barely patrolled (%.0f px)", isl, (double)(maxX - minX));
    }
}

static void TestProjectiles(void)
{
    printf("[8] Projectiles and player damage\n");
    static ProjectilePool pool;
    Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    /* Fast shot must not tunnel through a 1-tile wall. */
    MakeFlatMap(&g_map);
    for (int y = FLOOR_ROW - 4; y < FLOOR_ROW; ++y) Tilemap_SetSolid(&g_map, 30, y);
    MakePlayerAt(&p, 1400.0f, floorY);
    Projectiles_Clear(&pool);
    Projectile_Spawn(&pool, (Vector2){ 800.0f, floorY - 40.0f }, (Vector2){ 3000.0f, 0.0f });
    for (int i = 0; i < 30; ++i) Projectiles_Update(&pool, 0.05f, &g_map, &p);
    CHECK(p.health == p.maxHealth, "fast projectile tunnelled through a wall and hit the player");
    CHECK(ActiveShots(&pool) == 0, "projectile survived hitting a wall");

    /* One direct hit is lethal, whatever the player's health was. */
    MakeFlatMap(&g_map);
    MakePlayerAt(&p, 1000.0f, floorY);
    Projectiles_Clear(&pool);
    Projectile_Spawn(&pool, (Vector2){ 900.0f, floorY - 22.0f }, (Vector2){ 340.0f, 0.0f });
    for (int i = 0; i < 60; ++i) { Player_Update(&p, DT, &g_map); Projectiles_Update(&pool, DT, &g_map, &p); }
    CHECK(p.health == 0, "one shot should be lethal (health %d/%d)", p.health, p.maxHealth);
    CHECK(ActiveShots(&pool) == 0, "the shot that killed the player should be consumed");

    MakePlayerAt(&p, 1000.0f, floorY);
    p.health = 2;                                  /* damaged player: still one shot */
    Projectiles_Clear(&pool);
    Projectile_Spawn(&pool, (Vector2){ 900.0f, floorY - 22.0f }, (Vector2){ 340.0f, 0.0f });
    for (int i = 0; i < 60; ++i) { Player_Update(&p, DT, &g_map); Projectiles_Update(&pool, DT, &g_map, &p); }
    CHECK(p.health == 0, "a shot must kill even a partly damaged player (health %d)", p.health);

    /* Respawn grace: shots pass through instead of killing. */
    MakePlayerAt(&p, 1000.0f, floorY);
    Player_Respawn(&p, p.pos);
    Projectiles_Clear(&pool);
    Projectile_Spawn(&pool, (Vector2){ 900.0f, floorY - 22.0f }, (Vector2){ 340.0f, 0.0f });
    for (int i = 0; i < 30; ++i) { Player_Update(&p, DT, &g_map); Projectiles_Update(&pool, DT, &g_map, &p); }
    CHECK(p.health == p.maxHealth, "shot should pass through a freshly respawned (invincible) player");

    /* Player_TakeDamage contract. */
    MakePlayerAt(&p, 1000.0f, floorY);
    CHECK(Player_TakeDamage(&p, 1), "first hit should apply");
    CHECK(!Player_TakeDamage(&p, 1), "second immediate hit must be ignored");
    for (int i = 0; i < 90; ++i) Player_Update(&p, DT, &g_map);
    CHECK(p.invincibleTimer == 0.0f, "invincibility never expired");
    CHECK(Player_TakeDamage(&p, 100), "hit after i-frames should apply");
    CHECK(p.health == 0, "health must clamp at 0 (got %d)", p.health);
    CHECK(!Player_TakeDamage(&p, 1), "dead player cannot be damaged further");

    /* Pool exhaustion is handled, not a crash. */
    Projectiles_Clear(&pool);
    int spawned = 0;
    for (int i = 0; i < MAX_PROJECTILES + 20; ++i)
        if (Projectile_Spawn(&pool, (Vector2){ 0, 0 }, (Vector2){ 1, 0 })) spawned++;
    CHECK(spawned == MAX_PROJECTILES, "pool should hold exactly %d shots, held %d", MAX_PROJECTILES, spawned);
}

static void TestPlayerStillWorks(void)
{
    printf("[9] Player physics unchanged: lands, stands, jumps\n");
    Player p;
    MakeFlatMap(&g_map);
    MakePlayerAt(&p, 500.0f, FLOOR_ROW * TILE_SIZE - 200.0f);
    for (int i = 0; i < 120; ++i) Player_Update(&p, DT, &g_map);
    CHECK(p.onGround, "player never landed");
    CHECK(fabsf(p.pos.y + p.size.y - FLOOR_ROW * TILE_SIZE) < 0.1f, "player not resting on floor (%.2f)", (double)(p.pos.y + p.size.y));
    CHECK(p.health == p.maxHealth, "fresh player should have full health");
}

static void TestAcidDamage(void)
{
    printf("[9b] Acid pools damage on contact and once per second while exposed\n");
    Player p;
    MakePlayerAt(&p, 500.0f, FLOOR_ROW * TILE_SIZE);

    Player_UpdateAcidDamage(&p, DT, true);
    CHECK(p.health == p.maxHealth - 1 && p.lastDamageWasAcid,
          "contact with acid should immediately deal one heart");
    Player_UpdateAcidDamage(&p, 0.5f, true);
    CHECK(p.health == p.maxHealth - 1, "acid should not damage again before one second");
    Player_UpdateAcidDamage(&p, 0.5f, true);
    CHECK(p.health == p.maxHealth - 2, "continuous acid exposure should deal one heart per second");
    Player_UpdateAcidDamage(&p, 0.5f, false);
    Player_UpdateAcidDamage(&p, DT, true);
    CHECK(p.health == p.maxHealth - 3,
          "re-entering acid should immediately deal damage again");
}

static void TestTerrainMovement(void)
{
    printf("[9a] Ice preserves momentum; wind pushes both directions\n");
    MakeFlatMap(&g_map);
    Player p;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    MakePlayerAt(&p, 500.0f, floorY);
    p.onGround = true;
    p.vel.x = 300.0f;
    const float startX = p.pos.x;
    Player_UpdateWithEnvironment(&p, 0.1f, &g_map, true, 0);
    CHECK(p.vel.x > 200.0f && p.vel.x < 300.0f,
          "ice should gradually reduce horizontal speed (%.1f)", (double)p.vel.x);
    CHECK(p.pos.x > startX, "player should slide forward on ice after releasing movement");
    for (int i = 0; i < 70; ++i)
    {
        Player_UpdateWithEnvironment(&p, DT, &g_map, true, 0);
    }
    CHECK(fabsf(p.vel.x) < 0.01f,
          "ice friction should eventually stop the player (%.1f)", (double)p.vel.x);

    MakePlayerAt(&p, 500.0f, floorY);
    p.onGround = true;
    Player_UpdateWithEnvironment(&p, 0.1f, &g_map, false, 1);
    CHECK(p.vel.x > 39.0f && p.vel.x < 55.0f && p.pos.x > 500.0f - PW * 0.5f,
          "rightward wind should provide a slightly stronger but controlled push (speed %.1f)",
          (double)p.vel.x);

    MakePlayerAt(&p, 500.0f, floorY);
    p.onGround = true;
    Player_UpdateWithEnvironment(&p, 0.1f, &g_map, false, -1);
    CHECK(p.vel.x < 0.0f && p.pos.x < 500.0f - PW * 0.5f,
          "leftward wind should push the player backward");
}

static void TestSpriteAnimation(void)
{
    printf("[10a] Sprite animation clips advance and loop without loaded assets\n");
    SpriteAnimation animation;
    SpriteAnimation_Init(&animation);
    CHECK(SpriteAnimation_SetSheet(&animation, (Texture2D){ 1, 128, 32, 1, 0 }, 32, 32),
          "valid sprite sheet was rejected");
    CHECK(SpriteAnimation_SetClip(&animation, ANIMATION_IDLE, 0, 1, 1.0f, true),
          "idle animation clip was rejected");
    CHECK(SpriteAnimation_SetClip(&animation, ANIMATION_RUN, 0, 4, 10.0f, true),
          "run animation clip was rejected");
    CHECK(!SpriteAnimation_SetClip(&animation, ANIMATION_ATTACK, 3, 2, 10.0f, true),
          "clip exceeding sprite sheet bounds was accepted");
    CHECK(!SpriteAnimation_SetClip(&animation, ANIMATION_ATTACK, 2, 3, 10.0f, true),
          "clip crossing a sprite row was accepted");
    CHECK(SpriteAnimation_SetSheetGrid(&animation, 1,
                                       (Texture2D){ 2, 1103, 735, 1, 0 }, 10, 5),
          "valid uneven sprite grid was rejected");
    CHECK(fabsf(animation.frameSizes[1].x - 110.3f) < 0.01f &&
          fabsf(animation.frameSizes[1].y - 147.0f) < 0.01f,
          "uneven sprite grid did not derive exact frame sizes");
    CHECK(!SpriteAnimation_SetSheetGrid(&animation, 2,
                                        (Texture2D){ 3, 1103, 735, 1, 0 }, 0, 5),
          "sprite grid with no columns was accepted");
    Texture2D splitFrames[2] = {
        { 4, 110, 147, 1, 0 },
        { 5, 110, 147, 1, 0 }
    };
    CHECK(SpriteAnimation_SetFramesAt(&animation, 2, splitFrames, 2, 1),
          "valid individually split animation frames were rejected");
    CHECK(animation.frameTextures[2] == splitFrames &&
          animation.columns[2] == 2 && animation.rows[2] == 1,
          "animation did not retain individual frame textures");
    CHECK(SpriteAnimation_SetClipOnSheet(&animation, ANIMATION_SHOOT, 2, 0, 2,
                                         8.0f, true),
          "clip backed by individual frame textures was rejected");
    SpriteAnimation_SetState(&animation, ANIMATION_SHOOT);
    SpriteAnimation_Update(&animation, 0.125f);
    CHECK(animation.frame == 1 &&
          animation.frameTextures[animation.clips[ANIMATION_SHOOT].sheetIndex]
                                  [animation.clips[ANIMATION_SHOOT].firstFrame + animation.frame].id == 5,
          "animation did not advance to the next standalone frame texture");
    splitFrames[1].id = 0;
    CHECK(!SpriteAnimation_SetFramesAt(&animation, 2, splitFrames, 2, 1),
          "incomplete individual frame set was accepted");
    CHECK(SpriteAnimation_SetSheetAt(&animation, 1,
                                     (Texture2D){ 2, 64, 64, 1, 0 }, 32, 32),
          "valid second sprite sheet was rejected");
    CHECK(SpriteAnimation_SetClipOnSheet(&animation, ANIMATION_SHOOT, 1, 2, 2,
                                         8.0f, false),
          "clip on a second sprite sheet was rejected");
    CHECK(animation.clips[ANIMATION_SHOOT].sheetIndex == 1,
          "clip did not retain its sprite sheet index");
    CHECK(!SpriteAnimation_SetClipOnSheet(&animation, ANIMATION_SHOOT, 3, 0, 1,
                                          8.0f, false),
          "clip on an invalid sprite sheet was accepted");

    SpriteAnimation_SetState(&animation, ANIMATION_RUN);
    SpriteAnimation_Update(&animation, 0.25f);
    CHECK(animation.frame == 2, "run animation advanced to wrong frame (%d)", animation.frame);
    SpriteAnimation_Update(&animation, 0.25f);
    CHECK(animation.frame == 1, "looping animation failed to wrap (%d)", animation.frame);
    SpriteAnimation_SetState(&animation, ANIMATION_IDLE);
    CHECK(animation.frame == 0, "changing animation state should reset its frame");
}

static void TestCamera(void)
{
    printf("[10] Camera: follows, smooths, stays inside the level\n");
    const Vector2 level = { TILEMAP_WIDTH * TILE_SIZE, TILEMAP_HEIGHT * TILE_SIZE };
    FollowCamera fc;
    FollowCamera_Init(&fc, 1280, 720, 1.0f);

    FollowCamera_Snap(&fc, (Vector2){ 100.0f, 600.0f }, level);
    Rectangle v = FollowCamera_GetView(&fc);
    CHECK(v.x >= -0.5f && v.y >= -0.5f, "snap near the corner shows outside the level (%.1f, %.1f)", (double)v.x, (double)v.y);
    CHECK(fabsf(v.width - 1280.0f) < 0.01f && fabsf(v.height - 720.0f) < 0.01f, "view size wrong");

    /* One frame toward a far target must move partially, not teleport. */
    const float before = fc.cam.target.x;
    FollowCamera_Update(&fc, (Vector2){ 5000.0f, 600.0f }, true, level, DT);
    const float moved = fc.cam.target.x - before;
    CHECK(moved > 0.0f && moved < 0.25f * (5000.0f - before),
          "one frame should move the camera partway, not teleport (moved %.1f)", (double)moved);

    /* Converges on the player and clamps at the right edge. */
    for (int i = 0; i < 60 * 8; ++i)
        FollowCamera_Update(&fc, (Vector2){ level.x - 50.0f, 600.0f }, true, level, DT);
    v = FollowCamera_GetView(&fc);
    CHECK(v.x + v.width <= level.x + 0.5f, "camera shows past the right edge (%.1f > %.1f)", (double)(v.x + v.width), (double)level.x);
    CHECK(v.x + v.width >= level.x - 1.0f, "camera should rest against the right edge");

    /* Mid-level: the player stays on screen and near the centre. */
    for (int i = 0; i < 60 * 8; ++i)
        FollowCamera_Update(&fc, (Vector2){ 3000.0f, 500.0f }, false, level, DT);
    CHECK(fabsf(fc.cam.target.x - (3000.0f - 70.0f)) < 2.0f, "camera should settle with look-ahead behind a left-facing player (%.1f)", (double)fc.cam.target.x);

    /* Vertical extremes. */
    for (int i = 0; i < 60 * 5; ++i)
        FollowCamera_Update(&fc, (Vector2){ 3000.0f, -900.0f }, true, level, DT);
    v = FollowCamera_GetView(&fc);
    CHECK(v.y >= -0.5f, "camera shows above the level");
    for (int i = 0; i < 60 * 5; ++i)
        FollowCamera_Update(&fc, (Vector2){ 3000.0f, 4000.0f }, true, level, DT);
    v = FollowCamera_GetView(&fc);
    CHECK(v.y + v.height <= level.y + 0.5f, "camera shows below the level");

    /* Level smaller than the screen: centred, no NaN. */
    FollowCamera_Snap(&fc, (Vector2){ 10.0f, 10.0f }, (Vector2){ 500.0f, 300.0f });
    CHECK(fabsf(fc.cam.target.x - 250.0f) < 1.0f && fabsf(fc.cam.target.y - 150.0f) < 1.0f, "tiny level should be centred");

    /* Frame-rate independence: 30 fps and 144 fps reach about the same place after 0.5s. */
    FollowCamera a, b;
    FollowCamera_Init(&a, 1280, 720, 1.0f); FollowCamera_Init(&b, 1280, 720, 1.0f);
    FollowCamera_Snap(&a, (Vector2){ 1000.0f, 500.0f }, level);
    FollowCamera_Snap(&b, (Vector2){ 1000.0f, 500.0f }, level);
    for (int i = 0; i < 15; ++i) FollowCamera_Update(&a, (Vector2){ 1600.0f, 500.0f }, true, level, 1.0f / 30.0f);
    for (int i = 0; i < 72; ++i) FollowCamera_Update(&b, (Vector2){ 1600.0f, 500.0f }, true, level, 1.0f / 144.0f);
    CHECK(fabsf(a.cam.target.x - b.cam.target.x) < 3.0f, "camera speed depends on frame rate (%.1f vs %.1f)", (double)a.cam.target.x, (double)b.cam.target.x);
}

static void TestTilemapEdges(void)
{
    printf("[11] Tilemap bounds\n");
    MakeFlatMap(&g_map);
    CHECK(Tilemap_IsSolid(&g_map, -1, 5), "left of map should be solid");
    CHECK(Tilemap_IsSolid(&g_map, TILEMAP_WIDTH, 5), "right of map should be solid");
    CHECK(Tilemap_IsSolid(&g_map, 5, -1), "above map should be solid");
    CHECK(!Tilemap_IsSolid(&g_map, 5, TILEMAP_HEIGHT), "below map must be empty so pits are real");
    CHECK(Tilemap_IsSolid(&g_map, 0, 0) && Tilemap_IsSolid(&g_map, TILEMAP_WIDTH - 1, TILEMAP_HEIGHT - 1), "corners");
    CHECK(Tilemap_IsSolid(NULL, 0, 0), "NULL map is treated as solid, not a crash");
    CHECK(!Tilemap_RayBlocked(&g_map, (Vector2){ 100, 300 }, (Vector2){ 900, 300 }), "ray through open air blocked");
    CHECK(Tilemap_RayBlocked(&g_map, (Vector2){ 100, 300 }, (Vector2){ 900, 800 }), "ray into the floor not blocked");
    CHECK(!Tilemap_RayBlocked(&g_map, (Vector2){ 100, 300 }, (Vector2){ 100, 300 }), "zero-length ray should not divide by zero");
}


/* ===================== attack / combat ===================== */

#define SUB_DT (1.0f / 240.0f)   /* fine steps so timing can be measured precisely */

static Player MakeStandingPlayer(float feetX, bool facingRight)
{
    Player p;
    MakePlayerAt(&p, feetX, FLOOR_ROW * TILE_SIZE);
    for (int i = 0; i < 20; ++i) Player_Update(&p, SUB_DT, &g_map);   /* settle on the floor */
    p.facingRight = facingRight;
    return p;
}

/* Starts a swing and steps until its active window begins. */
static void BeginActiveSwing(Player *p)
{
    CHECK(Player_TryAttack(p), "swing should start");
    for (int i = 0; i < 400 && !Player_IsAttackActive(p); ++i) Player_Update(p, SUB_DT, &g_map);
    CHECK(Player_IsAttackActive(p), "swing never became active");
}

static void PlaceEnemyAtX(Enemy *e, float leftX)
{
    Enemy_Init(e, (Vector2){ leftX + 14.0f, FLOOR_ROW * TILE_SIZE }, 1);
}

static int CountParticles(const EffectPool *fx)
{
    int n = 0;
    for (int i = 0; i < MAX_PARTICLES; ++i) n += fx->items[i].active ? 1 : 0;
    return n;
}

static void TestAttackTiming(void)
{
    printf("[12] Attack timing: wind-up, active window, recovery, cooldown, buffer\n");
    MakeFlatMap(&g_map);
    Player p = MakeStandingPlayer(600.0f, true);

    CHECK(!p.attacking && !Player_IsAttackActive(&p), "fresh player should not be attacking");
    CHECK(Player_TryAttack(&p), "first attack should start");
    CHECK(!Player_TryAttack(&p), "cannot start a second swing mid-swing");
    CHECK(!Player_IsAttackActive(&p), "attack must not be active during wind-up (t=0)");

    float firstActive = -1.0f, lastActive = -1.0f, endTime = -1.0f, t = 0.0f;
    for (int i = 0; i < 400; ++i)
    {
        Player_Update(&p, SUB_DT, &g_map);
        t += SUB_DT;
        if (Player_IsAttackActive(&p)) { if (firstActive < 0) firstActive = t; lastActive = t; }
        if (!p.attacking && endTime < 0) endTime = t;
    }
    printf("    active %.3fs-%.3fs, swing over at %.3fs\n", (double)firstActive, (double)lastActive, (double)endTime);
    CHECK(fabsf(firstActive - ATTACK_STARTUP_TIME) < 0.012f, "active window starts at %.3f, expected %.3f", (double)firstActive, (double)ATTACK_STARTUP_TIME);
    CHECK(fabsf(lastActive - (ATTACK_STARTUP_TIME + ATTACK_ACTIVE_TIME)) < 0.012f, "active window ends at %.3f", (double)lastActive);
    CHECK(fabsf(endTime - ATTACK_DURATION) < 0.012f, "swing ends at %.3f, expected %.3f", (double)endTime, (double)ATTACK_DURATION);

    /* Cooldown: no new swing until ATTACK_COOLDOWN after the previous start. */
    p = MakeStandingPlayer(600.0f, true);
    Player_TryAttack(&p);
    float restartAt = -1.0f;
    t = 0.0f;
    for (int i = 0; i < 600 && restartAt < 0; ++i)
    {
        Player_Update(&p, SUB_DT, &g_map);
        t += SUB_DT;
        if (Player_TryAttack(&p)) restartAt = t;
    }
    CHECK(fabsf(restartAt - ATTACK_COOLDOWN) < 0.012f, "second swing allowed at %.3fs, expected %.3fs", (double)restartAt, (double)ATTACK_COOLDOWN);

    /* Buffer: a press shortly before the cooldown ends fires by itself... */
    p = MakeStandingPlayer(600.0f, true);
    Player_TryAttack(&p);
    for (int i = 0; i < (int)((ATTACK_COOLDOWN - 0.08f) / SUB_DT); ++i) Player_Update(&p, SUB_DT, &g_map);
    p.attackBuffer = ATTACK_BUFFER_TIME;            /* exactly what a key press does */
    bool wasAttacking = p.attacking;
    bool secondStarted = false;
    for (int i = 0; i < 120; ++i)
    {
        Player_Update(&p, SUB_DT, &g_map);
        if (p.attacking && !wasAttacking) secondStarted = true;
        wasAttacking = p.attacking;
    }
    CHECK(secondStarted, "an attack pressed 80ms before the cooldown ended should be buffered and fire");

    /* ...but a press long before the cooldown ends is forgotten. */
    p = MakeStandingPlayer(600.0f, true);
    Player_TryAttack(&p);
    for (int i = 0; i < (int)(0.04f / SUB_DT); ++i) Player_Update(&p, SUB_DT, &g_map);
    p.attackBuffer = ATTACK_BUFFER_TIME;
    bool restarted = false;
    wasAttacking = p.attacking;
    for (int i = 0; i < 200; ++i)
    {
        Player_Update(&p, SUB_DT, &g_map);
        if (p.attacking && !wasAttacking) restarted = true;
        wasAttacking = p.attacking;
    }
    CHECK(!restarted, "a press ~300ms before the cooldown ended must not fire later");

    /* Direction is locked in when the swing starts. */
    p = MakeStandingPlayer(600.0f, true);
    Player_TryAttack(&p);
    p.facingRight = false;
    Rectangle r = Player_GetAttackRect(&p);
    CHECK(fabsf(r.x - (p.pos.x + p.size.x)) < 0.01f, "swing should stay on the right after turning mid-swing");
    p = MakeStandingPlayer(600.0f, false);
    Player_TryAttack(&p);
    r = Player_GetAttackRect(&p);
    CHECK(fabsf((r.x + r.width) - p.pos.x) < 0.01f, "left-facing swing should sit left of the body");
    CHECK(fabsf(r.width - ATTACK_REACH) < 0.01f && r.height > p.size.y, "hit area dimensions");

    /* Respawn cancels a swing. */
    Player_Respawn(&p, p.pos);
    CHECK(!p.attacking && p.attackCooldown == 0.0f, "respawn should reset the swing state");
}

static void TestAttackKillsEnemies(void)
{
    printf("[13] Attack: one-shot kills, reach, direction, timing, walls\n");
    MakeFlatMap(&g_map);
    static ProjectilePool shots;
    static EffectPool fx;
    Projectiles_Clear(&shots);
    Effects_Clear(&fx);
    Enemy es[4];
    CombatResult res;

    /* In front, inside reach: dies in one hit. */
    Player p = MakeStandingPlayer(600.0f, true);
    const float frontEdge = p.pos.x + p.size.x;
    PlaceEnemyAtX(&es[0], frontEdge + 20.0f);
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, &fx);
    CHECK(res.enemiesKilled == 1 && !es[0].active, "enemy 20px in front should die in one hit");
    CHECK(res.projectilesDestroyed == 0, "no projectiles were present");
    CHECK(CountParticles(&fx) > 0, "killing an enemy should spawn a particle burst");

    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, &fx);
    CHECK(res.enemiesKilled == 0, "a dead enemy must not be counted twice");

    /* Reach boundary. */
    p = MakeStandingPlayer(600.0f, true);
    PlaceEnemyAtX(&es[0], frontEdge + ATTACK_REACH - 4.0f);   /* barely inside  */
    PlaceEnemyAtX(&es[1], frontEdge + ATTACK_REACH + 6.0f);   /* barely outside */
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 2, &shots, NULL);
    CHECK(!es[0].active, "enemy just inside reach should be hit");
    CHECK(es[1].active, "enemy just outside reach must survive");
    CHECK(res.enemiesKilled == 1, "exactly one kill at the reach boundary (got %d)", res.enemiesKilled);

    /* Direction. */
    p = MakeStandingPlayer(600.0f, true);
    PlaceEnemyAtX(&es[0], p.pos.x - 30.0f - 28.0f);
    BeginActiveSwing(&p);
    Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(es[0].active, "enemy behind a right-facing player must survive");

    p = MakeStandingPlayer(600.0f, false);
    PlaceEnemyAtX(&es[0], p.pos.x - 30.0f - 28.0f);
    BeginActiveSwing(&p);
    Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(!es[0].active, "left-facing swing should kill an enemy on the left");

    /* Timing: wind-up and recovery cannot hit. */
    p = MakeStandingPlayer(600.0f, true);
    PlaceEnemyAtX(&es[0], frontEdge + 10.0f);
    Player_TryAttack(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(es[0].active && res.enemiesKilled == 0, "swing must not hit during wind-up");
    for (int i = 0; i < 400 && p.attacking; ++i) Player_Update(&p, SUB_DT, &g_map);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(es[0].active && res.enemiesKilled == 0, "swing must not hit after it has finished");

    /* No swing: nothing happens (and fx == NULL is fine). */
    p = MakeStandingPlayer(600.0f, true);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(res.enemiesKilled == 0 && es[0].active, "no swing, no kills");

    /* Cleave: one swing kills every enemy in reach; inactive slots are skipped. */
    p = MakeStandingPlayer(600.0f, true);
    PlaceEnemyAtX(&es[0], frontEdge + 2.0f);
    PlaceEnemyAtX(&es[1], frontEdge + 14.0f);
    PlaceEnemyAtX(&es[2], frontEdge + 30.0f);
    PlaceEnemyAtX(&es[3], frontEdge + 8.0f);
    Enemy_Kill(&es[3]);
    Enemy_Kill(&es[3]);                         /* killing twice is harmless */
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 4, &shots, NULL);
    CHECK(res.enemiesKilled == 3, "one swing should cleave all 3 live enemies (got %d)", res.enemiesKilled);

    /* Walls stop the sword. A 1-tile wall sits between player and enemy. */
    MakeFlatMap(&g_map);
    for (int y = FLOOR_ROW - 3; y < FLOOR_ROW; ++y) Tilemap_SetSolid(&g_map, 16, y);   /* x = 512..544 */
    p = MakeStandingPlayer(496.0f, true);                                              /* front edge 509 */
    PlaceEnemyAtX(&es[0], 545.0f);                                                     /* inside reach, behind wall */
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(es[0].active && res.enemiesKilled == 0, "sword must not reach through a wall");

    MakeFlatMap(&g_map);                                                               /* same setup, no wall */
    p = MakeStandingPlayer(496.0f, true);
    PlaceEnemyAtX(&es[0], 545.0f);
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, es, 1, &shots, NULL);
    CHECK(!es[0].active, "control: same enemy dies when there is no wall");
}

static void TestAttackDestroysProjectiles(void)
{
    printf("[14] Attack destroys enemy projectiles\n");
    MakeFlatMap(&g_map);
    static ProjectilePool shots;
    static EffectPool fx;
    const float floorY = FLOOR_ROW * TILE_SIZE;
    Enemy none[1];
    none[0].active = false;
    CombatResult res;

    Player p = MakeStandingPlayer(600.0f, true);
    const float frontEdge = p.pos.x + p.size.x;
    const float bodyY = floorY - 22.0f;

    /* In the hit area: destroyed, with a spark. */
    Projectiles_Clear(&shots); Effects_Clear(&fx);
    Projectile_Spawn(&shots, (Vector2){ frontEdge + 30.0f, bodyY }, (Vector2){ -340.0f, 0.0f });
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, none, 1, &shots, &fx);
    CHECK(res.projectilesDestroyed == 1 && ActiveShots(&shots) == 0, "bullet in front should be destroyed");
    CHECK(CountParticles(&fx) > 0, "destroying a bullet should spawn sparks");

    /* Out of the hit area: untouched. */
    p = MakeStandingPlayer(600.0f, true);
    Projectiles_Clear(&shots);
    Projectile_Spawn(&shots, (Vector2){ frontEdge + ATTACK_REACH + 30.0f, bodyY }, (Vector2){ -340.0f, 0.0f }); /* too far   */
    Projectile_Spawn(&shots, (Vector2){ p.pos.x - 30.0f, bodyY }, (Vector2){ 340.0f, 0.0f });                    /* behind    */
    Projectile_Spawn(&shots, (Vector2){ frontEdge + 30.0f, p.pos.y - ATTACK_PAD - 30.0f }, (Vector2){ 0, 0 });   /* too high  */
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, none, 1, &shots, NULL);
    CHECK(res.projectilesDestroyed == 0 && ActiveShots(&shots) == 3, "bullets outside the hit area must survive (%d left)", ActiveShots(&shots));

    /* Wind-up: not yet. */
    p = MakeStandingPlayer(600.0f, true);
    Projectiles_Clear(&shots);
    Projectile_Spawn(&shots, (Vector2){ frontEdge + 30.0f, bodyY }, (Vector2){ -340.0f, 0.0f });
    Player_TryAttack(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, none, 1, &shots, NULL);
    CHECK(res.projectilesDestroyed == 0, "swing cannot destroy bullets during wind-up");

    /* Through a wall: not destroyed by the sword (the wall handles it). */
    MakeFlatMap(&g_map);
    for (int y = FLOOR_ROW - 3; y < FLOOR_ROW; ++y) Tilemap_SetSolid(&g_map, 16, y);
    p = MakeStandingPlayer(496.0f, true);
    Projectiles_Clear(&shots);
    Projectile_Spawn(&shots, (Vector2){ 552.0f, bodyY }, (Vector2){ 0.0f, 0.0f });
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, none, 1, &shots, NULL);
    CHECK(res.projectilesDestroyed == 0, "sword must not destroy a bullet on the far side of a wall");

    /* Many bullets at once. */
    MakeFlatMap(&g_map);
    p = MakeStandingPlayer(600.0f, true);
    Projectiles_Clear(&shots);
    for (int i = 0; i < 5; ++i)
        Projectile_Spawn(&shots, (Vector2){ frontEdge + 8.0f + (float)i * 8.0f, bodyY - 10.0f + (float)i * 5.0f }, (Vector2){ -340.0f, 0.0f });
    BeginActiveSwing(&p);
    res = Combat_ResolvePlayerAttack(&p, &g_map, none, 1, &shots, NULL);
    CHECK(res.projectilesDestroyed == 5 && ActiveShots(&shots) == 0, "all 5 bullets in the area should be destroyed (%d)", res.projectilesDestroyed);
}

static void TestDuelDeflect(void)
{
    printf("[15] Duel: a swinging player survives real enemy fire; a passive one does not\n");
    static ProjectilePool shots;
    static EffectPool fx;
    const float floorY = FLOOR_ROW * TILE_SIZE;

    for (int mode = 0; mode < 2; ++mode)         /* 0 = passive, 1 = swings at bullets */
    {
        MakeFlatMap(&g_map);
        Projectiles_Clear(&shots);
        Effects_Clear(&fx);
        Enemy e;
        Enemy_Init(&e, (Vector2){ 1000.0f, floorY }, 77);
        e.dir = 1;
        Player p;
        MakePlayerAt(&p, 1250.0f, floorY);
        p.facingRight = false;                   /* facing the enemy */

        int destroyed = 0, kills = 0;
        float diedAt = -1.0f;
        for (int i = 0; i < 60 * 6; ++i)
        {
            Player_Update(&p, DT, &g_map);

            if (mode == 1)
            {
                for (int k = 0; k < MAX_PROJECTILES; ++k)
                {
                    const Projectile *b = &shots.items[k];
                    if (b->active && b->vel.x > 0.0f && b->pos.x > p.pos.x - 100.0f) Player_TryAttack(&p);
                }
            }

            CombatResult r = Combat_ResolvePlayerAttack(&p, &g_map, &e, 1, &shots, &fx);
            destroyed += r.projectilesDestroyed;
            kills += r.enemiesKilled;
            Enemy_Update(&e, DT, &g_map, &p, &shots);
            Projectiles_Update(&shots, DT, &g_map, &p);
            Effects_Update(&fx, DT);
            if (p.health <= 0) { diedAt = (float)i * DT; break; }
        }

        if (mode == 0)
        {
            printf("    passive player: died at %.2fs\n", (double)diedAt);
            CHECK(p.health <= 0 && diedAt > 0.4f, "a passive player should be shot dead");
        }
        else
        {
            printf("    swinging player: alive after 6s, %d bullets destroyed\n", destroyed);
            CHECK(p.health > 0, "player died at %.2fs despite swinging at every bullet", (double)diedAt);
            CHECK(destroyed >= 3, "expected several bullets destroyed in 6s, got %d", destroyed);
            CHECK(kills == 0 && e.active, "enemy was 250px away, out of sword reach");
        }
    }

    /* Charging the enemy and cutting it down: the one-shot kill ends the threat. */
    MakeFlatMap(&g_map);
    Projectiles_Clear(&shots);
    Enemy e;
    Enemy_Init(&e, (Vector2){ 1000.0f, floorY }, 5);
    e.dir = 1;
    Player p;
    MakePlayerAt(&p, 1200.0f, floorY);
    p.facingRight = false;
    int killedAt = -1;
    for (int i = 0; i < 60 * 4 && killedAt < 0; ++i)
    {
        p.invincibleTimer = 0.0f;
        Player_Update(&p, DT, &g_map);
        const float gap = p.pos.x - (e.pos.x + e.size.x);
        if (gap > ATTACK_REACH - 10.0f) p.pos.x -= 250.0f * DT;      /* walk toward it */
        else Player_TryAttack(&p);
        Combat_ResolvePlayerAttack(&p, &g_map, &e, 1, &shots, NULL);
        if (!e.active) killedAt = i;
        Enemy_Update(&e, DT, &g_map, &p, &shots);
        Projectiles_Update(&shots, DT, &g_map, &p);
        p.health = p.maxHealth;                    /* isolate the kill: ignore getting shot on approach */
    }
    CHECK(killedAt >= 0, "player walking up and swinging never killed the enemy");
}

static void TestEffects(void)
{
    printf("[16] Effects pool\n");
    static EffectPool fx;
    Effects_Clear(&fx);
    Effects_Burst(&fx, (Vector2){ 100, 100 }, 10, WHITE, 200.0f);
    CHECK(CountParticles(&fx) == 10, "burst should spawn exactly 10 (got %d)", CountParticles(&fx));

    Effects_Burst(&fx, (Vector2){ 100, 100 }, MAX_PARTICLES * 2, WHITE, 200.0f);
    CHECK(CountParticles(&fx) == MAX_PARTICLES, "pool must cap at %d (got %d)", MAX_PARTICLES, CountParticles(&fx));

    bool finite = true;
    for (int i = 0; i < 120; ++i)
    {
        Effects_Update(&fx, DT);
        for (int k = 0; k < MAX_PARTICLES; ++k)
            if (fx.items[k].active && (!isfinite(fx.items[k].pos.x) || !isfinite(fx.items[k].pos.y))) finite = false;
    }
    CHECK(finite, "particle positions became non-finite");
    CHECK(CountParticles(&fx) == 0, "all particles should expire within 2s (%d left)", CountParticles(&fx));
}

int main(void)
{
    TestTilemapEdges();
    TestLevelInvariants();
    TestDeterminism();
    TestBotCompletesLevels();
    TestPlatformReach();
    TestEnemySpotsAndShoots();
    TestMeleeEnemy();
    TestMeleeEnemyJumpsAndKeepsChasing();
    TestEnemyAvoidsGap();
    TestEnemyLineOfSight();
    TestEnemyStaysOnLedge();
    TestProjectiles();
    TestPlayerStillWorks();
    TestAcidDamage();
    TestTerrainMovement();
    TestSpriteAnimation();
    TestCamera();
    TestAttackTiming();
    TestAttackKillsEnemies();
    TestAttackDestroysProjectiles();
    TestDuelDeflect();
    TestEffects();

    printf("\n%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
