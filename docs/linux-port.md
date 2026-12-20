# Linux port — step 0: inventory of Windows-only assumptions

Analysis only. Nothing here was built on Linux; findings come from reading the
CMake files, presets, `src/` and the docs. Difficulty: **trivial** (a few lines),
**mechanical** (many small edits, no decisions), **needs design** (a decision or
new abstraction is required).

## Inventory

### Build system / toolchain

| # | Blocker | Where | Difficulty |
|---|---------|-------|-----------|
| 1 | MSVC-only flags `/bigobj`, `/EHsc` are set unconditionally and would be rejected or misread by gcc/clang | `CMakeLists.txt` top | trivial — wrap in `if(MSVC)`; GCC/Clang need nothing (exceptions on by default; `-Wa,-mbig-obj` is MinGW only) |
| 2 | Shader compile uses `$ENV{VULKAN_SDK}/Bin/glslc.exe` (capital `Bin`, `.exe`); there is also a stray empty `COMMAND` line in the custom command | `CMakeLists.txt` (GLSL loop) | trivial — use `find_program(glslc)` / `Vulkan_GLSLC_EXECUTABLE` from `find_package(Vulkan COMPONENTS glslc)` |
| 3 | `fruit` linked by hard path `${CMAKE_BINARY_DIR}/vcpkg_installed/${VCPKG_TARGET_TRIPLET}/lib/fruit.lib` — `.lib` suffix, vcpkg-layout-dependent | `CMakeLists.txt` (last link lines) | trivial — link the imported target `fruit` (`find_package(fruit CONFIG)` is already called). Debug triplet libs live in `debug/lib`, so the current path is also wrong for Debug on any OS |
| 4 | Jolt workaround strips `_HAS_EXCEPTIONS` from `Jolt::Jolt`'s interface definitions; this is an MSVC STL macro. Harmless on Linux (filter just matches nothing) but should be re-checked: does the Linux vcpkg Jolt build also disable exceptions / RTTI? | `CMakeLists.txt` | trivial to verify, unknown until built |
| 5 | Presets: every real preset inherits `windows-base` (`cl.exe`, condition `hostSystemName == Windows`) or `clang-base` (`clang-cl`, `toolset: ClangCL`, both MSVC-driver). No preset works on Linux | `CMakePresets.json` | trivial — see `x64-debug-linux` sketch added in this PR |
| 6 | `execute_process(COMMAND cmake -E environment)` at the top of CMakeLists dumps the environment on every configure (noise, leaks env into logs). Not Linux-specific | `CMakeLists.txt` | trivial — delete |
| 7 | `project(drk CXX)` is called *after* flags are set and `add_compile_definitions`; `CMAKE_CXX_FLAGS` set before `project()` is fragile with some generators | `CMakeLists.txt` | trivial |
| 8 | `file(GLOB HEADERS ...)` lists thousands of explicit paths; `SOURCES` is built the same way. Include-path case was not exhaustively checked (only spot-checked); a case mismatch will surface at the first Linux compile | `CMakeLists.txt` | none |
| 9 | vcpkg: manifest is portable, but the triplet is implicit. Linux needs `x64-linux` (default) and the system packages vcpkg wants (`pkg-config`, `autoconf`, `libx11-dev`/`xorg-dev`, `libxkbcommon-dev`, `wayland` dev packages for glfw3). `VCPKG_ROOT` must exist for the preset toolchain path | `vcpkg.json`, presets | mechanical (documentation + CI image) |
| 10 | Vulkan SDK: Linux needs `VULKAN_SDK` (from the LunarG tarball) or distro packages `libvulkan-dev`, `glslc`/`shaderc`, validation layers | `README.md` | trivial |
| 11 | FetchContent deps (imgui v1.92.2b-docking, imgui-filebrowser `origin/master`, ImGuizmo, meshoptimizer) are pure C++/portable. `imgui-filebrowser` is unpinned (`origin/master`) and uses `std::filesystem` plus platform drive-letter code on Windows; expect it to work, but pin it | `dependencies/CMakeLists.txt` | trivial |
| 12 | `imgui` lib is built from `*.cpp` in the imgui root only (no backends) — portable; the engine carries its own backend copies in `src/ImGui` | `dependencies/CMakeLists.txt` | none |
| 13 | Compiler dialect: C++20 with a heavily templated entt/taskflow/vulkan-hpp code base, built only with MSVC so far. Expect a first-compile wave of gcc/clang strictness errors (missing `<cstdint>`/`<algorithm>` includes, two-phase lookup, `typename`, designated-initializer ordering, narrowing in braces, `alignas`/packing) | whole `src/` | **needs design** only in the sense of unknown volume; individually mechanical. Prefer clang first (closest to MSVC leniency on templates, same compiler for CI) |
| 14 | `VULKAN_HPP_NO_CONSTRUCTORS` + designated initializers: gcc requires declaration order, MSVC less so | engine-wide | mechanical |

