@echo off
cd /d "%~dp0"
if exist "HospitalServer.exe" del /q "HospitalServer.exe"
if exist build rmdir /s /q build
call Run.bat
