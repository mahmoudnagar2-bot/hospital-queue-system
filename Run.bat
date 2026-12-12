@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title Hospital Queue System - Local Server

if exist "HospitalServer.exe" goto run

echo ==================================================
echo  First run: building the program (about 30 seconds)
echo ==================================================
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto novs
set "VSPATH="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH goto novs
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto buildfail
if not exist build mkdir build
cl /nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W3 /DNDEBUG /Fobuild\ /FeHospitalServer.exe src\*.cpp
if errorlevel 1 goto buildfail
if not exist "HospitalServer.exe" goto buildfail
echo.
echo Build finished.

:run
echo.
echo Starting the server... the staff page opens in your browser by itself.
echo.
HospitalServer.exe
echo.
echo The server has stopped.
pause
exit /b 0

:novs
echo.
echo [Error] Visual Studio with the "Desktop development with C++" workload was not found.
echo         Open Visual Studio Installer, click Modify, tick "Desktop development with C++"
echo         (with a Windows 10 or 11 SDK), install, then double-click Run.bat again.
pause
exit /b 1

:buildfail
echo.
echo [Error] The build failed. Read the messages above.
echo         Most common cause: the Windows SDK is missing. Open Visual Studio Installer,
echo         Modify, Individual components, tick "Windows 11 SDK", Modify, then run again.
echo         Another way: open HospitalServer.sln in Visual Studio and press Ctrl+F5.
pause
exit /b 1
