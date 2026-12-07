@echo off
cd /d "%~dp0"
python tools\c710_verify.py --snapshot
echo.
pause
