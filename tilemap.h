#ifndef TILEMAP_H
#define TILEMAP_H

#include <stdbool.h>
#include "raylib.h"

#define TILE_SIZE       32
#define TILEMAP_WIDTH   240
#define TILEMAP_HEIGHT  32

typedef enum TileType
{
    TILE_EMPTY = 0,
    TILE_SOLID = 1
} TileType;

typedef struct Tilemap
{
    int tiles[TILEMAP_HEIGHT][TILEMAP_WIDTH];
} Tilemap;

/*
 * Bounds-safe tile queries. Outside the map the left, right and top edges
 * count as solid (invisible walls and ceiling), but the area BELOW the map
 * is empty so the player can fall out of the level through a pit.
 */
void Tilemap_Clear(Tilemap *map);
void Tilemap_SetSolid(Tilemap *map, int tileX, int tileY);
int Tilemap_GetTile(const Tilemap *map, int tileX, int tileY);
bool Tilemap_IsSolid(const Tilemap *map, int tileX, int tileY);

/* Same as Tilemap_IsSolid, but takes a world-space pixel position. */
bool Tilemap_IsSolidAt(const Tilemap *map, float worldX, float worldY);

/* True if any solid tile lies on the straight line between a and b. */
bool Tilemap_RayBlocked(const Tilemap *map, Vector2 a, Vector2 b);

/* Draws only the tiles that overlap `view` (a world-space rectangle). */
void Tilemap_Draw(const Tilemap *map, Rectangle view);

/* Moves an entity and resolves solid-tile collisions one axis at a time. */
void MoveAndCollide(Vector2 *pos, Vector2 *vel, Vector2 size,
                    const Tilemap *map, float dt, bool *onGround);

#endif
