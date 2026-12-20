@echo off
rem Configure and build Battle Zone Rampage (Release) with MinGW + CMake.
rem Requires: CMake >= 3.22 and MinGW-w64 GCC 14.2 (g++, mingw32-make) on PATH,
rem and the SFML 3.0.0 / TGUI 1.10 SDKs unpacked under libs\ (see README.md).
setlocal
cd /d "%~dp0"
cmake -S . -B build\rel -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build build\rel -j %NUMBER_OF_PROCESSORS% || exit /b 1
echo.
echo Build complete: bin\bzr.exe  (tests: bin\bzr_tests.exe)
endlocal
