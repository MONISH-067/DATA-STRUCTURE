@echo off
cd /d "%~dp0"
if exist "..\DDD_UI.exe" (
    start "" "..\DDD_UI.exe"
    exit /b 0
)
python -B app.py
if errorlevel 1 pause
