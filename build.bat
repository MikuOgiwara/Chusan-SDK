@echo off
rem build.bat <mod folder> [game mods folder]
rem Builds the mod (32-bit, Release). With a second argument, also copies the
rem DLL there. Close the game first: Windows locks a DLL that is in use.
setlocal
if "%~1"=="" goto usage
if not exist "%~1\CMakeLists.txt" (
    echo ERROR: "%~1" has no CMakeLists.txt, it is not a mod folder.
    exit /b 1
)
set "SDK=%~dp0"
set "SDK=%SDK:~0,-1%"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "CMAKE="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "CMAKE=%%i"
if not defined CMAKE (
    echo ERROR: Visual Studio with C++ and CMake was not found.
    echo Install Visual Studio Community, it is free, and tick
    echo "Desktop development with C++". See docs\GETTING_STARTED.md, step 1.
    exit /b 1
)

"%CMAKE%" -S "%~1" -B "%~1\build" -A Win32 "-DCHUSAN_SDK:PATH=%SDK%" || exit /b 1
"%CMAKE%" --build "%~1\build" --config Release || exit /b 1

echo.
set "FAILED="
for /r "%~1\build" %%f in (*.dll) do call :built "%%f" "%~2"
if defined FAILED exit /b 1
exit /b 0

:built
echo Built: %~1
if "%~2"=="" exit /b 0
copy /y "%~1" "%~2\" >nul
if errorlevel 1 (
    echo ERROR: could not copy to "%~2". Does the folder exist? Is the game closed?
    set "FAILED=1"
    exit /b 1
)
echo Copied to: %~2
exit /b 0

:usage
echo Usage:   build.bat ^<mod folder^> [game mods folder]
echo Example: build.bat my_mod "D:\game\bin\mods"
exit /b 1
