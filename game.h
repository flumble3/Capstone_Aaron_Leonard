#ifndef GAME_H
#define GAME_H

/* seed == 0 picks a time-based seed; any other value gives a repeatable level. */
void Game_Init(unsigned int seed);
void Game_Update(float dt);
void Game_Draw(void);
void Game_Shutdown(void);

#endif
