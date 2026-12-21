@echo off
setlocal
cd /d "%~dp0"
if exist "C:\msys64\mingw64\bin\g++.exe" set "PATH=C:\msys64\mingw64\bin;%PATH%"
if not exist build mkdir build
set "FLAGS=-std=c++17 -O2 -static -Wall -Wextra -Iinclude -Igame -finput-charset=UTF-8 -fexec-charset=UTF-8"
set "CORE=src\Session.cpp src\Tcp.cpp src\BattleProtocol.cpp game\Voyage.cpp game\Game.cpp game\Art.cpp"
g++ %FLAGS% %CORE% game\Windows.cpp -mwindows -lws2_32 -lgdiplus -liphlpapi -o build\FogLantern.exe
if errorlevel 1 exit /b 1
echo Built build\FogLantern.exe
if /i not "%~1"=="test" exit /b 0
g++ %FLAGS% %CORE% tests\voyage.cpp -lws2_32 -o build\voyage_test.exe
if errorlevel 1 exit /b 1
build\voyage_test.exe
