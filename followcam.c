#include "followcam.h"

#include <math.h>

#define FOLLOW_SPEED      6.0f    /* higher = tighter follow          */
#define LOOKAHEAD_DIST    70.0f   /* px to lead in the facing direction */
#define LOOKAHEAD_SPEED   3.0f
#define VERTICAL_BIAS    -30.0f   /* show a bit more above the player */

static float ClampAxis(float value, float half, float levelSize)
{
    /* Level smaller than the view on this axis: just centre it. */
    if (levelSize <= half * 2.0f)
    {
        return levelSize * 0.5f;
    }

    if (value < half)
    {
        return half;
    }

    if (value > levelSize - half)
    {
        return levelSize - half;
    }

    return value;
}

static void ClampAndApply(FollowCamera *fc, Vector2 levelSize)
{
    const float halfW = fc->cam.offset.x / fc->cam.zoom;
    const float halfH = fc->cam.offset.y / fc->cam.zoom;

    fc->focus.x = ClampAxis(fc->focus.x, halfW, levelSize.x);
    fc->focus.y = ClampAxis(fc->focus.y, halfH, levelSize.y);

    /* Whole-pixel camera position avoids shimmering tile edges. */
    fc->cam.target = (Vector2){ roundf(fc->focus.x), roundf(fc->focus.y) };
}

void FollowCamera_Init(FollowCamera *fc, int screenWidth, int screenHeight,
                       float zoom)
{
    fc->cam.offset = (Vector2){ (float)screenWidth * 0.5f,
                                (float)screenHeight * 0.5f };
    fc->cam.target = (Vector2){ 0.0f, 0.0f };
    fc->cam.rotation = 0.0f;
    fc->cam.zoom = zoom;
    fc->focus = (Vector2){ 0.0f, 0.0f };
    fc->lookAhead = 0.0f;
}

void FollowCamera_Snap(FollowCamera *fc, Vector2 target, Vector2 levelSize)
{
    fc->lookAhead = 0.0f;
    fc->focus = (Vector2){ target.x, target.y + VERTICAL_BIAS };
    ClampAndApply(fc, levelSize);
}

void FollowCamera_Update(FollowCamera *fc, Vector2 target, bool facingRight,
                         Vector2 levelSize, float dt)
{
    /* Frame-rate independent exponential smoothing. */
    const float followT = 1.0f - expf(-FOLLOW_SPEED * dt);
    const float lookT = 1.0f - expf(-LOOKAHEAD_SPEED * dt);

    const float wantedLook = facingRight ? LOOKAHEAD_DIST : -LOOKAHEAD_DIST;
    fc->lookAhead += (wantedLook - fc->lookAhead) * lookT;

    const Vector2 wanted = { target.x + fc->lookAhead,
                             target.y + VERTICAL_BIAS };

    fc->focus.x += (wanted.x - fc->focus.x) * followT;
    fc->focus.y += (wanted.y - fc->focus.y) * followT;

    ClampAndApply(fc, levelSize);
}

Rectangle FollowCamera_GetView(const FollowCamera *fc)
{
    const float w = fc->cam.offset.x * 2.0f / fc->cam.zoom;
    const float h = fc->cam.offset.y * 2.0f / fc->cam.zoom;

    return (Rectangle){ fc->cam.target.x - w * 0.5f,
                        fc->cam.target.y - h * 0.5f,
                        w, h };
}
