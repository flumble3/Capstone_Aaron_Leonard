#ifndef FOLLOWCAM_H
#define FOLLOWCAM_H

#include <stdbool.h>
#include "raylib.h"

typedef struct FollowCamera
{
    Camera2D cam;       /* pass &fc.cam to BeginMode2D()               */
    Vector2 focus;      /* smoothed, un-rounded camera centre          */
    float lookAhead;    /* smoothed horizontal offset toward facing    */
} FollowCamera;

void FollowCamera_Init(FollowCamera *fc, int screenWidth, int screenHeight,
                       float zoom);

/* Jump straight to `target` with no smoothing (use after loading a level). */
void FollowCamera_Snap(FollowCamera *fc, Vector2 target, Vector2 levelSize);

/*
 * Smoothly tracks `target`, leading slightly in the facing direction, and
 * never shows anything outside the level (levelSize is in pixels).
 */
void FollowCamera_Update(FollowCamera *fc, Vector2 target, bool facingRight,
                         Vector2 levelSize, float dt);

/* World-space rectangle currently visible on screen (for culling). */
Rectangle FollowCamera_GetView(const FollowCamera *fc);

#endif
