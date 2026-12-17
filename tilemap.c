#include "tilemap.h"
#include "raylib.h"

#include <math.h>
#include <stddef.h>

void Tilemap_Clear(Tilemap *map)
{
    for (int y = 0; y < TILEMAP_HEIGHT; ++y)
    {
        for (int x = 0; x < TILEMAP_WIDTH; ++x)
        {
            map->tiles[y][x] = TILE_EMPTY;
        }
    }
}

void Tilemap_SetSolid(Tilemap *map, int tileX, int tileY)
{
    if (tileX >= 0 && tileX < TILEMAP_WIDTH &&
        tileY >= 0 && tileY < TILEMAP_HEIGHT)
    {
        map->tiles[tileY][tileX] = TILE_SOLID;
    }
}

int Tilemap_GetTile(const Tilemap *map, int tileX, int tileY)
{
    if (map == NULL)
    {
        return TILE_SOLID;
    }

    /* Falling past the bottom of the map is allowed (pits). */
    if (tileY >= TILEMAP_HEIGHT && tileX >= 0 && tileX < TILEMAP_WIDTH)
    {
        return TILE_EMPTY;
    }

    if (tileX < 0 || tileX >= TILEMAP_WIDTH || tileY < 0 || tileY >= TILEMAP_HEIGHT)
    {
        return TILE_SOLID;
    }

    return map->tiles[tileY][tileX];
}

bool Tilemap_IsSolid(const Tilemap *map, int tileX, int tileY)
{
    return Tilemap_GetTile(map, tileX, tileY) == TILE_SOLID;
}

bool Tilemap_IsSolidAt(const Tilemap *map, float worldX, float worldY)
{
    return Tilemap_IsSolid(map,
                           (int)floorf(worldX / TILE_SIZE),
                           (int)floorf(worldY / TILE_SIZE));
}

bool Tilemap_RayBlocked(const Tilemap *map, Vector2 a, Vector2 b)
{
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float dist = sqrtf(dx * dx + dy * dy);

    /* Sample every 6 px: finer than a tile, so thin walls cannot be skipped. */
    const int steps = (int)(dist / 6.0f) + 1;

    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float)i / (float)steps;
        if (Tilemap_IsSolidAt(map, a.x + dx * t, a.y + dy * t))
        {
            return true;
        }
    }

    return false;
}

void Tilemap_Draw(const Tilemap *map, Rectangle view)
{
    const Color topColor = (Color){ 87, 112, 145, 255 };
    const Color sideColor = (Color){ 55, 73, 99, 255 };
    const Color outlineColor = (Color){ 32, 43, 61, 255 };

    /* Only visit tiles that can be on screen (plus a one-tile margin). */
    int firstX = (int)floorf(view.x / TILE_SIZE) - 1;
    int lastX  = (int)floorf((view.x + view.width) / TILE_SIZE) + 1;
    int firstY = (int)floorf(view.y / TILE_SIZE) - 1;
    int lastY  = (int)floorf((view.y + view.height) / TILE_SIZE) + 1;

    if (firstX < 0) firstX = 0;
    if (firstY < 0) firstY = 0;
    if (lastX >= TILEMAP_WIDTH) lastX = TILEMAP_WIDTH - 1;
    if (lastY >= TILEMAP_HEIGHT) lastY = TILEMAP_HEIGHT - 1;

    for (int y = firstY; y <= lastY; ++y)
    {
        for (int x = firstX; x <= lastX; ++x)
        {
            if (!Tilemap_IsSolid(map, x, y))
            {
                continue;
            }

            const int px = x * TILE_SIZE;
            const int py = y * TILE_SIZE;

            DrawRectangle(px, py, TILE_SIZE, TILE_SIZE, sideColor);

            /* Highlight strip only where the tile is actually a top surface. */
            if (!Tilemap_IsSolid(map, x, y - 1))
            {
                DrawRectangle(px + 1, py + 1, TILE_SIZE - 2, 7, topColor);
            }

            DrawRectangleLines(px, py, TILE_SIZE, TILE_SIZE, outlineColor);
        }
    }
}

/*
 * Collision is resolved separately on X and Y. This avoids the common
 * corner-sticking problem and supports landing on the top of platforms.
 */
void MoveAndCollide(Vector2 *pos, Vector2 *vel, Vector2 size,
                    const Tilemap *map, float dt, bool *onGround)
{
    const float epsilon = 0.001f;

    if (onGround != NULL)
    {
        *onGround = false;
    }

    /* Horizontal movement and collision. */
    pos->x += vel->x * dt;

    if (vel->x > 0.0f)
    {
        int rightTile = (int)floorf((pos->x + size.x - epsilon) / TILE_SIZE);
        int topTile = (int)floorf((pos->y + epsilon) / TILE_SIZE);
        int bottomTile = (int)floorf((pos->y + size.y - epsilon) / TILE_SIZE);

        for (int y = topTile; y <= bottomTile; ++y)
        {
            if (Tilemap_IsSolid(map, rightTile, y))
            {
                pos->x = (float)(rightTile * TILE_SIZE) - size.x;
                vel->x = 0.0f;
                break;
            }
        }
    }
    else if (vel->x < 0.0f)
    {
        int leftTile = (int)floorf((pos->x + epsilon) / TILE_SIZE);
        int topTile = (int)floorf((pos->y + epsilon) / TILE_SIZE);
        int bottomTile = (int)floorf((pos->y + size.y - epsilon) / TILE_SIZE);

        for (int y = topTile; y <= bottomTile; ++y)
        {
            if (Tilemap_IsSolid(map, leftTile, y))
            {
                pos->x = (float)((leftTile + 1) * TILE_SIZE);
                vel->x = 0.0f;
                break;
            }
        }
    }

    /* Vertical movement and collision. */
    pos->y += vel->y * dt;

    if (vel->y > 0.0f)
    {
        int bottomTile = (int)floorf((pos->y + size.y - epsilon) / TILE_SIZE);
        int leftTile = (int)floorf((pos->x + epsilon) / TILE_SIZE);
        int rightTile = (int)floorf((pos->x + size.x - epsilon) / TILE_SIZE);

        for (int x = leftTile; x <= rightTile; ++x)
        {
            if (Tilemap_IsSolid(map, x, bottomTile))
            {
                pos->y = (float)(bottomTile * TILE_SIZE) - size.y;
                vel->y = 0.0f;
                if (onGround != NULL)
                {
                    *onGround = true;
                }
                break;
            }
        }
    }
    else if (vel->y < 0.0f)
    {
        int topTile = (int)floorf((pos->y + epsilon) / TILE_SIZE);
        int leftTile = (int)floorf((pos->x + epsilon) / TILE_SIZE);
        int rightTile = (int)floorf((pos->x + size.x - epsilon) / TILE_SIZE);

        for (int x = leftTile; x <= rightTile; ++x)
        {
            if (Tilemap_IsSolid(map, x, topTile))
            {
                pos->y = (float)((topTile + 1) * TILE_SIZE);
                vel->y = 0.0f;
                break;
            }
        }
    }

    /* Probe just below the feet so standing still remains grounded. */
    if (onGround != NULL && !*onGround)
    {
        int footTileY = (int)floorf((pos->y + size.y + 1.0f) / TILE_SIZE);
        int leftTile = (int)floorf((pos->x + epsilon) / TILE_SIZE);
        int rightTile = (int)floorf((pos->x + size.x - epsilon) / TILE_SIZE);

        for (int x = leftTile; x <= rightTile; ++x)
        {
            if (Tilemap_IsSolid(map, x, footTileY))
            {
                *onGround = true;
                break;
            }
        }
    }
}
