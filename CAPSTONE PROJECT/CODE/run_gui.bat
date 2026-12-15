@echo off
cd /d "%~dp0GUI"
if not exist "libddd.dll" (
    if exist "..\build.bat" call "..\build.bat"
)
python -B gui.py
if errorlevel 1 pause
