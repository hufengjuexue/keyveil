@echo off
g++ -O2 -std=c++17 -mwindows -municode -static "%~dp0src\main.cpp" -o "%~dp0keyveil.exe" -lgdiplus -luser32 -lgdi32 -lshell32 -lcomdlg32
if errorlevel 1 exit /b 1
if exist "E:\bin" copy /Y "%~dp0keyveil.exe" "E:\bin\keyveil.exe" >nul
echo Build OK: %~dp0keyveil.exe
