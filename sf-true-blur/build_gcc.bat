@echo off
setlocal enabledelayedexpansion
rem ============================================================
rem  SFTrueBlur.sf — сборка через TDM-GCC (32-bit, MinGW)
rem  Использование:  build_gcc.bat
rem  SDK: поправь set SDK= если папка SFAPI лежит elsewhere
rem ============================================================

set "GCC=C:\TDM-GCC-64\bin\g++.exe"
set "ROOT=%~dp0"
set "SDK=%ROOT%..\SAMPFUNCS-SDK-5.7.1 (1)\cmake-sf-plugin\lib\SFAPI"
set "OBJ=%ROOT%build_gcc"
set "OUT=%ROOT%build_gcc\SFTrueBlur.sf"

if not exist "%GCC%" (
    echo g++ not found: %GCC%
    pause
    exit /b 1
)

if not exist "%SDK%\SAMPFUNCS_API.h" (
    set "SDK=C:\Games\popa\vpn\NexaOilBot\NexaOilBot\SAMPFUNCS-SDK-5.7.1 (1)\cmake-sf-plugin\lib\SFAPI"
)
if not exist "%SDK%\SAMPFUNCS_API.h" (
    echo SDK not found: SAMPFUNCS_API.h is missing in %SDK%
    echo Fix the set SDK= line at the top of this file.
    pause
    exit /b 1
)

echo GCC: %GCC%
echo SDK: %SDK%
echo.

if not exist "%OBJ%" mkdir "%OBJ%"

rem  -DSAMPFUNCS_API= : SF API без dllimport — вызовы идут на шимы из src\sf_shim.cpp
set "FLAGS=-m32 -std=c++17 -O1 -DSAMPFUNCS_SAMPVER_037R3_1 -DSAMPFUNCS_API= -I%ROOT%src -w"

set "SRCS=src\dllmain.cpp src\plugin.cpp src\sf_shim.cpp src\TrueBlur.cpp"

set "OBJS="
for %%f in (%SRCS%) do (
    set "name=%%~nf"
    set "dst=%OBJ%\!name!.o"
    echo [CXX] %%f
    "%GCC%" %FLAGS% -I"%SDK%" -c "%ROOT%%%f" -o "!dst!"
    if errorlevel 1 (
        echo FAILED: %%f
        pause
        exit /b 1
    )
    set "OBJS=!OBJS! "!dst!""
)

echo [LINK] SFTrueBlur.sf
"%GCC%" -m32 -shared -o "%OUT%" !OBJS! "%SDK%\SAMPFUNCS.lib" -static-libgcc -static-libstdc++ -ld3d9 -luser32 -lole32 -luuid
if errorlevel 1 (
    echo LINK FAILED
    pause
    exit /b 1
)

echo OK: %OUT%
pause
exit /b 0
