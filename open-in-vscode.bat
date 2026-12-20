@echo off
setlocal

rem This machine has two Visual Studio installs (2022 Professional and 2026
rem Professional). CMakePresets.json's Ninja+cl.exe configuration has no
rem reliable way to pin which one CMake Tools auto-detects for environment
rem injection (a known upstream limitation - see AGENTS.md), so it sometimes
rem picks 2026, which is not the toolchain this project builds with. Launching
rem VS Code from inside the VS2022 developer environment sidesteps the
rem ambiguity entirely: PATH/INCLUDE/LIB already point unambiguously at
rem VS2022 before CMake Tools ever runs, so its own detection has nothing
rem left to guess. Use this instead of opening the folder from Explorer/Start
rem Menu/a plain terminal when you want the CMake Tools status bar (Build/F7,
rem Debug/Release preset picker) to work without manual vcvars juggling.

rem Default, overridable via .env (see .env.example) - needed on machines
rem where VS2022 isn't Professional, or isn't at this path.
set "VS_VCVARS64=C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"

set "ENV_FILE=%~dp0.env"
if not exist "%ENV_FILE%" set "ENV_FILE=%~dp0.env.example"
if exist "%ENV_FILE%" (
    for /f "usebackq eol=# tokens=1,* delims==" %%A in ("%ENV_FILE%") do (
        if not "%%A"=="" set "%%A=%%B"
    )
)

if not exist "%VS_VCVARS64%" (
    echo [open-in-vscode] VS_VCVARS64 not found: "%VS_VCVARS64%"
    echo Copy .env.example to .env and point VS_VCVARS64 at your Visual Studio's vcvars64.bat.
    exit /b 1
)

call "%VS_VCVARS64%"
code "%~dp0"
