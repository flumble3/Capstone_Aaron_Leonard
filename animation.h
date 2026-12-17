#ifndef ANIMATION_H
#define ANIMATION_H

#include <stdbool.h>
#include "raylib.h"

#define ANIMATION_SHEET_COUNT 3

typedef enum AnimationState
{
	ANIMATION_IDLE,
	ANIMATION_WALK,
	ANIMATION_RUN,
	ANIMATION_JUMP,
	ANIMATION_ATTACK,
	ANIMATION_RUN_ATTACK,
	ANIMATION_ATTACK_ALT,
	ANIMATION_SHOOT,
	ANIMATION_RECHARGE,
	ANIMATION_HURT,
	ANIMATION_DEAD,
	ANIMATION_STATE_COUNT
} AnimationState;

typedef struct AnimationClip
{
	int sheetIndex;
	int firstFrame;
	int frameCount;
	float framesPerSecond;
	bool loop;
} AnimationClip;

typedef struct SpriteAnimation
{
	Texture2D sheets[ANIMATION_SHEET_COUNT];
	Texture2D *frameTextures[ANIMATION_SHEET_COUNT];
	Vector2 frameSizes[ANIMATION_SHEET_COUNT];
	int columns[ANIMATION_SHEET_COUNT];
	int rows[ANIMATION_SHEET_COUNT];
	AnimationClip clips[ANIMATION_STATE_COUNT];
	AnimationState state;
	int frame;
	float frameTimer;
} SpriteAnimation;

void SpriteAnimation_Init(SpriteAnimation *animation);
bool SpriteAnimation_SetFramesAt(SpriteAnimation *animation, int sheetIndex,
								 Texture2D *frames, int columns, int rows);
bool SpriteAnimation_SetSheetGrid(SpriteAnimation *animation, int sheetIndex,
								  Texture2D texture, int columns, int rows);
bool SpriteAnimation_SetSheetAt(SpriteAnimation *animation, int sheetIndex,
								Texture2D texture, int frameWidth, int frameHeight);
bool SpriteAnimation_SetSheet(SpriteAnimation *animation, Texture2D texture,
							  int frameWidth, int frameHeight);
bool SpriteAnimation_SetClipOnSheet(SpriteAnimation *animation, AnimationState state,
									int sheetIndex, int firstFrame, int frameCount,
									float framesPerSecond, bool loop);
bool SpriteAnimation_SetClip(SpriteAnimation *animation, AnimationState state,
							 int firstFrame, int frameCount, float framesPerSecond,
							 bool loop);
void SpriteAnimation_SetState(SpriteAnimation *animation, AnimationState state);
void SpriteAnimation_Update(SpriteAnimation *animation, float dt);
bool SpriteAnimation_Draw(const SpriteAnimation *animation, Rectangle destination,
						  bool flipHorizontal, Color tint);

#endif
