#ifndef LEVELGEN_H
#define LEVELGEN_H

#include "raylib.h"
#include "tilemap.h"

#define LEVEL_MAX_ENEMIES 48
#define LEVEL_MAX_EFFECT_ZONES 24

typedef enum LevelEffect
{
    LEVEL_EFFECT_NONE,
    LEVEL_EFFECT_ICE,
    LEVEL_EFFECT_WIND,
    LEVEL_EFFECT_ACID
} LevelEffect;

typedef enum EnemyType
{
    ENEMY_RANGED,
    ENEMY_MELEE
} EnemyType;

typedef struct LevelEffectZone
{
    Rectangle bounds;
    int windDirection;  /* -1 = left, +1 = right; unused for ice and acid */
} LevelEffectZone;

typedef struct LevelInfo
{
    unsigned int seed;
    Vector2 playerStart;                    /* bottom-centre of the player  */
    Vector2 enemySpawns[LEVEL_MAX_ENEMIES]; /* bottom-centre of each enemy  */
    EnemyType enemyTypes[LEVEL_MAX_ENEMIES];
    int enemyCount;
    Rectangle goal;                         /* touch it to finish the level */
    LevelEffect effect;
    LevelEffectZone effectZones[LEVEL_MAX_EFFECT_ZONES];
    int effectZoneCount;
} LevelInfo;

/*
 * Fills `map` with a new level and writes spawn points into `info`.
 * The same seed always produces the same level.
 *
 * Layout rules (all derived from the player's jump: ~104 px high, ~220 px
 * long on flat ground) so the main path along the ground is always passable:
 *   - ground is built from segments of 6-14 tiles
 *   - between segments: a step (up to 2 tiles up, 3 down), a pit 2-4 tiles
 *     wide (at most 1 tile higher on the far side) or nothing
 *   - optional floating platforms 3 tiles above a segment, with a second
 *     platform stacked beside it, kept 2 tiles clear of segment edges
 *   - optional ice, wind, or acid zones; each level has exactly one effect
 */
void Level_Generate(Tilemap *map, LevelInfo *info, unsigned int seed);

#endif
