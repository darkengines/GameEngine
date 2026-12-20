# GameEngine [![CodeFactor](https://www.codefactor.io/repository/github/darkengines/gameengine/badge)](https://www.codefactor.io/repository/github/darkengines/gameengine)

## How to build

Install the [Vulkan SDK](https://vulkan.lunarg.com/).  
Set **VULKAN_SDK** environment variable to the vulkan SDK root directory path.  
  
Install [vcpkg](https://vcpkg.io/en/getting-started.html).  
Set **VCPKG_ROOT** environment variable to the vcpkg root directory path.
  
Install [CMake](https://cmake.org/).

Use [CMakePresets](https://github.com/microsoft/vscode-cmake-tools/blob/main/docs/cmake-presets.md).

Copy `.env.example` to `.env` if your machine needs a different Visual
Studio install than the default `open-in-vscode.bat` assumes (see below), or
if you'd rather scope `VCPKG_ROOT`/`VULKAN_SDK` to this project instead of
setting them machine-wide. `.env` is gitignored — it's per-machine, never
committed.

## Build (command line, Windows)

The presets use the **Ninja** generator with **cl.exe**, so the commands must run
inside a Visual Studio developer environment: open an *x64 Native Tools Command
Prompt for VS 2022*, or run
`"C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"`
in your shell first. `VCPKG_ROOT` and `VULKAN_SDK` must be set.

```bat
:: configure (once per preset; --fresh if switching toolchains)
cmake --preset x64-debug-windows          :: Debug
cmake --preset x64-release-windows        :: Release
cmake --preset x64-release-debug-windows  :: RelWithDebInfo (profiling with symbols)

:: build (a build preset of the same name exists for each of the three above)
cmake --build --preset x64-debug-windows
cmake --build out\build\x64-debug-windows --target drk      :: editor only
cmake --build out\build\x64-debug-windows --target drksample :: example game only
```

## Run

The executables live in the build directory and **must be run with it as the
working directory** — the SPIR-V shaders (`shaders/spv/`), `settings.json` and
`imgui.ini` are generated there:

```bat
cd out\build\x64-debug-windows
drk.exe [optional\path\to\model.fbx]     :: editor
drksample.exe [optional\path\to\level.json] :: example game
```

`drksample` is the smallest game built on the engine (`src/Sample/`): it
loads the level given as argument (relative paths are resolved from the
working directory, i.e. the build dir) or a built-in arena, drops a few
physics boxes and orbits a camera around them. It is the template for a new
game: see [docs/NewGame.md](docs/NewGame.md).

```bat
cd out\build\x64-release-windows
drksample.exe ..\..\..\levels\example.json
```

Actual games live on their own branch as `main` plus one `src/<Name>/`
directory (e.g. branch `doomlike`: a wave-survival FPS, target `drkgame`).

## Level editing

Levels are authored in the `drk` editor (Prefabs panel) and saved as JSON:
see [docs/LevelEditor.md](docs/LevelEditor.md) for the prefab catalogue and
workflow.

## Debug

- **VS Code**: open the project with `open-in-vscode.bat` (double-click, or
  run it from a plain terminal) instead of opening the folder directly —
  it launches VS Code from inside the VS2022 developer environment, which
  is what lets CMake Tools' standard build UI (status bar preset picker,
  F7) work without manually running `vcvars64.bat` per command. This
  matters because the machine may have more than one Visual Studio install
  (e.g. a preview/newer version alongside 2022); CMake Tools has no
  reliable way to pin which one it auto-detects for a Ninja+cl.exe preset,
  so opening VS Code with the right environment already active sidesteps
  the ambiguity instead of hitting it. It defaults to VS2022 Professional's
  default install path — if yours differs (edition, drive, version), copy
  `.env.example` to `.env` and set `VS_VCVARS64`. `.vscode/launch.json` provides
  launch configurations for both executables in Debug and Release — pick
  one and press F5 (they set the working directory correctly). Build
  first: CMake Tools' status bar lets you pick the configure preset (also
  a build preset of the same name — see `CMakePresets.json`) and press F7.
  If a build ever looks stale or configure fails with a missing-package
  error despite nothing being uninstalled, see the Troubleshooting note
  below — VS Code's CMake Tools may have reconfigured the cache with the
  wrong toolchain.
- **Visual Studio**: *File → Open → Folder* on the repository; VS picks up
  `CMakePresets.json` natively. Select the preset and the startup item
  (`drk.exe` or `drksample.exe`), then F5.

Troubleshooting: if a configure suddenly targets the wrong Visual Studio
toolchain (e.g. this machine has both 2022 and a newer version installed, and
CMake Tools guessed wrong), the values are cached — reconfigure with
`--fresh` from a VS2022 developer prompt (`open-in-vscode.bat` sets this up
for VS Code's integrated terminal too), or delete
`out\build\<preset>\CMakeCache.txt`.