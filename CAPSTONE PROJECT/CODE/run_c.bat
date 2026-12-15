@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

if not exist "%~dp0ddd.exe" (
    echo [INFO] Compiled binaries not found. Running build.bat...
    call "%~dp0build.bat"
    if errorlevel 1 (
        echo [ERROR] Build failed.
        pause
        exit /b 1
    )
)

REM If arguments were passed on command line, run ddd.exe directly in caller cwd
if not "%~1"=="" (
    "%~dp0ddd.exe" %*
    exit /b %errorlevel%
)

cd /d "%~dp0"

:menu
echo.
echo ============================================================
echo   Datastructure Duplicate File Detection System (C Engine)
echo ============================================================
echo   [1] Launch GUI (Chromium WebView + libddd.dll C Engine)
echo   [2] Run C CLI Scan (ddd.exe)
echo   [3] Run C Unit Tests (test_c.exe)
echo   [4] Rebuild C Engine (build.bat)
echo   [0] Exit
echo ============================================================
set "choice="
set /p "choice=Select option [1-4, default 1]: "
if defined choice set "choice=!choice: =!"
if "%choice%"=="" set "choice=1"

if "%choice%"=="1" (
    if not exist "GUI\libddd.dll" call build.bat
    cd /d "%~dp0GUI"
    python -B gui.py
    if errorlevel 1 pause
    exit /b %errorlevel%
)

if "%choice%"=="2" (
    set "target="
    set /p "target=Enter folder path to scan (press Enter for TEST): "
    if "!target!"=="" set "target=%~dp0TEST"
    set "target=!target:"=!"
    echo.
    "%~dp0ddd.exe" "!target!" --show-bloom-stats
    echo.
    pause
    exit /b %errorlevel%
)

if "%choice%"=="3" (
    echo.
    "%~dp0test_c.exe"
    echo.
    pause
    exit /b %errorlevel%
)

if "%choice%"=="4" (
    call "%~dp0build.bat"
    pause
    goto menu
)

if "%choice%"=="0" exit /b 0

echo Invalid option: %choice%
goto menu
