@echo off
setlocal enabledelayedexpansion
rem ============================================================
rem  SFTrueBlur.sf — сборка через TDM-GCC (32-bit, MinGW)
rem  Использование:  build_gcc.bat
rem  libstdc++ не нужна: линковка с -nodefaultlibs,
rem  operator new/delete — в src\cxx_runtime.cpp
rem ============================================================

set "GCC=C:\TDM-GCC-64\bin\g++.exe"
set "ROOT=%~dp0"
set "OBJ=%ROOT%build_gcc"
set "OUT=%ROOT%build_gcc\SFTrueBlur.sf"

if not exist "%GCC%" goto no_gcc

echo GCC: %GCC%
echo.

if not exist "%OBJ%" mkdir "%OBJ%"

set "FLAGS=-m32 -std=c++17 -O1 -fno-exceptions -I%ROOT%src -I%ROOT%third_party\imgui -I%ROOT%third_party\imgui\backends -w"

set "SRCS=src\dllmain.cpp src\plugin.cpp src\menu.cpp src\sf_shim.cpp src\TrueBlur.cpp src\cxx_runtime.cpp third_party\imgui\imgui.cpp third_party\imgui\imgui_draw.cpp third_party\imgui\imgui_tables.cpp third_party\imgui\imgui_widgets.cpp third_party\imgui\backends\imgui_impl_dx9.cpp third_party\imgui\backends\imgui_impl_win32.cpp"

set "OBJS="
for %%f in (%SRCS%) do (
    set "name=%%~nf"
    set "dst=%OBJ%\!name!.o"
    echo [CXX] %%f
    "%GCC%" %FLAGS% -c "%ROOT%%%f" -o "!dst!"
    if errorlevel 1 (
        echo FAILED: %%f
        pause
        exit /b 1
    )
    set "OBJS=!OBJS! "!dst!""
)

echo [LINK] SFTrueBlur.sf
"%GCC%" -m32 -shared -o "%OUT%" !OBJS! -nodefaultlibs -lbcrypt -lcomctl32 -ld3d9 -ldwmapi -luser32 -lwindowscodecs -lole32 -luuid -lgdi32 -lshell32 -ladvapi32 -Wl,--start-group -lmingw32 -lgcc -lmoldname -lmingwex -lmsvcrt -lkernel32 -lm -Wl,--end-group
if errorlevel 1 (
    echo LINK FAILED
    pause
    exit /b 1
)

echo OK: %OUT%
pause
exit /b 0

:no_gcc
echo g++ not found: %GCC%
pause
exit /b 1