### Platform code in `src/`

Very little. Grep for `_WIN32`, `_MSC_VER`, `windows.h`, `HWND`, `#pragma comment`,
`__declspec`, `fopen_s`, wide strings, `_aligned_*`, `OutputDebugString` found only:

| # | Blocker | Where | Difficulty |
|---|---------|-------|-----------|
| 15 | **Crash diagnostics**: `windows.h` + `dbghelp.h`, `#pragma comment(lib, "dbghelp.lib")`, `AddVectoredExceptionHandler`, `CaptureStackBackTrace`, `SymFromAddr`. Already guarded by `#if defined(_MSC_VER)`, so on Linux it compiles to just the `std::set_terminate` handler. Nothing breaks, but no stack traces | `src/Applications/CrashDiagnostics.hpp`, duplicated in `src/main.cpp` (lines ~41-130) | trivial to compile; **mechanical** to add a Linux equivalent (`<execinfo.h>` `backtrace_symbols_fd` in a `SIGSEGV`/`SIGABRT` handler, or C++23 `<stacktrace>`). Note `main.cpp` duplicates this block instead of using the header; dedupe first |
| 16 | `_DEBUG && _MSC_VER` CRT report-mode block (`_CrtSetReportMode`, `_set_invalid_parameter_handler`) | `src/main.cpp` ~84 | none — already guarded |
| 17 | `#pragma warning(disable: 4127)` MSVC pragma (unknown pragma on gcc is a warning only) | one file | trivial |
| 18 | ImGui GLFW backend copy has `_WIN32` WndProc subclassing and `<unistd.h>` branch for non-Windows | `src/ImGui/imgui_impl_glfw.cpp` | none — upstream code, already cross-platform. Re-verify it is built with `GLFW_EXPOSE_NATIVE_X11/WAYLAND` only if multi-viewport native handles are used |
| 19 | Windowing is GLFW + Vulkan surface via `glfwGetRequiredInstanceExtensions` (`Windows::Window::getVulkanInstanceExtension`); `implementations.hpp` defines `GLFW_INCLUDE_VULKAN`. No Win32 window code | `src/Windows`, `src/Devices/DeviceContext.cpp` | none expected. Needs a runtime check under X11 and Wayland (e.g. GLFW Wayland has no window positioning, no cursor warping; `FlyCamController` / FPS mouse-look uses cursor capture — verify `GLFW_CURSOR_DISABLED` + raw motion support) |
| 20 | Vulkan device selection / required extensions come from `settings.json`/`VulkanInstanceConfiguration`; any requirement that is Windows-driver-specific (e.g. a particular present mode or swapchain format) is untested elsewhere. The engine appears to use Vulkan 1.3 features (shaders compile with `--target-env=vulkan1.3`) and descriptor indexing; verify Mesa (RADV/ANV) exposes every feature requested in `Devices/Device.cpp` | `src/Devices` | **needs design** only if a feature is missing (e.g. llvmpipe CI cannot run it) |

### Filesystem and paths

