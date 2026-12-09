@echo off
E:\Tools\w64devkit\bin\windres.exe "%~dp0assets\keyveil.rc" -O coff -o "%~dp0assets\keyveil.res"
if errorlevel 1 exit /b 1
g++ -O2 -std=c++17 -mwindows -municode -static "%~dp0src\main.cpp" "%~dp0assets\keyveil.res" -o "%~dp0keyveil.exe" -lgdiplus -luser32 -lgdi32 -lshell32 -lcomdlg32
if errorlevel 1 exit /b 1
if exist "E:\bin" copy /Y "%~dp0keyveil.exe" "E:\bin\keyveil.exe" >nul
echo Build OK: %~dp0keyveil.exe
