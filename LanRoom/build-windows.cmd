@echo off
setlocal
cd /d "%~dp0"
if exist "C:\msys64\mingw64\bin\g++.exe" set "PATH=C:\msys64\mingw64\bin;%PATH%"
if not exist build mkdir build
g++ -std=c++17 -Wall -Wextra -Wpedantic -O2 -static -pthread -Iinclude src\Tcp.cpp src\Session.cpp src\BattleProtocol.cpp demo\PracticeBattle.cpp demo\main.cpp -lws2_32 -o build\lan_demo.exe
if errorlevel 1 exit /b 1
g++ -std=c++17 -Wall -Wextra -Wpedantic -O2 -static -pthread -Iinclude src\Tcp.cpp src\Session.cpp src\BattleProtocol.cpp tests\protocol_test.cpp -lws2_32 -o build\lan_protocol_test.exe
if errorlevel 1 exit /b 1
echo Built build\lan_demo.exe and build\lan_protocol_test.exe
