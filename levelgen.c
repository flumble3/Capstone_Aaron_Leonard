#include "levelgen.h"
#include "rng.h"

#include <string.h>

#define MIN_GROUND_ROW   12
#define MAX_GROUND_ROW   26
#define START_GROUND_ROW 22

#define START_LENGTH     12   /* safe, flat spawn area (no enemies)          */
#define MIN_SEGMENT      6
#define MAX_SEGMENT      14
#define FINAL_RESERVE    24   /* tiles kept free at the right for the goal   */

#define MIN_PIT          2
#define MAX_PIT          4
#define PLATFORM_RISE    3    /* rows above ground; ~96 px of a ~104 px jump */

/* Enemy sight range is 420 px (13 tiles); keep spawns well outside it. */
#define MIN_ENEMY_DISTANCE_TILES  16

typedef struct Generator
{
    Tilemap *map;
    LevelInfo *info;
    uint32_t rng;
    uint32_t effectRng;
    uint32_t enemyTypeRng;
} Generator;

static int Chance(Generator *g, int percent)
{
    return Rng_Range(&g->rng, 0, 99) < percent;
}

static int ClampInt(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Solid ground from `topRow` down to the bottom of the map. */
static void FillGround(Generator *g, int firstX, int count, int topRow)
{
    for (int x = firstX; x < firstX + count; ++x)
    {
        for (int y = topRow; y < TILEMAP_HEIGHT; ++y)
        {
            Tilemap_SetSolid(g->map, x, y);
        }
    }
}

static void AddPlatform(Generator *g, int firstX, int row, int width)
{
    for (int x = firstX; x < firstX + width; ++x)
    {
        Tilemap_SetSolid(g->map, x, row);
    }
}

static void AddEffectZone(Generator *g, int firstX, int length, int surfaceRow)
{
    LevelInfo *info = g->info;
    if (info->effect == LEVEL_EFFECT_NONE ||
        info->effectZoneCount >= LEVEL_MAX_EFFECT_ZONES)
    {
        return;
    }

    const int maxAcidWidth = length < 4 ? length : 4;
    const int minWidth = info->effect == LEVEL_EFFECT_ACID ? 2 : 3;
    const int width = Rng_Range(&g->effectRng, minWidth,
                                info->effect == LEVEL_EFFECT_ACID ? maxAcidWidth : length);
    const int zoneX = Rng_Range(&g->effectRng, firstX, firstX + length - width);
    const float surfaceY = (float)(surfaceRow * TILE_SIZE);
    LevelEffectZone *zone = &info->effectZones[info->effectZoneCount++];

    if (info->effect == LEVEL_EFFECT_ICE)
    {
        zone->bounds = (Rectangle){ (float)(zoneX * TILE_SIZE), surfaceY,
                                    (float)(width * TILE_SIZE), (float)TILE_SIZE };
        zone->windDirection = 0;
    }
    else if (info->effect == LEVEL_EFFECT_WIND)
    {
        const float topY = (float)(surfaceRow > 7 ? (surfaceRow - 7) * TILE_SIZE : 0);
        zone->bounds = (Rectangle){ (float)(zoneX * TILE_SIZE), topY,
                                    (float)(width * TILE_SIZE),
                                    surfaceY + (float)TILE_SIZE - topY };
        zone->windDirection = Rng_Range(&g->effectRng, 0, 1) == 0 ? -1 : 1;
    }
    else
    {
        zone->bounds = (Rectangle){ (float)(zoneX * TILE_SIZE), surfaceY - 10.0f,
                                    (float)(width * TILE_SIZE),
                                    (float)TILE_SIZE + 10.0f };
        zone->windDirection = 0;
        for (int tileX = zoneX; tileX < zoneX + width; ++tileX)
        {
            g->map->tiles[surfaceRow][tileX] = TILE_EMPTY;
        }
    }
}

/* centreTileX may be fractional so enemies sit in the middle of a span. */
static void AddEnemy(Generator *g, float centreTileX, int surfaceRow)
{
    LevelInfo *info = g->info;
    if (info->enemyCount >= LEVEL_MAX_ENEMIES)
    {
        return;
    }

    /* Never place an enemy where it could spot the player on spawn. */
    if (centreTileX * TILE_SIZE - info->playerStart.x <
        (float)(MIN_ENEMY_DISTANCE_TILES * TILE_SIZE))
    {
        return;
    }

    const Rectangle spawnBounds = {
        centreTileX * TILE_SIZE - 14.0f,
        (float)(surfaceRow * TILE_SIZE) - 40.0f,
        28.0f,
        40.0f
    };
    if (info->effect == LEVEL_EFFECT_ACID)
    {
        for (int i = 0; i < info->effectZoneCount; ++i)
        {
            if (CheckCollisionRecs(spawnBounds, info->effectZones[i].bounds))
            {
                return;
            }
        }
    }

    const int spawnIndex = info->enemyCount++;
    info->enemySpawns[spawnIndex] = (Vector2){
        centreTileX * TILE_SIZE,
        (float)(surfaceRow * TILE_SIZE)
    };
    info->enemyTypes[spawnIndex] =
        Rng_Range(&g->enemyTypeRng, 0, 99) < 35 ? ENEMY_MELEE : ENEMY_RANGED;
}

static void AddSegment(Generator *g, int firstX, int length, int row,
                       int decorate)
{
    FillGround(g, firstX, length, row);

    if (!decorate)
    {
        return;
    }

    if (g->info->effect != LEVEL_EFFECT_NONE &&
        (g->info->effectZoneCount == 0 || Rng_Range(&g->effectRng, 0, 99) < 40))
    {
        AddEffectZone(g, firstX, length, row);
    }

    /* Ground enemy patrolling the middle of the segment. */
    if (length >= 8 && Chance(g, 55))
    {
        AddEnemy(g, (float)firstX + (float)length * 0.5f, row);
    }

    /*
     * Floating platform. It stays two tiles away from either end of the
     * segment so the player never has to climb a step while standing under
     * it (there is only ~20 px of head room beneath a 3-tile-high platform).
     */
    if (length >= 8 && Chance(g, 55))
    {
        const int maxWidth = length - 4 < 5 ? length - 4 : 5;
        const int width = Rng_Range(&g->rng, 3, maxWidth);
        const int px = Rng_Range(&g->rng, firstX + 2, firstX + length - 2 - width);
        const int pr = row - PLATFORM_RISE;

        AddPlatform(g, px, pr, width);

        if (Chance(g, 35))
        {
            AddEnemy(g, (float)px + (float)width * 0.5f, pr);
        }

        /* A second, higher platform beside the first forms a small staircase. */
        if (Chance(g, 50))
        {
            const int width2 = Rng_Range(&g->rng, 3, 4);
            const int gap = Rng_Range(&g->rng, 1, 3);
            const int px2 = px + width + gap;
            const int pr2 = pr - Rng_Range(&g->rng, 2, 3);

            if (px2 + width2 <= firstX + length - 2)
            {
                AddPlatform(g, px2, pr2, width2);
            }
        }
    }
}

void Level_Generate(Tilemap *map, LevelInfo *info, unsigned int seed)
{
    Generator g;
    g.map = map;
    g.info = info;
    g.rng = Rng_Seed(seed);
    g.effectRng = Rng_Seed(seed ^ 0x9E3779B9u);
    g.enemyTypeRng = Rng_Seed(seed ^ 0xA511E9B3u);

    memset(info, 0, sizeof(*info));
    info->seed = seed;
    const int effectRoll = Rng_Range(&g.effectRng, 0, 99);
    info->effect = effectRoll < 30 ? LEVEL_EFFECT_ACID
                 : effectRoll < 65 ? LEVEL_EFFECT_ICE
                                   : LEVEL_EFFECT_WIND;
    Tilemap_Clear(map);

    /* Solid side walls. */
    for (int y = 0; y < TILEMAP_HEIGHT; ++y)
    {
        Tilemap_SetSolid(map, 0, y);
        Tilemap_SetSolid(map, TILEMAP_WIDTH - 1, y);
    }

    int x = 1;
    int row = START_GROUND_ROW;

    /* Flat spawn area. */
    AddSegment(&g, x, START_LENGTH, row, 0);
    info->playerStart = (Vector2){
        (float)((x + 3) * TILE_SIZE + TILE_SIZE / 2),
        (float)(row * TILE_SIZE)
    };
    x += START_LENGTH;

    /*
     * Each pass consumes at most MAX_PIT + MAX_SEGMENT = 18 tiles, and the
     * loop stops with FINAL_RESERVE (24) tiles left, so we can never run off
     * the right-hand side and the final segment is always 6+ tiles long.
     */
    while ((TILEMAP_WIDTH - 1) - x > FINAL_RESERVE)
    {
        int pit = 0;
        int delta = 0;
        const int roll = Rng_Range(&g.rng, 0, 99);

        if (roll < 40)
        {
            pit = Rng_Range(&g.rng, MIN_PIT, MAX_PIT);
            delta = Rng_Range(&g.rng, -1, 2);          /* <= 1 tile higher */
        }
        else if (roll < 80)
        {
            static const int steps[] = { -2, -1, 1, 2, 3 };
            delta = steps[Rng_Range(&g.rng, 0, 4)];    /* <= 2 tiles higher */
        }

        row = ClampInt(row + delta, MIN_GROUND_ROW, MAX_GROUND_ROW);
        x += pit;

        const int length = Rng_Range(&g.rng, MIN_SEGMENT, MAX_SEGMENT);
        AddSegment(&g, x, length, row, 1);
        x += length;
    }

    /* Final flat stretch with the goal near the right wall. */
    AddSegment(&g, x, (TILEMAP_WIDTH - 1) - x, row, 0);

    info->goal = (Rectangle){
        (float)((TILEMAP_WIDTH - 4) * TILE_SIZE),
        (float)((row - 3) * TILE_SIZE),
        (float)TILE_SIZE,
        (float)(3 * TILE_SIZE)
    };
}
