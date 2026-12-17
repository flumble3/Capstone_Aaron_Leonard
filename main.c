#include "game.h"
#include "raylib.h"

#include <stdlib.h>

/* Usage: ./game [seed]   (a given seed always builds the same level) */
int main(int argc, char **argv)
{
    unsigned int seed = 0;
    if (argc > 1)
    {
        seed = (unsigned int)strtoul(argv[1], NULL, 10);
    }

    Game_Init(seed);

    while (!WindowShouldClose())
    {
        const float dt = GetFrameTime();
        Game_Update(dt);
        Game_Draw();
    }

    Game_Shutdown();
    return 0;
}
