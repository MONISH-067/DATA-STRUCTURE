@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

set CFLAGS=-O3 -Wall -Wextra -std=c11 -D_WIN32
set CORE_SRCS=SRC\hash_table.c SRC\hash.c SRC\bloom.c SRC\heap.c SRC\sort.c SRC\trie.c SRC\walk.c SRC\detect.c SRC\buf.c SRC\report.c

echo [1/5] Compiling Windows app icon resource...
windres SRC\app.rc -O coff -o SRC\app.res
if errorlevel 1 exit /b 1

echo [2/5] Compiling single-file native Desktop App DDD.exe...
gcc %CFLAGS% -static -mwindows %CORE_SRCS% SRC\app.c SRC\app.res -o DDD.exe -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -lgdi32 -ldwmapi -lm
if errorlevel 1 exit /b 1

echo [3/5] Compiling native CLI executable CLI\cli.exe...
gcc %CFLAGS% -static %CORE_SRCS% SRC\cli.c -o CLI\cli.exe -lm
if errorlevel 1 exit /b 1

echo [4/5] Compiling C engine shared library GUI\engine.dll...
gcc %CFLAGS% -shared -static-libgcc %CORE_SRCS% SRC\api.c -o GUI\engine.dll -lm
if errorlevel 1 exit /b 1

echo [5/5] Compiling C test suite SRC\tests.exe...
gcc %CFLAGS% -DDDD_STATIC -static %CORE_SRCS% SRC\api.c SRC\test.c -o SRC\tests.exe -lm
if errorlevel 1 exit /b 1

del /Q SRC\app.res 2>nul
echo Build succeeded cleanly!
endlocal
