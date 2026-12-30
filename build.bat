@echo off
REM ============================================
REM  MiniWorld build script (MinGW g++ required)
REM  Default compiler: C:\Algo Bootstrap\mingw64\bin\g++.exe
REM  Usage:
REM    build.bat        -> build MiniWorld.exe
REM    build.bat test   -> build and run logic tests
REM ============================================
setlocal
cd /d "%~dp0"

set "GXX=C:\Algo Bootstrap\mingw64\bin\g++.exe"
if not exist "%GXX%" set "GXX=g++"

if "%1"=="test" (
    echo [1/2] Compiling logic tests...
    "%GXX%" -std=c++17 -O2 -Isrc -o logic_test.exe tests\logic_test.cpp src\world.cpp src\defs.cpp src\game.cpp src\sound.cpp -lwinmm
    if errorlevel 1 (echo TEST BUILD FAILED & exit /b 1)
    echo [2/2] Running tests...
    logic_test.exe
    exit /b %errorlevel%
)

echo [1/1] Building MiniWorld.exe ...
"%GXX%" -std=c++17 -O2 -static -o MiniWorld.exe src\main.cpp src\game.cpp src\world.cpp src\defs.cpp src\render.cpp src\png.cpp src\sound.cpp -lgdi32 -lmsimg32 -lwinmm -mwindows
if errorlevel 1 (echo BUILD FAILED & exit /b 1)
echo Done: MiniWorld.exe
endlocal