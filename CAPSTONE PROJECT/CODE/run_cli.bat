@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

if not exist "%~dp0ddd.exe" (
    if exist "%~dp0build.bat" call "%~dp0build.bat"
)

if "%~1"=="" (
    set "target="
    set /p "target=Enter folder path to scan (press Enter for TEST): "
    if "!target!"=="" set "target=%~dp0TEST"
    set "target=!target:"=!"
    "%~dp0ddd.exe" "!target!" --show-bloom-stats
    pause
    exit /b %errorlevel%
)

"%~dp0ddd.exe" %*
if errorlevel 1 pause
exit /b %errorlevel%
