@echo off
rem Builds and packages Starlene's Big Naturals on Windows.
rem It makes one installable mod:
rem   dist\starlenes-big-naturals-<version>-windows-x86_64.zip
rem Needs Python 3, CMake 3.20+ and Visual Studio 2019+ (or its Build Tools) with C++.
rem Ninja is used when found; otherwise the Visual Studio generator.
rem   build.cmd            build and package
rem   build.cmd clean      the same from a fresh build folder
setlocal EnableExtensions
cd /d "%~dp0"

if /i "%~1"=="clean" if exist build rmdir /s /q build

where python >nul 2>nul || (echo build.cmd: Python 3 is needed on PATH & exit /b 1)
where cmake  >nul 2>nul || (echo build.cmd: CMake 3.20 or newer is needed on PATH & exit /b 1)

rem The MSVC compiler: use the open developer prompt, else find Visual Studio with vswhere.
where cl >nul 2>nul
if errorlevel 1 (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  if not exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" (
    echo build.cmd: Visual Studio with C++ was not found & exit /b 1
  )
  for /f "usebackq delims=" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%v"
)
if defined VSDIR (
  if not exist "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" (echo build.cmd: no vcvars64.bat in "%VSDIR%" & exit /b 1)
  call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)

rem The OpenRAC mod SDK that sdk.lock pins, downloaded and checked into .sdk\ (once).
set "SDK="
for /f "usebackq delims=" %%v in (`python -c "import json;print(json.load(open('sdk.lock'))['version'])"`) do set "SDKVER=%%v"
if defined SDKVER if exist ".sdk\openrac-mod-sdk-%SDKVER%\cmake\OpenRACModConfig.cmake" set "SDK=%CD%\.sdk\openrac-mod-sdk-%SDKVER%"
if not defined SDK for /f "usebackq delims=" %%s in (`python tools\fetch_sdk.py`) do set "SDK=%%s"
if not defined SDK (echo build.cmd: could not get the OpenRAC mod SDK & exit /b 1)
echo SDK: %SDK%

where ninja >nul 2>nul
if errorlevel 1 (
  cmake -S . -B build -A x64 || exit /b 1
) else (
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || exit /b 1
)
cmake --build build --config Release || exit /b 1

python "%SDK%\tools\package_mod.py" build\package\starlenes_big_naturals -o dist || exit /b 1
echo.
echo Done: the archive is in dist\. In the OpenRAC launcher: Mods, Add a mod, and choose it.
exit /b 0
