# Raylib Tilemap Game Base

## Features
- 1280 x 720 Raylib window, 60 FPS.
- A/D horizontal movement, Space to jump, with gravity and a maximum fall speed.
- Variable jump height (release Space early to shorten a jump).
- Coyote time and jump buffering.
- Tile-based solid collision resolved separately on X and Y.
- **Procedurally generated levels** (240 x 32 tiles, 7680 x 1024 px) from a seed.
- **Tracking camera**: smooth follow, look-ahead in the facing direction, clamped
  to the level so nothing outside the map is ever shown.
- **Ranged enemies** that wander until they spot you, then stop, aim and shoot; melee enemies that chase and swing at close range.
- **Sword attack** (J or left mouse button): kills any enemy it touches in one
  hit and destroys enemy bullets it touches.
- **One-shot danger**: a single enemy bullet kills you and restarts the level.
- Pit falls with checkpoints (each fall costs one of your 5 hearts).
- Randomized ice or wind zones; each level can contain one effect type, never both. Wind pushes the player while still allowing them to make progress against it.
- A goal flag at the end of every level that leads to the next generated level.
- Fine 10 x 10 pixel background reference grid (now scrolls with the world).
- Escape or close the window to quit.

## Requirements
- A C compiler (GCC or Clang; MinGW / w64devkit on Windows).
- raylib 5.5.
  - **Linux/macOS**: raylib development files and `pkg-config`.
  - **Windows**: just put `raylib.dll` (5.5, 64-bit) next to the project. The
    matching `raylib.h` is bundled in `third_party/raylib/`, and the Makefile
    links straight against the DLL.

## Build and run
```sh
make
./game          # a new random level every launch (game.exe on Windows)
./game 1234     # a specific seed: the same level every time
```

On Windows `raylib.dll` must be in the same folder as `game.exe` when you run
it. To use a raylib.h from somewhere else: `make RAYLIB_INC=C:/path/to/include`.
If `make clean` fails because `rm` is missing, use `make clean RM="del /Q"`.

Run the headless tests (no window needed, built with AddressSanitizer/UBSan):
```sh
make test
```

Clean generated build files:
```sh
make clean
```

## Controls
- A: move left
- D: move right
- Space: jump
- J or Left mouse button: sword attack
- R: generate a new level
- Escape: quit

## How the game plays
- Reach the green flag on the right to finish the level and start the next one.
- **One enemy bullet kills you** and restarts the same level (the banner says
  "You were shot"). There is no armour: dodge, block line of sight, or swing.
- Falling into a pit costs one of your 5 hearts and returns you to the last
  safe ground. At 0 hearts the same level restarts with full health. (Hearts
  now only count pit falls, since bullets are instantly lethal.)
- After a respawn you are briefly invincible, and bullets pass through you.

## Combat
- **Swing**: press J or the left mouse button. It faces the way you face when
  you press it and stays that way for the whole swing.
- **Timeline**: 0.06 s wind-up, then 0.14 s where it can hit, then recovery.
  You can swing again 0.48 s after the previous swing started. A press up to
  0.12 s early is remembered, so you do not have to time it perfectly.
- **Hit area**: 52 px in front of your body, slightly taller than you. The
  faint box you see during the active part of a swing is exactly the hit area.
- **Enemies** touched by the swing die instantly. One swing can kill several.
- **Bullets** touched by the swing are destroyed (you will see sparks).
- **Walls**: a swing cannot reach through a wall; a target is only hit if
  nothing solid is between you and it.
- The HUD shows how many enemies are left.

## Project layout
| File | Purpose |
| --- | --- |
| `main.c` | Entry point; optional seed argument. |
| `game.c/.h` | Game loop, level loading, respawn rules, drawing, HUD. |
| `player.c/.h` | Player movement, jump feel, health and invincibility. |
| `tilemap.c/.h` | Tile storage, bounds-safe queries, culled drawing, line-of-sight ray, `MoveAndCollide`. |
| `levelgen.c/.h` | Seeded procedural level generator. |
| `enemy.c/.h` | Wandering ranged enemies and chasing melee enemies. |
| `projectile.c/.h` | Fixed-size bullet pool, wall and player collision. |
| `followcam.c/.h` | Smoothed, clamped follow camera. |
| `combat.c/.h` | Resolves the sword swing against enemies and bullets. |
| `effects.c/.h` | Small particle pool for kill bursts and bullet sparks. |
| `animation.c/.h` | Configurable sprite-sheet clips and playback for player/enemy animation. |
| `third_party/raylib/raylib.h` | raylib 5.5 header (used by the Windows build). |
| `rng.h` | Small deterministic random number generator (same seed, same level). |
| `tests/test_game.c` | Headless test suite. |

## Procedural generation
`Level_Generate(map, info, seed)` builds the level left to right:

