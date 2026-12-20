# Notes for coding agents — how to build & run this project

Hard-won knowledge from previous sessions. Read this before fighting CMake.
Making a new game on the engine: [docs/NewGame.md](docs/NewGame.md).

## Repository layout

- `main` is the **engine**: `drkengine` (static lib), `drk` (editor) and
  `drksample` (minimal example game, `src/Sample/`). `src/Game/` is the
  generic game framework (game loop base class, prefabs, levels, HUD pass,
  procedural IK) and is part of `drkengine`.
- A game is `main` plus its own `src/<Name>/` directory and executable; it
  lives on its own branch (`doomlike` adds `src/Doomlike/` → `drkgame`, with
  its notes in `docs/Doomlike.md`). Keep game-specific code out of the
  engine directories so engine work merges cleanly both ways.
- `assets/materials`, `assets/skyboxes`, `assets/decals`, `assets/ph_*` and
  `art/` are local third-party libraries (~30 GB), gitignored on purpose.
  The editor works without them (empty libraries).

## TL;DR build recipe (Windows, the only supported host)

Everything must run inside a **Visual Studio 2022 x64** developer environment
(the presets use Ninja + `cl.exe`). From any shell:

```bat
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
cmake --preset x64-release-windows
cmake --build out\build\x64-release-windows --target drksample
```

Presets: `x64-debug-windows`, `x64-release-windows`, `x64-release-debug-windows`
(RelWithDebInfo). Targets: `drkengine` (static lib), `drk` (editor),
`drksample` (example game). `VCPKG_ROOT` and `VULKAN_SDK` must be set (they are, machine-wide).

## The traps — in decreasing order of time lost to them

