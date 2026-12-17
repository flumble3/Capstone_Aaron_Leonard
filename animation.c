#include "animation.h"

#include <string.h>

void SpriteAnimation_Init(SpriteAnimation *animation)
{
	memset(animation, 0, sizeof(*animation));
}

bool SpriteAnimation_SetFramesAt(SpriteAnimation *animation, int sheetIndex,
								 Texture2D *frames, int columns, int rows)
{
	if (sheetIndex < 0 || sheetIndex >= ANIMATION_SHEET_COUNT || frames == NULL ||
		columns <= 0 || rows <= 0)
	{
		return false;
	}

	const int frameCount = columns * rows;
	for (int i = 0; i < frameCount; ++i)
	{
		if (frames[i].id == 0 || frames[i].width != frames[0].width ||
			frames[i].height != frames[0].height)
		{
			return false;
		}
	}

	animation->sheets[sheetIndex] = (Texture2D){ 0 };
	animation->frameTextures[sheetIndex] = frames;
	animation->columns[sheetIndex] = columns;
	animation->rows[sheetIndex] = rows;
	animation->frameSizes[sheetIndex] = (Vector2){
		(float)frames[0].width, (float)frames[0].height
	};
	return true;
}

bool SpriteAnimation_SetSheetGrid(SpriteAnimation *animation, int sheetIndex,
								  Texture2D texture, int columns, int rows)
{
	if (sheetIndex < 0 || sheetIndex >= ANIMATION_SHEET_COUNT || texture.id == 0 ||
		columns <= 0 || rows <= 0 || columns > texture.width || rows > texture.height)
	{
		return false;
	}

	animation->sheets[sheetIndex] = texture;
	animation->frameTextures[sheetIndex] = NULL;
	animation->columns[sheetIndex] = columns;
	animation->rows[sheetIndex] = rows;
	animation->frameSizes[sheetIndex] = (Vector2){
		(float)texture.width / (float)columns,
		(float)texture.height / (float)rows
	};
	return true;
}

bool SpriteAnimation_SetSheetAt(SpriteAnimation *animation, int sheetIndex,
								Texture2D texture, int frameWidth, int frameHeight)
{
	if (frameWidth <= 0 || frameHeight <= 0)
	{
		return false;
	}
	return SpriteAnimation_SetSheetGrid(animation, sheetIndex, texture,
		texture.width / frameWidth, texture.height / frameHeight);
}

bool SpriteAnimation_SetSheet(SpriteAnimation *animation, Texture2D texture,
							  int frameWidth, int frameHeight)
{
	return SpriteAnimation_SetSheetAt(animation, 0, texture, frameWidth, frameHeight);
}

bool SpriteAnimation_SetClipOnSheet(SpriteAnimation *animation, AnimationState state,
									int sheetIndex, int firstFrame, int frameCount,
									float framesPerSecond, bool loop)
{
	if (state < 0 || state >= ANIMATION_STATE_COUNT || sheetIndex < 0 ||
		sheetIndex >= ANIMATION_SHEET_COUNT ||
		animation->frameSizes[sheetIndex].x <= 0.0f ||
		animation->frameSizes[sheetIndex].y <= 0.0f || firstFrame < 0 ||
		frameCount <= 0 || framesPerSecond <= 0.0f)
	{
		return false;
	}

	const int columns = animation->columns[sheetIndex];
	const int rows = animation->rows[sheetIndex];
	if (columns <= 0 || rows <= 0 || firstFrame + frameCount > columns * rows ||
		firstFrame % columns + frameCount > columns)
	{
		return false;
	}

	animation->clips[state] = (AnimationClip){ sheetIndex, firstFrame, frameCount,
															framesPerSecond, loop };
	if (animation->state == state)
	{
		animation->frame = 0;
		animation->frameTimer = 0.0f;
	}
	return true;
}

bool SpriteAnimation_SetClip(SpriteAnimation *animation, AnimationState state,
							 int firstFrame, int frameCount, float framesPerSecond,
							 bool loop)
{
	return SpriteAnimation_SetClipOnSheet(animation, state, 0, firstFrame,
										   frameCount, framesPerSecond, loop);
}

void SpriteAnimation_SetState(SpriteAnimation *animation, AnimationState state)
{
	if (state < 0 || state >= ANIMATION_STATE_COUNT || animation->state == state)
	{
		return;
	}

	animation->state = state;
	animation->frame = 0;
	animation->frameTimer = 0.0f;
}

void SpriteAnimation_Update(SpriteAnimation *animation, float dt)
{
	if (animation->state < 0 || animation->state >= ANIMATION_STATE_COUNT || dt <= 0.0f)
	{
		return;
	}

	const AnimationClip clip = animation->clips[animation->state];
	if (clip.sheetIndex < 0 || clip.sheetIndex >= ANIMATION_SHEET_COUNT ||
		(animation->sheets[clip.sheetIndex].id == 0 &&
		 animation->frameTextures[clip.sheetIndex] == NULL) || clip.frameCount <= 1 ||
		clip.framesPerSecond <= 0.0f)
	{
		return;
	}

	animation->frameTimer += dt;
	const float frameDuration = 1.0f / clip.framesPerSecond;
	while (animation->frameTimer >= frameDuration)
	{
		animation->frameTimer -= frameDuration;
		if (animation->frame + 1 < clip.frameCount)
		{
			animation->frame++;
		}
		else if (clip.loop)
		{
			animation->frame = 0;
		}
		else
		{
			animation->frame = clip.frameCount - 1;
			animation->frameTimer = 0.0f;
			break;
		}
	}
}

bool SpriteAnimation_Draw(const SpriteAnimation *animation, Rectangle destination,
						  bool flipHorizontal, Color tint)
{
	if (animation->state < 0 || animation->state >= ANIMATION_STATE_COUNT)
	{
		return false;
	}

	const AnimationClip clip = animation->clips[animation->state];
	if (clip.sheetIndex < 0 || clip.sheetIndex >= ANIMATION_SHEET_COUNT ||
		clip.frameCount <= 0)
	{
		return false;
	}

	const int frameIndex = clip.firstFrame + animation->frame;
	const int columns = animation->columns[clip.sheetIndex];
	const int rows = animation->rows[clip.sheetIndex];
	if (columns <= 0 || rows <= 0 || frameIndex < 0 || frameIndex >= columns * rows)
	{
		return false;
	}

	Texture2D texture;
	Rectangle source;
	if (animation->frameTextures[clip.sheetIndex] != NULL)
	{
		texture = animation->frameTextures[clip.sheetIndex][frameIndex];
		source = (Rectangle){ 0.0f, 0.0f, (float)texture.width, (float)texture.height };
	}
	else
	{
		texture = animation->sheets[clip.sheetIndex];
		if (texture.id == 0)
		{
			return false;
		}

		const int column = frameIndex % columns;
		const int row = frameIndex / columns;
		const int sourceLeft = (column * texture.width + columns / 2) / columns;
		const int sourceRight = ((column + 1) * texture.width + columns / 2) / columns;
		const int sourceTop = (row * texture.height + rows / 2) / rows;
		const int sourceBottom = ((row + 1) * texture.height + rows / 2) / rows;
		source = (Rectangle){ (float)sourceLeft, (float)sourceTop,
			(float)(sourceRight - sourceLeft), (float)(sourceBottom - sourceTop) };
	}
	if (flipHorizontal)
	{
		source.x += source.width;
		source.width = -source.width;
	}

	DrawTexturePro(texture, source, destination, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
	return true;
}
