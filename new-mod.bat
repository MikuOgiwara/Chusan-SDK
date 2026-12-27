@echo off
rem new-mod.bat <name>: makes the folder <name> here, with a mod that builds.
setlocal
if "%~1"=="" (
    echo Usage:   new-mod.bat ^<name^>
    echo Example: new-mod.bat my_mod
    exit /b 1
)
set "NAME=%~1"
set "SDK=%~dp0"
set "SDK=%SDK:~0,-1%"
powershell -NoProfile -Command "if ($env:NAME -cnotmatch '^[A-Za-z][A-Za-z0-9_]*$') { exit 1 }"
if errorlevel 1 (
    echo ERROR: use only letters, digits and _ in the name, starting with a letter.
    exit /b 1
)
if exist "%NAME%" (
    echo ERROR: "%NAME%" already exists here.
    exit /b 1
)
mkdir "%NAME%" || exit /b 1
powershell -NoProfile -Command "$ErrorActionPreference = 'Stop'; foreach ($f in 'CMakeLists.txt', 'main.cpp') { $t = [IO.File]::ReadAllText($env:SDK + '\template\' + $f); $t = $t.Replace('MY_MOD', $env:NAME).Replace('SDK_PATH', $env:SDK.Replace('\', '/')); [IO.File]::WriteAllText((Get-Location).Path + '\' + $env:NAME + '\' + $f, $t) }" || exit /b 1
echo Created %NAME%\main.cpp
echo Next: "%SDK%\build.bat" %NAME%
exit /b 0
