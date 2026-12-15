@echo off
cd /d "%~dp0"
if exist "..\DDD.exe" (
    start "" "..\DDD.exe"
    exit /b 0
)
python -B app.py
if errorlevel 1 pause