1. A flat, enemy-free spawn area.
2. A chain of ground segments 6-14 tiles long. Between segments it randomly
   chooses a **step** (up to 2 tiles up or 3 down), a **pit** 2-4 tiles wide
   (at most 1 tile higher on the far side), or nothing.
3. Some segments get a **floating platform** exactly 3 tiles above the ground,
   sometimes with a second, higher platform beside it.
4. A level may get either **ice zones**, where horizontal momentum fades slowly,
   or **wind zones**, which push the player in a fixed random direction. A level
   never receives both effects.
5. Enemies are placed on ground and platforms, always at least 16 tiles
   (512 px) from the start so they cannot see you on spawn.
6. A flat final stretch with the goal flag.

These limits come from the jump physics: with `JUMP_VELOCITY` 560 and `GRAVITY`
1500 the jump peaks at ~104 px (3.3 tiles). Platforms sit 3 tiles up (96 px), and
stay 2 tiles clear of segment edges so you never have to climb a step while
standing under one. **If you change the jump or gravity values in `player.c`,
re-check the limits at the top of `levelgen.c`** and run `make test`: the test
suite includes a bot that must be able to finish levels, and a check that
3-tile platforms are reachable while 4-tile ones are not.

## Enemy behaviour (`enemy.c`)
| State | What it does | Leaves when |
| --- | --- | --- |
| WANDER | Walks, randomly pauses and turns; turns around at walls and ledges. | It sees you. |
| ALERT | Stops, faces you, shows "!" (0.45 s reaction time). | Timer ends, then SHOOT. |
| SHOOT | Ranged enemy fires a bullet at you about every 1.2-1.6 s. | You are out of sight for 1.5 s, then WANDER. |
| CHASE | Melee enemy runs toward you and avoids walls/ledges. | You are out of sight for 1.5 s, then WANDER. |
| MELEE_ATTACK | Warns with a short wind-up, then deals one point of damage in reach. | Attack finishes, then resumes CHASE. |

Generated encounters include ranged and melee types. Melee enemies can hurt you
once per attack, while ranged bullets retain their existing one-hit behavior.
An enemy first notices you only if you are within 420 px, in front of it (or
within 90 px of it), no more than 260 px above or below it, and there is no solid
tile between its eyes and you. Ranged enemies keep shooting out to 520 px.
Tuning values are the `#define`s at the top of `enemy.c`.

## Editing and tuning
- Level shape: constants at the top of `levelgen.c`; level size: `TILEMAP_WIDTH`
  and `TILEMAP_HEIGHT` in `tilemap.h`.
- Camera feel: `FOLLOW_SPEED`, `LOOKAHEAD_DIST` and `VERTICAL_BIAS` in `followcam.c`.
- Player feel: constants at the top of `player.c`.
- To hand-build a level instead, call `Tilemap_Clear()` and `Tilemap_SetSolid(map, x, y)`
  in `LoadLevel()` (in `game.c`) in place of `Level_Generate()`, and fill in `levelInfo`.

## Sprite animation and backgrounds
The supplied art is stored in `assets/`. Ice-effect levels use the first background
and wind-effect levels use the second; the selected image scrolls at a parallax rate
behind the world. The sprite sheets are keyed to transparent PNGs and loaded when
the game starts. The sheets are split into transparent per-frame images in
`assets/sprite_frames/`, using the actual frame spacing after each row label rather
than an assumed uniform sheet grid. Animation draws one complete frame texture at a
time instead of sampling a sheet, preventing neighboring-frame bleed. The player uses sheet 1
(idle, walk, run, run-and-attack, and both attack rows). The stationary attack row is split using its own frame
boundaries and aligned to a common baseline to prevent frame-to-frame scrolling; it
contains five frames. Melee enemies use sheet 2, while ranged enemies use sheet 3 for
movement and sheet 4 for attack, shot, recharge, hurt, and defeated animation clips.
Visual Studio copies the frame images beside the built executable. If a frame texture
cannot be loaded, the game logs a warning and keeps the shape-based fallback.


## Tuning the attack
- Swing timing, reach and buffering: the `ATTACK_*` constants in `player.h`.
- Bullet speed, enemy fire rate and reaction time: the `#define`s at the top of
  `enemy.c`.
- If you change the reach, run `make test`; the tests read the constants, so
  they follow your values.

## Tests
`make test` runs a headless suite (no window needed). On Linux it is built with
AddressSanitizer and UBSan. It covers level validity and completability, enemy
behaviour, swing timing and the input buffer, kills, reach limits, direction,
wall blocking, bullet destruction, a full "survive by swinging" duel, the camera
and the particle pool.

## Notes
Sprite PNGs are transparent versions of the supplied sheets; the original art files
remain outside the repository. Ice and wind backgrounds are converted PNG assets
so they load through raylib on supported platforms.