1. **"Missing dependency at configure time" (VulkanMemoryAllocator, Vulkan, ...)
   or ninja `rules.ninja not found` almost always means the CMake cache was
   clobbered**, usually by the VS Code CMake Tools extension auto-configuring
   with its **VS 2026 (v18) preview kit** and the wrong vcpkg toolchain. It is
   NOT a real missing package — dependencies come from the vcpkg manifest and
   resolve fine with the right environment. Fix:

   ```bat
   call "...\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
   cmake --preset x64-release-windows --fresh
   ```

   Do not "fix" it by editing CMakeLists.txt or adding FetchContent for the
   "missing" package. If VS Code is open, its CMake Tools may re-clobber after
   you reconfigure; prefer building from a terminal it does not control.

   Root cause: this machine has both VS2022 and VS2026 installed, and CMake
   Tools has no reliable way to pin which one it auto-detects for a Ninja+
   cl.exe preset (upstream limitation, not fixable from `CMakePresets.json`
   alone - confirmed via microsoft/vscode-cmake-tools issues #2423 and #2912).
   Opening the project with `open-in-vscode.bat` (repo root) instead of via
   Explorer/Start Menu launches VS Code from inside the VS2022 developer
   environment, so CMake Tools has nothing ambiguous left to guess and its
   standard status-bar Build/F7 stays usable without the manual vcvars dance
   above. Its default VS path (and the literal one in the TL;DR recipe above)
   is this machine's; if a different machine's VS2022 lives elsewhere, copy
   `.env.example` to `.env` and set `VS_VCVARS64` there instead of editing
   the script.

2. **Compiler output is flooded with `Remarque : inclusion du fichier` lines**
   (`/showIncludes`, French locale). Filter them or read only the tail:
   PowerShell: `$out | Where-Object { $_ -notmatch 'inclusion du fichier' }`.
   An exit code of 0 + a final `Linking CXX executable` line = success.

3. **taskflow 3.9.0 needs a local patch with MSVC 14.44**: if taskflow fails to
   compile about `chrono`, add `#include <chrono>` to
   `out\build\<preset>\vcpkg_installed\x64-windows\include\taskflow\utility\math.hpp`.
   The patch lives per build dir and is lost when vcpkg reinstalls - which a
   plain CMake reconfigure (e.g. after editing `CMakeLists.txt`) can trigger.

4. **Jolt's vcpkg config exports `_HAS_EXCEPTIONS=0`**; CMakeLists strips it
   from the imported target (search `_HAS_EXCEPTIONS` around line ~420). Keep
   that block: removing it turns STL throws into silent 0xC0000409 fastfails
   at startup.

5. **FetchContent deps are pinned** (imgui `v1.92.2b-docking` must match the
   vendored backends in `src/ImGui/`; ImGuizmo `9fb663e`). Do not bump them
   casually.

## Running

Executables **must run with the build directory as working directory**
(compiled shaders `shaders/spv/`, `settings.json` live there):

```bat
cd out\build\x64-release-windows
drksample.exe ..\..\..\levels\example.json  :: example game; no arg = built-in arena
drk.exe                                     :: editor
```

- **Never inject synthetic input.** To check that a game is alive without
  touching it, poll its window title (`MainWindowTitle`) or use the hooks
  below; the user does visual verification of gameplay themselves.
- Debug builds enable the Vulkan validation layers (slow, thorough); release
  currently also loads them — expect layer chatter on stderr.
- Test hooks, enabled by environment variables:
  - every game (`GameApplication`): `DRK_EXIT_AFTER=<frames>` closes cleanly
    after N frames (exit code 0 = launched, ran, shut down without crashing);
    `DRK_FRAMETIME=1` prints a frame-pacing report every ~600 frames.
  - editor (`drk`): `DRK_EXIT_AFTER`, `DRK_SCREENSHOT=<png>`,
    `DRK_TEST_LOAD_LEVEL`, `DRK_TEST_CAMERA`, `DRK_TEST_PLACE_MODEL`,
    `DRK_TEST_APPLY_MATERIAL`, `DRK_TEST_SKYBOX`, `DRK_TEST_PLACE_DECAL`,
    `DRK_TEST_SAVE_SCENE` — each mimics the matching panel action so a
    feature can be verified from a screenshot or the saved scene JSON (see
    `Root::run()`).
- Startup crashes can be intermittent (thread races): one clean run proves
  little, launch 20+ times and count. Games print a symbolized stack trace
  on crash (`Applications/CrashDiagnostics.hpp`); use the
  `x64-release-debug-windows` preset to get names.

## Engine conventions that bite

- **Pooling doctrine: zero runtime entity creation/destruction in a game.**
  Projectiles, enemies, editor lights are pre-created and parked/recycled.
  GPU store slots for lights are iterated linearly by the shaders; destroying
  a light entity leaves a ghost light. Follow the parked/recycle patterns.
- Fixed-timestep physics (1/60) with camera interpolation
  (`PhysicsSystem::getInterpolationAlpha()`); gameplay runs in the
  `GameApplication::onFixedUpdate` substeps, edge inputs are latched in
  `onFrame` until a substep consumed them.
- Forward is **-Z**, up is +Y; the arena floor top sits at y=0 (slab centered
  at y=-0.5, size.y=1). `CharacterVirtual` walks slopes up to 50°.
- New static geometry: create entities with both `Spatial<Relative>` and
  `Spatial<Absolute>` plus a `Physics::Components::Body`;
  `PhysicsSystem::addBodies` picks them up on the next frame (colliders do
  not exist the same frame they are declared).
- The per-frame system graph is parallel (Taskflow) and `entt` creates a
  component pool lazily on first touch, which is not thread-safe: every
  component type touched inside the graph must be listed in
  `Engine/ComponentStorageWarmup.hpp` (engine types) or the game's
  `onWarmUpStorages()` (game types). The symptom of a missing one is a rare
  access violation at startup, in an unrelated `registry.get`.
- `CMakeLists.txt` lists sources explicitly: a new `.cpp` that is not added
  there (or to the game's `.cmake` file) is not compiled.
