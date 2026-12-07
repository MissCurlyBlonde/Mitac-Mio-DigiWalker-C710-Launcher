@echo off
cd /d "%~dp0"
echo Checking the project...
python tools\c710_verify.py
echo.
pause