| # | Blocker | Where | Difficulty |
|---|---------|-------|-----------|
| 21 | **Working-directory assumption**: assets, skyboxes, decals, materials and levels are addressed relative to a build dir exactly three levels deep: `"../../../assets/..."` (`out/build/<preset>`). Same layout works on Linux with the same preset `binaryDir`, but it silently breaks for any other build dir or for an installed binary. ~10 hard-coded sites: `Root.cpp`, `SampleGame.hpp`, `AssetBrowserPanel.cpp`, `MaterialEditorPanel.cpp`, `DecalsPanel.cpp`, `SkyboxPanel.cpp`, `ScenePalette.cpp`; asset manifests persist the authored string in `ModelInstance::assetDirectory` | see left | **needs design** — introduce one `AssetRoot` resolved at startup (env var / CLI / walk up to find `assets/`), and keep the stored string repo-relative. Not required for the first Linux build (same layout works) |
| 22 | `shaders/spv/*.spv` and `settings.json`, `imgui.ini` are loaded relative to the CWD; `file(GENERATE OUTPUT settings.json)` places them in the build dir. Works on Linux if run from the build dir; fragile otherwise | `*Pipeline.cpp`, `Configuration/Extensions.hpp` | mechanical (resolve relative to executable dir via `/proc/self/exe`) |
| 23 | Paths are `std::filesystem::path` throughout; manifests serialize with `generic_string()` (forward slashes). Grep found no backslash path literals or drive letters in code | `src/` | none. Existing saved levels/assets authored on Windows should be fine; add a test that loads `levels/example.json` |
| 24 | Case sensitivity: `#include` case was only spot-checked, see item 8. **Asset file names are the unknown**: manifests reference texture files by name (none ship in the repo, so this was not checked); a case mismatch only shows up at runtime on ext4 | `assets/`, `levels/` | mechanical, discovered at run time |
| 25 | `.exe` references in docs/comments (`drk.exe`, `drksample.exe`, `drkgame.exe`, `glslc.exe`) and `.bat` helpers (`open-in-vscode.bat`) | `docs/*.md`, `AGENTS.md`, comments | trivial |
| 26 | Line endings: sources are authored on Windows; check `.gitattributes`/`core.autocrlf`. `file(READ/WRITE)` in dependencies patches `ImGuizmo.h` with `\n` | repo | trivial |
| 27 | Local third-party libraries (`assets/materials`, `skyboxes`, `decals`, `art/`, ~30 GB) are gitignored; Linux builds run with empty libraries, the editor already tolerates that | AGENTS.md | none |

### Docs / agent guides that are Windows-only

`AGENTS.md` (entire build recipe, VS2022/VS2026 trap, `vcvars64.bat`, taskflow/MSVC
14.44 patch note) and `README.md` assume Windows. The taskflow patch trap is
MSVC-specific and should be marked as such. Needs a Linux section once a build works.

## Proposed order of attack

1. **Toolchain (CMake only, no C++ edits)** — items 1, 2, 3, 5, 6, 9, 10.
   Goal: `cmake --preset x64-debug-linux` configures and `Shaders` target builds.
   Use the `x64-debug-linux` preset sketch from this PR (untested). Pin
   `imgui-filebrowser` (item 11).
2. **Compile `drkengine` with clang, then gcc** — items 4, 13, 14, 17. Expect the
   bulk of the work here; fix by category, one commit per category. Gate: `drkengine`
   static lib builds.
3. **Link and launch headless-ish** — items 15, 16, 19, 20. Build `drksample`,
   run under `xvfb` + Mesa llvmpipe/lavapipe to see how far startup gets; add the
   `backtrace`-based crash handler (and dedupe `main.cpp` vs `CrashDiagnostics.hpp`)
   because step 3 will crash.
4. **Windowing/input on real hardware** — item 19 under X11 and Wayland; cursor
   capture, key mapping, DPI/scale, multi-viewport ImGui.
5. **Filesystem** — items 21, 22, 24, 25: asset-root abstraction, exe-relative
   resources, case audit of assets, docs rename.
6. **CI + docs** — Linux job (container with vulkan SDK, lavapipe), update
   `AGENTS.md`/`README.md`, mark Windows-only traps as such.

## Overall assessment

The source tree is surprisingly clean: all Win32 use is confined to crash
diagnostics (already `_MSC_VER`-guarded) and the vendored ImGui backend (already
portable). The real work is the **build system** (hard-coded `glslc.exe`,
`fruit.lib`, MSVC flags, Windows-only presets) and the **first gcc/clang compile**
of a codebase that has only ever seen MSVC. Runtime risks are asset path
assumptions (`../../../assets`) and Vulkan feature availability on Mesa.
