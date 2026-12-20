# Doomlike (`drkgame`)

Wave-survival FPS built on the engine. This branch is `main` plus
`src/Doomlike/`, `levels/facility01.json`, `assets/arachnotron/` and this
file; everything else is the shared engine (see [NewGame.md](NewGame.md)).
Engine fixes made while working on the game belong on `main` (then merge
`main` back here), not on this branch.

## Run

```bat
cmake --build out\build\x64-release-windows --target drkgame
cd out\build\x64-release-windows
drkgame.exe                                  :: built-in arena
drkgame.exe ..\..\..\levels\facility01.json  :: authored level
drkgame.exe --runner                         :: endless-runner mode
```

Controls: mouse look, WASD (or ZQSD), Space jump, Shift dash, left click fire, 1-6
weapons, F1/F2 debug-spawn a walker / centipede, Escape quit.

The window title carries live telemetry (`drk doomlike | [Weapon] | HP .. |
Wave .. | Enemies .. | Score ..`): poll it to check the game is alive.
`DRK_DUMP_CORRIDOR=1` dumps corridor prefab transforms a few frames in.

## Code map (`src/Doomlike/`)

| Path | Role |
| --- | --- |
| `Applications/Game` | `GameApplication` subclass: owns every system below, wires the hooks |
| `Controllers/GameInputController` | GLFW → `InputSnapshot` (gameplay never touches GLFW) |
| `Systems/PlayerSystem`, `Weapons.hpp` | Jolt `CharacterVirtual` player, six-weapon data table, pooled projectiles |
| `Systems/EnemySystem`, `EnemyDefs.hpp` | enemy pools, spawn tuning table, projectile hits, damage, death |
| `Behaviors/*BehaviorSystem` | per-type AI (Rusher, Shooter, Walker, Centipede) and thin wrappers for player/waves/pickups |
| `Systems/WaveSystem`, `PickupSystem`, `RunnerSystem` | wave progression, health pickups, runner mode |
| `Systems/HudSystem` | crosshair, health bar, weapon chip, GPU stats as HUD quads |

## Game-specific conventions

- **Everything is pooled at startup**: projectiles by caliber, enemies with
  their parts, parked in a hidden pit (y = -60 / -80) when inactive.
- Level markers drive the game: `PlayerSpawn`, `EnemySpawner` (wave spawn
  points), `HealthPickup`, `Pillar` (enemy obstacle avoidance), `PointLight`.
- The walker is fully procedural: a pooled box body on four IK legs
  (`Game/Systems/LegRig`, same rig as the centipede). An earlier attempt
  drove the `assets/arachnotron` skinned model through
  `Game/Systems/SkeletalLegRig`; it was removed from the game. The asset and
  `arachnotron.import.json` are still in the branch but nothing loads them.
- Enemy behaviors must all run before `EnemySystem::update()` in a substep
  (hit detection needs post-movement positions): see `Game::onFixedUpdate`.
- Enemy types above wave 2 are unreachable without playing: verify them with
  a temporary environment-variable-gated spawn, then remove it.
