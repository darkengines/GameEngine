# Making a new game on this engine

The repository builds three kinds of things:

| Target | What | Sources |
| --- | --- | --- |
| `drkengine` | static library: renderer, ECS systems, physics, assets, editor panels, game framework | `src/` except game directories |
| `drk` | the editor (ImGui, docking, level/scene/material authoring) | `src/main.cpp` |
| `drksample` | minimal example game, the template to copy | `src/Sample/` |

A game is **one executable in its own `src/<Name>/` directory** that links
`drkengine`. It never modifies engine code to exist. Game branches (e.g.
`doomlike`, which adds `src/Doomlike/` → `drkgame`) are `main` plus such a
directory.

Read [AGENTS.md](../AGENTS.md) first for the build recipe and its traps.

## Start a game in five steps

1. Copy `src/Sample/` to `src/MyGame/`; rename `sample.cmake` →
   `mygame.cmake`, the `drksample` target and the `drk::Sample` namespace.
2. Nothing to register: the root `CMakeLists.txt` includes every
   `src/<Name>/<name>.cmake` it finds. Source lists inside it are
   **explicit, not globbed**: every new `.cpp` must be listed in your
   `.cmake` file.
3. Reconfigure and build: `cmake --preset x64-release-windows` then
   `cmake --build out\build\x64-release-windows --target mygame`.
4. Run it **from the build directory** (shaders and settings live there):
   `cd out\build\x64-release-windows && mygame.exe`.
5. Fill in the hooks below.

## The game class

Derive from `drk::Game::Applications::GameApplication`
([GameApplication.hpp](../src/Game/Applications/GameApplication.hpp)). It owns
the window/swapchain plumbing, the fixed-timestep physics loop, the parallel
per-frame system graph, the scene render and a 2D HUD pass. Your `main()` is
one call ([GameExtensions.hpp](../src/Game/Applications/GameExtensions.hpp)):

```cpp
return drk::Game::Applications::runGameApplication<MyGame>(
    [&](MyGame &game) { game.setLevelPath(levelPath); });
```

The constructor takes a single `EngineServices &` (every engine system,
resolved by dependency injection); the base class re-exposes each one as a
protected member (`registry`, `cameraSystem`, `physicsSystem`,
`sceneRenderer`, `assetManager`, ...).

| Hook | When | Use it for |
| --- | --- | --- |
| `onStart()` | once, before the first frame | camera (`cameraSystem.createCamera` + `globalSystem.setCamera`), lights, skybox, level, **pre-creating every gameplay entity** |
| `onFrame(dt)` | once per rendered frame | sampling input (GLFW), latching edge-triggered presses |
| `onFixedUpdate(dt)` | once per physics substep (1/60 s), 0..N times per frame | all gameplay simulation |
| `onPhysicsStepped(n)` | after the substep loop | clearing latched inputs when `n > 0` |
| `onLateFrame(dt, alpha)` | after physics wrote back to the nodes | placing the camera, interpolated with `alpha` |
| `onWarmUpStorages(registry)` | single-threaded, start of the system graph | `registry.storage<T>()` for each of **your** component types |
| `onBuildHud(extent)` | before the HUD pass | returning screen-space quads/discs (`HudElement`, NDC) |

`requestQuit()` ends the loop. `DRK_EXIT_AFTER=<frames>` and
`DRK_FRAMETIME=1` work in every game (clean auto-exit, frame-pacing report):
use them to verify a build without playing it.

## Building blocks

- **Entities** are plain `entt` entities. A visible object needs
  `Spatial<Relative>` + `Spatial<Absolute>` + a mesh reference; do not
  assemble that by hand, use a factory:
  - `Game::Prefabs::PrefabFactory` - colored boxes/spheres, composite
    prefabs (stairs, arch, corridor), static box colliders. Register your own
    prefab kinds with `registerPrefab()`
    ([PrefabRegistry.hpp](../src/Game/Prefabs/PrefabRegistry.hpp)); they then
    appear in the editor palette and serialize in levels automatically.
  - `Assets::AssetManager::instantiate(assetDirectory, position, rotation,
    scale)` - imported models (skinned or not) in the native format. Import
    with `drk.exe --export-asset <source.glb|fbx> assets/<name> [--config
    import.json]` or the editor's Assets panel.
- **Levels**: author in the editor (see [LevelEditor.md](LevelEditor.md)),
  load with `Game::Levels::LevelSerializer::load(registry, prefabFactory,
  path, true)`. The returned `LoadedLevel` carries the marker data (player
  spawn, spawner points, pickups, authored point lights).
  `Game::Levels::buildArena()` is a hardcoded test arena.
- **Physics** (Jolt): add a `Physics::Components::Body` to an entity that has
  both spatials; `PhysicsSystem::addBodies` creates the body on the next
  frame. Static geometry uses `Physics::Layers::NON_MOVING`, everything else
  `MOVING`. Raycasts: `PhysicsSystem::raycastStatic`. A character controller
  (Jolt `CharacterVirtual`) is game code - the `doomlike` branch's
  `PlayerSystem` is a working example.
- **Moving something**: write `Spatial<Relative>` then call
  `Spatials::Systems::SpatialSystem::makeDirty(registry, entity)`. Forgetting
  `makeDirty` means the change never reaches the GPU.
- **Lights**: `directionalLightSystem.createDirectionalLight` (sun, cascaded
  shadows), `pointLightSystem.createPointLight`, `spotlightSystem`. There is
  no ambient term: an unlit face is black.
- **Skybox**: `sceneRenderer.setSkybox(Skyboxes::SkyboxLoader::loadCubemapCross(...))`
  or `loadEquirectangular` for `.hdr`.
- **Gameplay systems**: plain classes owned by your game, called from
  `onFixedUpdate`. `Game::Behaviors::IBehaviorSystem` is an optional uniform
  interface for them.
- **Procedural animation**: `Game::Systems::SkeletalIk` (FABRIK/CCD on real
  skeleton chains), `SkeletalLegRig` and `LegRig` (procedural walking gaits).

## Rules that bite

- **Paths are relative to the build directory**: repository files are
  `../../../assets/...`, `../../../levels/...`. A wrong path throws during
  construction and can surface as an unrelated-looking Vulkan/VMA assertion.
- **Pool, do not create at runtime.** Create projectiles, enemies, effects
  and lights in `onStart` and park/recycle them. Light GPU slots are iterated
  linearly by the shaders (a destroyed light leaves a ghost) and shadow-atlas
  tiles are never freed; each point light costs six of them.
- **Never read `Spatial<Absolute>` in `onFixedUpdate`**: it is recomputed
  once per rendered frame, after the substeps. Compose from `Spatial<Relative>`
  up the `Node.parent` chain instead
  (`Game::Systems::computeCurrentWorldTransform`).
- **The system graph is parallel and `entt` pool creation is not
  thread-safe.** Declare your component types in `onWarmUpStorages`; do not
  create entities or first-touch a new component type from engine callbacks.
- **Namespaces**: inside `drk::Game::*`, write `drk::Editors::X` and
  `drk::Scenes::X` fully qualified - `drk::Game::Editors` / `Levels` exist and
  unqualified lookup stops at the nearest match.
- Forward is **-Z**, up is **+Y**, units are metres.
- Imported models collide with nothing yet (no physics body is generated for
  `AssetManager` instances); use prefab boxes as colliders.
