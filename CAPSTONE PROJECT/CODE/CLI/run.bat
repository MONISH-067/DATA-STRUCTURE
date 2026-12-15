@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

if "%~1"=="" (
    set "target="
    set /p "target=Enter folder path to scan (press Enter for ..\TEST): "
    if "!target!"=="" set "target=%~dp0..\TEST"
    set "target=!target:"=!"
    "%~dp0cli.exe" "!target!" --show-bloom-stats
    pause
    exit /b %errorlevel%
)

"%~dp0cli.exe" %*
if errorlevel 1 pause
exit /b %errorlevel%
