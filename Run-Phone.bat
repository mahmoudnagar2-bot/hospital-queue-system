@echo off
rem Same as Run.bat, but also lets phones on the same Wi-Fi open the booking page.
rem Windows Firewall may ask once: choose "Private networks" and press Allow access.
set HOST=0.0.0.0
call "%~dp0Run.bat"
